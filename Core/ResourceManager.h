#pragma once
#include <string>
#include <unordered_map>
#include <memory>
#include <vector>

class Model;
class LODModel;
class Shader;

class ResourceManager {
public:
    static ResourceManager& Instance();

    // Models
    std::shared_ptr<Model> LoadModel(const std::string& path);
    std::shared_ptr<LODModel> LoadLODModel(const std::string& path,
                                            const std::vector<float>& distances = {});

    // Shaders
    std::shared_ptr<Shader> LoadShader(const std::string& name,
                                        const std::string& vertexPath,
                                        const std::string& fragmentPath,
                                        const std::string& geometryPath = "");

    // Textures (returns OpenGL texture ID)
    unsigned int LoadTexture(const std::string& path, bool srgb = true);

    // Cleanup
    void UnloadUnused();
    void Clear();

private:
    ResourceManager() = default;

    std::unordered_map<std::string, std::shared_ptr<Model>> mModels;
    std::unordered_map<std::string, std::shared_ptr<LODModel>> mLODModels;
    std::unordered_map<std::string, std::shared_ptr<Shader>> mShaders;
    std::unordered_map<std::string, unsigned int> mTextures;
};
