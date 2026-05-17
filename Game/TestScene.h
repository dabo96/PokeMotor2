#pragma once
#include "../Core/Scene/Scene.h"
#include <memory>

class Model;

class TestScene : public scene::Scene {
public:
    TestScene();
    void OnEnter() override;
    void OnExit() override;
    void Update(float dt) override;

private:
    std::shared_ptr<Model> mFloorModel;
    std::shared_ptr<Model> mPlayerModel;
};
