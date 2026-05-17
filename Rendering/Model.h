#pragma once
#include "Mesh.h"
#include "Animation.h"
#include "Animator.h"
#include <string>
#include <vector>
#include <unordered_map>
#include <assimp/scene.h>

class Model {
public:
    std::vector<Mesh> meshes;
    std::string directory;
    bool gammaCorrection;

    // Local-space axis-aligned bounding box (computed from mesh vertices)
    glm::vec3 aabbMin{0.0f};
    glm::vec3 aabbMax{0.0f};

    Model(const char* path, bool gamma = false);
    explicit Model(std::vector<Mesh> meshes);
    void Draw(Shader& shader) const;

    // Animation data
    bool HasAnimations() const { return !mAnimationClips.empty(); }
    const std::vector<anim::AnimationClip>& GetAnimationClips() const { return mAnimationClips; }
    const std::unordered_map<std::string, anim::BoneInfo>& GetBoneInfoMap() const { return mBoneInfoMap; }
    int GetBoneCount() const { return mBoneCounter; }
    const anim::SkeletonNode& GetSkeletonRoot() const { return mSkeletonRoot; }

private:
    std::unordered_map<std::string, TextureInfo> textures_loaded;

    // Bone/animation data
    std::unordered_map<std::string, anim::BoneInfo> mBoneInfoMap;
    int mBoneCounter = 0;
    std::vector<anim::AnimationClip> mAnimationClips;
    anim::SkeletonNode mSkeletonRoot;

    void LoadModel(const std::string& path);
    void ComputeAABB();
    void ProcessNode(aiNode* node, const aiScene* scene);
    Mesh ProcessMesh(aiMesh* mesh, const aiScene* scene);
    void ExtractBoneData(aiMesh* mesh, std::vector<Vertex>& vertices);
    void ExtractAnimations(const aiScene* scene);
    void BuildSkeletonTree(aiNode* src, anim::SkeletonNode& dst);
    std::vector<TextureInfo> LoadMaterialTextures(aiMaterial* mat, aiTextureType type, const std::string& typeName);
    unsigned int TextureFromFile(const char* path, const std::string& directory, bool gamma = false);
};
