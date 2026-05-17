#pragma once
#include "../Core/Scene/Scene.h"
#include <memory>

class Model;

// Scene built specifically to validate Ronda 1 of the ray tracing audit
// (M7 VXGI specular jitter, m4 SSR back-face rejection, m5 SDF cleanup).
// See docs/RAYTRACING_AUDIT.md for the audit context.
class RayTraceTestScene : public scene::Scene {
public:
    RayTraceTestScene();
    void OnEnter() override;
    void OnExit() override;

private:
    std::shared_ptr<Model> mFloorModel;
    std::shared_ptr<Model> mChromeSphere;
    std::shared_ptr<Model> mGoldSphere;
    std::shared_ptr<Model> mGlossPillar;
    std::shared_ptr<Model> mMatteRefCube;
    std::shared_ptr<Model> mPlayerModel;
};
