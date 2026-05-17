#include "Model.h"
#include "Shader.h"
#include "Animator.h"
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <stb_image.h>
#include <iostream>
#include <limits>

Model::Model(const char* path, bool gamma) : gammaCorrection(gamma) {
    LoadModel(path);
    ComputeAABB();
}

Model::Model(std::vector<Mesh> meshes) : meshes(std::move(meshes)), gammaCorrection(false) {
    ComputeAABB();
}

void Model::Draw(Shader& shader) const {
    for (auto& mesh : meshes)
        mesh.Draw(shader);
}

void Model::LoadModel(const std::string& path) {
    Assimp::Importer importer;
    const aiScene* scene = importer.ReadFile(path,
        aiProcess_Triangulate | aiProcess_GenSmoothNormals |
        aiProcess_FlipUVs | aiProcess_CalcTangentSpace);

    if (!scene || scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE || !scene->mRootNode) {
        std::cerr << "ASSIMP ERROR: " << importer.GetErrorString() << std::endl;
        return;
    }
    directory = path.substr(0, path.find_last_of("/\\"));
    ProcessNode(scene->mRootNode, scene);

    // Extract skeleton tree and animations if present
    BuildSkeletonTree(scene->mRootNode, mSkeletonRoot);
    ExtractAnimations(scene);

    if (!mAnimationClips.empty()) {
        std::cout << "Model: Loaded " << mAnimationClips.size() << " animation(s), "
                  << mBoneCounter << " bone(s)" << std::endl;
    }
}

void Model::ProcessNode(aiNode* node, const aiScene* scene) {
    for (unsigned int i = 0; i < node->mNumMeshes; i++) {
        aiMesh* mesh = scene->mMeshes[node->mMeshes[i]];
        meshes.push_back(ProcessMesh(mesh, scene));
    }
    for (unsigned int i = 0; i < node->mNumChildren; i++) {
        ProcessNode(node->mChildren[i], scene);
    }
}

Mesh Model::ProcessMesh(aiMesh* mesh, const aiScene* scene) {
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    std::vector<TextureInfo> textures;

    for (unsigned int i = 0; i < mesh->mNumVertices; i++) {
        Vertex vertex;
        vertex.Position = { mesh->mVertices[i].x, mesh->mVertices[i].y, mesh->mVertices[i].z };

        if (mesh->HasNormals())
            vertex.Normal = { mesh->mNormals[i].x, mesh->mNormals[i].y, mesh->mNormals[i].z };

        if (mesh->mTextureCoords[0])
            vertex.TexCoords = { mesh->mTextureCoords[0][i].x, mesh->mTextureCoords[0][i].y };
        else
            vertex.TexCoords = { 0.0f, 0.0f };

        if (mesh->HasTangentsAndBitangents()) {
            vertex.Tangent = { mesh->mTangents[i].x, mesh->mTangents[i].y, mesh->mTangents[i].z };
            vertex.Bitangent = { mesh->mBitangents[i].x, mesh->mBitangents[i].y, mesh->mBitangents[i].z };
        }
        vertices.push_back(vertex);
    }

    for (unsigned int i = 0; i < mesh->mNumFaces; i++) {
        aiFace face = mesh->mFaces[i];
        for (unsigned int j = 0; j < face.mNumIndices; j++)
            indices.push_back(face.mIndices[j]);
    }

    aiMaterial* material = scene->mMaterials[mesh->mMaterialIndex];

    auto diffuseMaps = LoadMaterialTextures(material, aiTextureType_DIFFUSE, "texture_diffuse");
    textures.insert(textures.end(), diffuseMaps.begin(), diffuseMaps.end());

    auto normalMaps = LoadMaterialTextures(material, aiTextureType_NORMALS, "texture_normal");
    textures.insert(textures.end(), normalMaps.begin(), normalMaps.end());

    auto metallicMaps = LoadMaterialTextures(material, aiTextureType_METALNESS, "texture_metallic");
    textures.insert(textures.end(), metallicMaps.begin(), metallicMaps.end());

    auto roughnessMaps = LoadMaterialTextures(material, aiTextureType_DIFFUSE_ROUGHNESS, "texture_roughness");
    textures.insert(textures.end(), roughnessMaps.begin(), roughnessMaps.end());

    auto aoMaps = LoadMaterialTextures(material, aiTextureType_AMBIENT_OCCLUSION, "texture_ao");
    textures.insert(textures.end(), aoMaps.begin(), aoMaps.end());

    // glTF metallicRoughnessTexture: Assimp maps it to aiTextureType_UNKNOWN.
    // This is a combined texture with R=AO, G=Roughness, B=Metallic.
    // Only load if we didn't already find separate metallic/roughness maps.
    if (metallicMaps.empty() && roughnessMaps.empty()) {
        auto combinedMaps = LoadMaterialTextures(material, aiTextureType_UNKNOWN, "texture_metallic_roughness");
        textures.insert(textures.end(), combinedMaps.begin(), combinedMaps.end());
    }

    // Extract bone weights for this mesh
    ExtractBoneData(mesh, vertices);

    return Mesh(std::move(vertices), std::move(indices), std::move(textures));
}

void Model::ExtractBoneData(aiMesh* mesh, std::vector<Vertex>& vertices) {
    for (unsigned int boneIdx = 0; boneIdx < mesh->mNumBones; boneIdx++) {
        aiBone* bone = mesh->mBones[boneIdx];
        std::string boneName(bone->mName.C_Str());

        int boneId;
        auto it = mBoneInfoMap.find(boneName);
        if (it == mBoneInfoMap.end()) {
            anim::BoneInfo info;
            info.id = mBoneCounter;
            // Convert assimp 4x4 matrix to glm
            auto& m = bone->mOffsetMatrix;
            info.offset = glm::mat4(
                m.a1, m.b1, m.c1, m.d1,
                m.a2, m.b2, m.c2, m.d2,
                m.a3, m.b3, m.c3, m.d3,
                m.a4, m.b4, m.c4, m.d4
            );
            mBoneInfoMap[boneName] = info;
            boneId = mBoneCounter;
            mBoneCounter++;
        } else {
            boneId = it->second.id;
        }

        for (unsigned int w = 0; w < bone->mNumWeights; w++) {
            unsigned int vertexId = bone->mWeights[w].mVertexId;
            float weight = bone->mWeights[w].mWeight;
            if (vertexId >= vertices.size()) continue;

            // Find an empty slot in the vertex's bone data
            auto& v = vertices[vertexId];
            for (int s = 0; s < MAX_BONE_INFLUENCE; s++) {
                if (v.BoneIDs[s] < 0) {
                    v.BoneIDs[s] = boneId;
                    v.Weights[s] = weight;
                    break;
                }
            }
        }
    }
}

void Model::ExtractAnimations(const aiScene* scene) {
    for (unsigned int i = 0; i < scene->mNumAnimations; i++) {
        aiAnimation* aAnim = scene->mAnimations[i];

        anim::AnimationClip clip;
        clip.name = aAnim->mName.C_Str();
        if (clip.name.empty()) clip.name = "Animation_" + std::to_string(i);
        clip.duration = static_cast<float>(aAnim->mDuration);
        clip.ticksPerSecond = aAnim->mTicksPerSecond > 0.0 ?
            static_cast<float>(aAnim->mTicksPerSecond) : 25.0f;

        for (unsigned int c = 0; c < aAnim->mNumChannels; c++) {
            aiNodeAnim* channel = aAnim->mChannels[c];

            anim::BoneAnimation ba;
            ba.boneName = channel->mNodeName.C_Str();

            for (unsigned int k = 0; k < channel->mNumPositionKeys; k++) {
                auto& key = channel->mPositionKeys[k];
                ba.positions.push_back({
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z),
                    static_cast<float>(key.mTime)
                });
            }

            for (unsigned int k = 0; k < channel->mNumRotationKeys; k++) {
                auto& key = channel->mRotationKeys[k];
                ba.rotations.push_back({
                    glm::quat(key.mValue.w, key.mValue.x, key.mValue.y, key.mValue.z),
                    static_cast<float>(key.mTime)
                });
            }

            for (unsigned int k = 0; k < channel->mNumScalingKeys; k++) {
                auto& key = channel->mScalingKeys[k];
                ba.scales.push_back({
                    glm::vec3(key.mValue.x, key.mValue.y, key.mValue.z),
                    static_cast<float>(key.mTime)
                });
            }

            clip.channels.push_back(std::move(ba));
        }

        mAnimationClips.push_back(std::move(clip));
    }
}

void Model::BuildSkeletonTree(aiNode* src, anim::SkeletonNode& dst) {
    dst.name = src->mName.C_Str();
    auto& m = src->mTransformation;
    dst.transform = glm::mat4(
        m.a1, m.b1, m.c1, m.d1,
        m.a2, m.b2, m.c2, m.d2,
        m.a3, m.b3, m.c3, m.d3,
        m.a4, m.b4, m.c4, m.d4
    );

    dst.children.resize(src->mNumChildren);
    for (unsigned int i = 0; i < src->mNumChildren; i++) {
        BuildSkeletonTree(src->mChildren[i], dst.children[i]);
    }
}

std::vector<TextureInfo> Model::LoadMaterialTextures(aiMaterial* mat, aiTextureType type, const std::string& typeName) {
    std::vector<TextureInfo> textures;
    for (unsigned int i = 0; i < mat->GetTextureCount(type); i++) {
        aiString str;
        mat->GetTexture(type, i, &str);
        std::string key(str.C_Str());
        if (textures_loaded.count(key)) {
            textures.push_back(textures_loaded[key]);
            continue;
        }
        TextureInfo texture;
        bool isLinear = (typeName != "texture_diffuse");
        texture.id = TextureFromFile(str.C_Str(), directory, !isLinear && gammaCorrection);
        texture.type = typeName;
        texture.path = key;
        textures.push_back(texture);
        textures_loaded[key] = texture;
    }
    return textures;
}

unsigned int Model::TextureFromFile(const char* path, const std::string& directory, bool gamma) {
    std::string filename = directory + '/' + std::string(path);

    unsigned int textureID;
    glGenTextures(1, &textureID);

    int width, height, nrComponents;
    unsigned char* data = stbi_load(filename.c_str(), &width, &height, &nrComponents, 0);
    if (data) {
        GLenum internalFormat, dataFormat;
        if (nrComponents == 1) {
            internalFormat = GL_R8; dataFormat = GL_RED;
        } else if (nrComponents == 3) {
            internalFormat = gamma ? GL_SRGB8 : GL_RGB8; dataFormat = GL_RGB;
        } else {
            internalFormat = gamma ? GL_SRGB8_ALPHA8 : GL_RGBA8; dataFormat = GL_RGBA;
        }

        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, dataFormat, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        stbi_image_free(data);
    } else {
        std::cerr << "Texture failed to load: " << filename << std::endl;
        stbi_image_free(data);
    }
    return textureID;
}

void Model::ComputeAABB() {
    aabbMin = glm::vec3(std::numeric_limits<float>::max());
    aabbMax = glm::vec3(std::numeric_limits<float>::lowest());
    for (auto& mesh : meshes) {
        for (auto& v : mesh.vertices) {
            aabbMin = glm::min(aabbMin, v.Position);
            aabbMax = glm::max(aabbMax, v.Position);
        }
    }
    if (meshes.empty()) {
        aabbMin = glm::vec3(-0.5f);
        aabbMax = glm::vec3(0.5f);
    }
}
