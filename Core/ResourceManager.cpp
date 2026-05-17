#include "ResourceManager.h"
#include "../Rendering/Model.h"
#include "../Rendering/LODModel.h"
#include "../Rendering/Shader.h"
#include <glad/glad.h>
#include <stb_image.h>
#include <iostream>

ResourceManager& ResourceManager::Instance() {
    static ResourceManager instance;
    return instance;
}

std::shared_ptr<Model> ResourceManager::LoadModel(const std::string& path) {
    auto it = mModels.find(path);
    if (it != mModels.end())
        return it->second;

    auto model = std::make_shared<Model>(path.c_str(), true);
    mModels[path] = model;
    return model;
}

std::shared_ptr<LODModel> ResourceManager::LoadLODModel(const std::string& path,
                                                         const std::vector<float>& distances) {
    auto it = mLODModels.find(path);
    if (it != mLODModels.end())
        return it->second;

    std::shared_ptr<LODModel> model;
    if (distances.empty())
        model = std::make_shared<LODModel>(path.c_str());
    else
        model = std::make_shared<LODModel>(path.c_str(), distances);
    mLODModels[path] = model;
    return model;
}

std::shared_ptr<Shader> ResourceManager::LoadShader(const std::string& name,
                                                     const std::string& vertexPath,
                                                     const std::string& fragmentPath,
                                                     const std::string& geometryPath) {
    auto it = mShaders.find(name);
    if (it != mShaders.end())
        return it->second;

    std::shared_ptr<Shader> shader;
    if (geometryPath.empty())
        shader = std::make_shared<Shader>(vertexPath.c_str(), fragmentPath.c_str());
    else
        shader = std::make_shared<Shader>(vertexPath.c_str(), fragmentPath.c_str(), geometryPath.c_str());
    mShaders[name] = shader;
    return shader;
}

unsigned int ResourceManager::LoadTexture(const std::string& path, bool srgb) {
    auto it = mTextures.find(path);
    if (it != mTextures.end())
        return it->second;

    unsigned int textureID;
    glGenTextures(1, &textureID);

    int width, height, nrChannels;
    unsigned char* data = stbi_load(path.c_str(), &width, &height, &nrChannels, 0);
    if (data) {
        GLenum internalFormat, dataFormat;
        if (nrChannels == 4) {
            internalFormat = srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
            dataFormat = GL_RGBA;
        } else if (nrChannels == 3) {
            internalFormat = srgb ? GL_SRGB8 : GL_RGB8;
            dataFormat = GL_RGB;
        } else {
            internalFormat = GL_R8;
            dataFormat = GL_RED;
        }

        glBindTexture(GL_TEXTURE_2D, textureID);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, dataFormat, GL_UNSIGNED_BYTE, data);
        glGenerateMipmap(GL_TEXTURE_2D);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        stbi_image_free(data);
        mTextures[path] = textureID;
    } else {
        std::cerr << "ResourceManager: Failed to load texture: " << path << std::endl;
        stbi_image_free(data);
        glDeleteTextures(1, &textureID);
        return 0;
    }

    return textureID;
}

void ResourceManager::UnloadUnused() {
    // Remove models with only 1 reference (held by resource manager)
    for (auto it = mModels.begin(); it != mModels.end();) {
        if (it->second.use_count() == 1)
            it = mModels.erase(it);
        else
            ++it;
    }
    for (auto it = mLODModels.begin(); it != mLODModels.end();) {
        if (it->second.use_count() == 1)
            it = mLODModels.erase(it);
        else
            ++it;
    }
    for (auto it = mShaders.begin(); it != mShaders.end();) {
        if (it->second.use_count() == 1)
            it = mShaders.erase(it);
        else
            ++it;
    }
}

void ResourceManager::Clear() {
    mModels.clear();
    mLODModels.clear();
    mShaders.clear();
    for (auto& [path, id] : mTextures) {
        glDeleteTextures(1, &id);
    }
    mTextures.clear();
}
