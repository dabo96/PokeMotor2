#pragma once
#include "../Core/Scene/Scene.h"
#include "../Rendering/Model.h"
#include <memory>

class Route2Scene : public scene::Scene {
public:
    Route2Scene();
    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;

private:
    std::shared_ptr<Model> mTerrainModel;
    std::shared_ptr<Model> mPlayerModel;
    std::shared_ptr<Model> mRockModel;
    std::shared_ptr<Model> mTreeTrunkModel;
    std::shared_ptr<Model> mTreeCanopyModel;
};
