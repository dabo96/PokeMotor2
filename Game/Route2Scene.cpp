#include "Route2Scene.h"
#include "../Rendering/Primitives.h"
#include "../Rendering/TerrainGenerator.h"
#include "../Core/Scripting/ScriptComponent.h"
#include "../Core/Physics/CollisionSystem.h"
#include <iostream>

Route2Scene::Route2Scene() : Scene("Route2") {
    hdrEnvironmentPath = "Assets/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
    directionalLightDir = glm::vec3(-0.3f, -0.9f, -0.5f);
}

void Route2Scene::OnEnter() {
    Scene::OnEnter();

    // Shared models
    mPlayerModel    = Primitives::CreateSphere(0.5f, 16, 8, glm::vec3(0.2f, 0.6f, 1.0f));
    mRockModel      = Primitives::CreateSphere(1.0f, 8, 6, glm::vec3(0.55f, 0.45f, 0.4f));
    mTreeTrunkModel = Primitives::CreateCube(1.0f, glm::vec3(0.5f, 0.3f, 0.15f));
    mTreeCanopyModel = Primitives::CreateSphere(1.0f, 10, 6, glm::vec3(0.2f, 0.45f, 0.2f));

    // ─── Terrain (sandy/rocky color, different from Route1) ──────────────────
    terrainConfig.isFlat = true;
    terrainConfig.width = 100.0f;
    terrainConfig.depth = 100.0f;
    terrainConfig.uvTiling = 8.0f;
    terrainConfig.resolution = 128;
    terrainConfig.color = glm::vec3(0.5f, 0.45f, 0.35f);

    auto terrainResult = TerrainGenerator::GenerateFlat(
        terrainConfig.width, terrainConfig.depth, terrainConfig.uvTiling,
        terrainConfig.resolution, terrainConfig.color);
    if (terrainResult.model) {
        mTerrainModel = terrainResult.model;
        CreateStaticModel("Terrain", mTerrainModel.get(), glm::vec3(0.0f));

        auto collider = std::make_shared<physics::TerrainCollider>();
        collider->BuildFromMesh(terrainResult.positions, terrainResult.indices);
        GetCollisionSystem().SetTerrain(collider);
    }

    // ─── Player ──────────────────────────────────────────────────────────────
    {
        auto e = CreateEntity("Player");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 5.0f, -25.0f);

        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mPlayerModel.get();
        r.primitiveDesc = "sphere:0.5:16:8:0.2:0.6:1.0";

        auto& rb = GetRegistry().AddComponent<physics::RigidBodyComponent>(e);
        rb.useGravity = true;

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = 0.5f;
        col.layer = physics::LAYER_PLAYER;
        col.mask = physics::LAYER_ALL;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& sc = GetRegistry().AddComponent<scripting::ScriptComponent>(e);
        sc.scriptPath = "Assets/Scripts/PlayerController.lua";

        GetRegistry().AddComponent<ecs::ThirdPersonCameraComponent>(e);
    }

    // ─── Rocks (more rocky terrain feel) ─────────────────────────────────────
    struct RockDef { glm::vec3 pos; float scale; };
    RockDef rocks[] = {
        {{ 5.0f, 0.0f, -15.0f}, 1.2f},
        {{-4.0f, 0.0f,  -8.0f}, 0.8f},
        {{ 8.0f, 0.0f,   0.0f}, 1.5f},
        {{-7.0f, 0.0f,   5.0f}, 0.9f},
        {{ 3.0f, 0.0f,  12.0f}, 1.1f},
        {{-6.0f, 0.0f,  18.0f}, 1.3f},
        {{ 9.0f, 0.0f, -20.0f}, 0.7f},
    };
    int ri = 0;
    for (auto& rd : rocks) {
        auto e = CreateEntity("Rock_" + std::to_string(ri++));
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = rd.pos + glm::vec3(0.0f, rd.scale * 0.3f, 0.0f);
        t.scale = glm::vec3(rd.scale);

        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mRockModel.get();
        r.primitiveDesc = "sphere:1:8:6:0.55:0.45:0.4";
        r.castShadow = true;

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = rd.scale * 0.5f;
        col.layer = physics::LAYER_STATIC;
        col.mask = physics::LAYER_PLAYER | physics::LAYER_NPC;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);
    }

    // ─── Sparse trees ────────────────────────────────────────────────────────
    glm::vec3 treePositions[] = {
        {-10.0f, 0.0f, -12.0f}, {11.0f, 0.0f, -5.0f},
        {-8.0f, 0.0f, 8.0f}, {10.0f, 0.0f, 15.0f},
    };
    int ti = 0;
    for (auto& tp : treePositions) {
        auto trunk = CreateEntity("Tree" + std::to_string(ti) + "_Trunk");
        auto& tt = GetRegistry().AddComponent<ecs::TransformComponent>(trunk);
        tt.position = tp + glm::vec3(0.0f, 1.0f, 0.0f);
        tt.scale = glm::vec3(0.3f, 2.0f, 0.3f);
        auto& tr = GetRegistry().AddComponent<ecs::RenderComponent>(trunk);
        tr.model = mTreeTrunkModel.get();
        tr.primitiveDesc = "cube:1:0.5:0.3:0.15";
        tr.castShadow = true;

        physics::ColliderComponent tcol;
        tcol.type = physics::ColliderComponent::Type::AABB;
        tcol.halfExtents = glm::vec3(0.15f, 1.0f, 0.15f);
        tcol.layer = physics::LAYER_STATIC;
        tcol.mask = physics::LAYER_PLAYER;
        GetRegistry().AddComponent<physics::ColliderComponent>(trunk, tcol);

        auto canopy = CreateEntity("Tree" + std::to_string(ti) + "_Canopy");
        auto& ct = GetRegistry().AddComponent<ecs::TransformComponent>(canopy);
        ct.position = tp + glm::vec3(0.0f, 2.8f, 0.0f);
        ct.scale = glm::vec3(1.5f, 1.2f, 1.5f);
        auto& cr = GetRegistry().AddComponent<ecs::RenderComponent>(canopy);
        cr.model = mTreeCanopyModel.get();
        cr.primitiveDesc = "sphere:1:10:6:0.2:0.45:0.2";
        cr.castShadow = true;

        ti++;
    }

    // ─── Zone transition: South exit → back to Route1 ────────────────────────
    {
        auto e = CreateEntity("ExitSouth");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 0.0f, -30.0f);

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::AABB;
        col.halfExtents = glm::vec3(4.0f, 3.0f, 1.5f);
        col.isTrigger = true;
        col.layer = physics::LAYER_TRIGGER;
        col.mask = physics::LAYER_PLAYER;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& zt = GetRegistry().AddComponent<ecs::ZoneTransitionComponent>(e);
        zt.targetScene = "Route1";
        zt.spawnPosition = glm::vec3(0.0f, 5.0f, 28.0f); // north end of Route1
    }

    // ─── Light ───────────────────────────────────────────────────────────────
    {
        auto e = CreateEntity("SunLight");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 20.0f, 0.0f);
        auto& pl = GetRegistry().AddComponent<ecs::PointLightComponent>(e);
        pl.color = glm::vec3(1.0f, 0.9f, 0.7f);
        pl.intensity = 25.0f;
    }

    std::cout << "Route2Scene: Scene ready (" << GetRegistry().EntityCount() << " entities)" << std::endl;
}

void Route2Scene::OnExit() {
    mTerrainModel.reset();
    mPlayerModel.reset();
    mRockModel.reset();
    mTreeTrunkModel.reset();
    mTreeCanopyModel.reset();
    Scene::OnExit();
}

void Route2Scene::Update(float dt) {
    Scene::Update(dt);
}
