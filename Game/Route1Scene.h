#pragma once
#include "../Core/Scene/Scene.h"
#include "../Rendering/Model.h"
#include <memory>
#include <vector>

class Route1Scene : public scene::Scene {
public:
    Route1Scene();
    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;

private:
    // Shared primitive models (reused across entities)
    std::shared_ptr<Model> mPlayerModel;
    std::shared_ptr<Model> mTrunkModel;
    std::shared_ptr<Model> mCanopyModel;
    std::shared_ptr<Model> mRockModel;
    std::shared_ptr<Model> mGrassModel;      // Visual for encounter zones
    std::shared_ptr<Model> mFencePostModel;
    std::shared_ptr<Model> mNPCModel;
    std::shared_ptr<Model> mTerrainModel;

    // Helpers
    void CreateTree(const std::string& name, const glm::vec3& pos);
    void CreateRock(const std::string& name, const glm::vec3& pos, float scale);
    void CreateGrassZone(const std::string& name, const glm::vec3& pos, float radius);
    void CreateFencePost(const std::string& name, const glm::vec3& pos);
};
