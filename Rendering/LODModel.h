#pragma once
#include "Model.h"
#include <vector>
#include <string>
#include <memory>

class LODModel {
public:
    LODModel(const char* basePath);
    LODModel(const char* basePath, const std::vector<float>& distances);

    void Draw(Shader& shader, float distanceToCamera) const;

    const std::vector<float>& GetDistances() const { return mDistances; }

private:
    std::vector<std::shared_ptr<Model>> mLODs;
    std::vector<float> mDistances; // Distance thresholds for each LOD level

    void LoadLODs(const std::string& basePath);
    int SelectLOD(float distance) const;
};
