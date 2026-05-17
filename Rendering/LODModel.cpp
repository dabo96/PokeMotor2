#include "LODModel.h"
#include <filesystem>
#include <iostream>

LODModel::LODModel(const char* basePath) {
    mDistances = { 50.0f, 100.0f, 200.0f };
    LoadLODs(basePath);
}

LODModel::LODModel(const char* basePath, const std::vector<float>& distances)
    : mDistances(distances)
{
    LoadLODs(basePath);
}

void LODModel::LoadLODs(const std::string& basePath) {
    // Try loading LOD variants: path_LOD0.ext, path_LOD1.ext, etc.
    namespace fs = std::filesystem;
    fs::path p(basePath);
    std::string stem = p.stem().string();
    std::string ext = p.extension().string();
    std::string dir = p.parent_path().string();

    // Always load the base model as LOD0
    mLODs.push_back(std::make_shared<Model>(basePath.c_str()));

    // Try loading additional LOD levels
    for (int i = 1; i <= 3; i++) {
        std::string lodPath = dir + "/" + stem + "_LOD" + std::to_string(i) + ext;
        if (fs::exists(lodPath)) {
            mLODs.push_back(std::make_shared<Model>(lodPath.c_str()));
        }
    }
}

int LODModel::SelectLOD(float distance) const {
    for (int i = 0; i < (int)mDistances.size() && i < (int)mLODs.size() - 1; i++) {
        if (distance < mDistances[i])
            return i;
    }
    return static_cast<int>(mLODs.size()) - 1;
}

void LODModel::Draw(Shader& shader, float distanceToCamera) const {
    if (mLODs.empty()) return;
    int lod = SelectLOD(distanceToCamera);
    mLODs[lod]->Draw(shader);
}
