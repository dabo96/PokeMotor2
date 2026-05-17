#include "RayTraceTestScene.h"
#include "../Rendering/Primitives.h"
#include "../Core/Scripting/ScriptComponent.h"
#include "../Core/Physics/CollisionSystem.h"
#include <iostream>

RayTraceTestScene::RayTraceTestScene() : Scene("RayTraceTest") {
    hdrEnvironmentPath = "Assets/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
    // Sun at ~45° elevation, offset 30° from camera axis — creates clean
    // specular highlights on the polished floor and side-lit reflections on
    // the spheres so M7 (VXGI banding) is visible on a static frame.
    directionalLightDir = glm::vec3(-0.4f, -0.8f, -0.3f);
    directionalLightColor = glm::vec3(1.0f, 0.95f, 0.85f);
    directionalLightIntensity = 2.0f;
    playerSpawnPosition = glm::vec3(0.0f, 1.5f, 7.0f);

    // Pre-enable the pipeline toggles needed to exercise Ronda 1 fixes.
    // TAA is intentionally OFF so the M7 jitter is visible as raw temporal
    // noise (vs. integrated to a smooth result), which is the diagnostic signal.
    rendererSettings = {
        {"shadows", true},
        {"vxgi", true},
        {"sdfShadows", true},
        {"hybridTracer", true},
        {"ssr", true},
        {"raySorting", true},
        {"taa", false},
        {"giDiffuseIntensity", 1.0f},
        {"giSpecularIntensity", 0.8f}
    };
}

void RayTraceTestScene::OnEnter() {
    Scene::OnEnter();

    // ─── Polished floor ──────────────────────────────────────────────────────
    // Large flat plane, metallic + very low roughness. This is the canvas
    // for both M7 (grid-aligned banding visible on flat specular surfaces)
    // and m4 (object reflections come through SSR; back-faces should not).
    mFloorModel = Primitives::CreatePBRPlane(40.0f, 40.0f,
                                              glm::vec3(0.7f, 0.7f, 0.72f),
                                              /*metallic*/ 0.9f, /*roughness*/ 0.05f);
    {
        auto e = CreateEntity("Floor");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 0.0f, 0.0f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mFloorModel.get();
        r.castShadow = false;
    }

    // ─── Center chrome sphere (mirror — test M7 banding + m4 back-face) ─────
    // metallic=1, roughness=0.10 → SSR enabled (< 0.35) AND VXGI specular cone
    // is narrow (aperture = 0.01) — both systems exercise this sphere.
    mChromeSphere = Primitives::CreatePBRSphere(1.5f, 48, 24,
                                                 glm::vec3(0.95f, 0.95f, 0.97f),
                                                 1.0f, 0.10f);
    {
        auto e = CreateEntity("ChromeSphere");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 1.5f, 0.0f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mChromeSphere.get();
    }

    // ─── Gold sphere (warm tint — distinguishes reflections vs ambient) ─────
    // The reflection of the gold sphere on the floor confirms SSR/VXGI is
    // sourcing the correct material color (not just generic specular).
    mGoldSphere = Primitives::CreatePBRSphere(0.9f, 32, 16,
                                               glm::vec3(0.95f, 0.75f, 0.30f),
                                               1.0f, 0.15f);
    {
        auto e = CreateEntity("GoldSphere");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(-2.8f, 0.9f, 0.6f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mGoldSphere.get();
    }

    // ─── Tall glossy pillar (back-face test geometry for m4) ────────────────
    // Positioned BEHIND the chrome sphere from the camera's default angle.
    // The floor reflection of the pillar passes "near" the chrome sphere,
    // and rays grazing the sphere edge will hit the back of the pillar →
    // m4 rejection should kill those phantom reflections.
    mGlossPillar = Primitives::CreatePBRCube(1.0f, glm::vec3(0.2f, 0.35f, 0.7f),
                                              /*metallic*/ 0.4f, /*roughness*/ 0.20f);
    {
        auto e = CreateEntity("GlossPillar");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(2.6f, 2.0f, -1.2f);
        t.scale = glm::vec3(0.8f, 4.0f, 0.8f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mGlossPillar.get();
    }

    // ─── Matte reference cube (NOT specular — color reference) ──────────────
    // Pure diffuse red. Its reflection on the floor confirms diffuse-only
    // surfaces still appear correctly (no SSR contribution expected — roughness
    // is high). Useful contrast against the metallic objects.
    mMatteRefCube = Primitives::CreateCube(1.0f, glm::vec3(0.85f, 0.15f, 0.15f));
    {
        auto e = CreateEntity("MatteCube");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 0.6f, -3.5f);
        t.scale = glm::vec3(1.2f, 1.2f, 1.2f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mMatteRefCube.get();
    }

    // ─── Player (third-person camera anchor) ────────────────────────────────
    // Spawn south of the test setup, looking north toward the chrome sphere.
    mPlayerModel = Primitives::CreateSphere(0.4f, 16, 8, glm::vec3(0.3f, 0.6f, 1.0f));
    {
        auto e = CreateEntity("Player");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 1.0f, 7.0f);
        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mPlayerModel.get();

        auto& rb = GetRegistry().AddComponent<physics::RigidBodyComponent>(e);
        rb.useGravity = false; // float — let user navigate freely

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = 0.4f;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& sc = GetRegistry().AddComponent<scripting::ScriptComponent>(e);
        sc.scriptPath = "Assets/Scripts/PlayerController.lua";

        GetRegistry().AddComponent<ecs::ThirdPersonCameraComponent>(e);
    }

    std::cout << "[RayTraceTestScene] Scene loaded. See docs/RAYTRACING_AUDIT.md "
              << "for the validation procedure. Enable VXGI + SSR + Ray Sorting + "
              << "SDF Shadows; turn TAA OFF for first inspection." << std::endl;
}

void RayTraceTestScene::OnExit() {
    mFloorModel.reset();
    mChromeSphere.reset();
    mGoldSphere.reset();
    mGlossPillar.reset();
    mMatteRefCube.reset();
    mPlayerModel.reset();
    Scene::OnExit();
}
