#include "Route1Scene.h"
#include "../Rendering/Primitives.h"
#include "../Rendering/TerrainGenerator.h"
#include "../Core/Scripting/ScriptComponent.h"
#include "../Core/Physics/CollisionSystem.h"
#include <iostream>

Route1Scene::Route1Scene() : Scene("Route1") {
    hdrEnvironmentPath = "Assets/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
    directionalLightDir = glm::vec3(-0.4f, -0.8f, -0.3f);
}

void Route1Scene::OnEnter() {
    Scene::OnEnter();

    // ─── Shared models (created once, reused) ────────────────────────────────
    mPlayerModel   = Primitives::CreateSphere(0.5f, 16, 8, glm::vec3(0.2f, 0.6f, 1.0f));
    mTrunkModel    = Primitives::CreateCube(1.0f, glm::vec3(0.45f, 0.28f, 0.12f));  // brown
    mCanopyModel   = Primitives::CreateSphere(1.0f, 10, 6, glm::vec3(0.15f, 0.55f, 0.15f)); // dark green
    mRockModel     = Primitives::CreateSphere(1.0f, 8, 6, glm::vec3(0.5f, 0.5f, 0.48f));  // gray
    mGrassModel    = Primitives::CreatePlane(1.0f, 1.0f, glm::vec3(0.3f, 0.7f, 0.2f)); // bright green
    mFencePostModel = Primitives::CreateCube(1.0f, glm::vec3(0.6f, 0.4f, 0.2f)); // light brown
    mNPCModel       = Primitives::CreateSphere(0.5f, 16, 8, glm::vec3(0.9f, 0.4f, 0.5f)); // pinkish

    // ─── Terrain ─────────────────────────────────────────────────────────────
    terrainConfig.isFlat = true;
    terrainConfig.width = 120.0f;
    terrainConfig.depth = 80.0f;
    terrainConfig.uvTiling = 8.0f;
    terrainConfig.resolution = 128;
    terrainConfig.color = glm::vec3(0.35f, 0.55f, 0.3f);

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
        t.position = glm::vec3(0.0f, 5.0f, -25.0f); // south end of route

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

    // ─── Trees (lining both sides of the path) ──────────────────────────────
    // Left side of path (negative X)
    CreateTree("Tree_L1", glm::vec3(-6.0f, 0.0f, -20.0f));
    CreateTree("Tree_L2", glm::vec3(-7.0f, 0.0f, -10.0f));
    CreateTree("Tree_L3", glm::vec3(-5.5f, 0.0f,   0.0f));
    CreateTree("Tree_L4", glm::vec3(-6.5f, 0.0f,  10.0f));
    CreateTree("Tree_L5", glm::vec3(-6.0f, 0.0f,  20.0f));

    // Right side of path (positive X)
    CreateTree("Tree_R1", glm::vec3( 6.0f, 0.0f, -20.0f));
    CreateTree("Tree_R2", glm::vec3( 7.0f, 0.0f, -10.0f));
    CreateTree("Tree_R3", glm::vec3( 5.5f, 0.0f,   0.0f));
    CreateTree("Tree_R4", glm::vec3( 6.5f, 0.0f,  10.0f));
    CreateTree("Tree_R5", glm::vec3( 6.0f, 0.0f,  20.0f));

    // Scattered trees off-path
    CreateTree("Tree_S1", glm::vec3(-12.0f, 0.0f, -5.0f));
    CreateTree("Tree_S2", glm::vec3( 12.0f, 0.0f,  5.0f));
    CreateTree("Tree_S3", glm::vec3(-10.0f, 0.0f, 15.0f));

    // ─── Rocks ───────────────────────────────────────────────────────────────
    CreateRock("Rock1", glm::vec3(-3.0f, 0.0f, -15.0f), 0.6f);
    CreateRock("Rock2", glm::vec3( 4.0f, 0.0f,   5.0f), 0.8f);
    CreateRock("Rock3", glm::vec3(-2.0f, 0.0f,  18.0f), 0.5f);
    CreateRock("Rock4", glm::vec3( 8.0f, 0.0f, -12.0f), 1.0f);
    CreateRock("Rock5", glm::vec3(-9.0f, 0.0f,  25.0f), 0.7f);

    // ─── Tall Grass zones (triggers for wild encounters) ─────────────────────
    CreateGrassZone("TallGrass_1", glm::vec3( 0.0f, 0.0f, -5.0f), 4.0f);
    CreateGrassZone("TallGrass_2", glm::vec3( 0.0f, 0.0f, 12.0f), 3.5f);
    CreateGrassZone("TallGrass_3", glm::vec3(-3.0f, 0.0f, 25.0f), 3.0f);

    // ─── Fence posts along the route edges ───────────────────────────────────
    for (int i = 0; i < 8; ++i) {
        float z = -28.0f + i * 8.0f;
        CreateFencePost("FenceL_" + std::to_string(i), glm::vec3(-4.0f, 0.0f, z));
        CreateFencePost("FenceR_" + std::to_string(i), glm::vec3( 4.0f, 0.0f, z));
    }

    // ─── NPCs ─────────────────────────────────────────────────────────────────
    {
        auto e = CreateEntity("NPC_Guide");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(2.0f, 0.5f, -15.0f);

        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mNPCModel.get();
        r.primitiveDesc = "sphere:0.5:16:8:0.9:0.4:0.5";
        r.castShadow = true;

        // Interaction trigger zone (larger than the NPC body)
        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = 3.0f;
        col.isTrigger = true;
        col.layer = physics::LAYER_NPC;
        col.mask = physics::LAYER_PLAYER;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& dlg = GetRegistry().AddComponent<ecs::DialogueComponent>(e);
        dlg.speakerName = "Professor Oak";
        dlg.lines = {
            "Welcome to Route 1, young trainer!",
            "This path connects Pallet Town to Viridian City.",
            "Be careful in the tall grass... wild Pokemon live there!",
            "If you see a patch of green on the ground, that's tall grass.",
            "Good luck on your journey!"
        };
    }
    {
        auto e = CreateEntity("NPC_Youngster");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(-2.0f, 0.5f, 8.0f);

        auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
        r.model = mNPCModel.get();
        r.primitiveDesc = "sphere:0.5:16:8:0.9:0.4:0.5";
        r.castShadow = true;

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = 3.0f;
        col.isTrigger = true;
        col.layer = physics::LAYER_NPC;
        col.mask = physics::LAYER_PLAYER;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& dlg = GetRegistry().AddComponent<ecs::DialogueComponent>(e);
        dlg.speakerName = "Youngster Joey";
        dlg.lines = {
            "Hey! My Rattata is in the top percentage of all Rattata!",
            "...Just kidding. I don't have any Pokemon yet.",
            "But one day I will!"
        };
    }

    // ─── Zone transitions ─────────────────────────────────────────────────────
    {
        // North exit → Route2
        auto e = CreateEntity("ExitNorth");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 0.0f, 32.0f);

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::AABB;
        col.halfExtents = glm::vec3(4.0f, 3.0f, 1.5f);
        col.isTrigger = true;
        col.layer = physics::LAYER_TRIGGER;
        col.mask = physics::LAYER_PLAYER;
        GetRegistry().AddComponent<physics::ColliderComponent>(e, col);

        auto& zt = GetRegistry().AddComponent<ecs::ZoneTransitionComponent>(e);
        zt.targetScene = "Route2";
        zt.spawnPosition = glm::vec3(0.0f, 5.0f, -25.0f); // south end of Route2
    }

    // ─── Sun light ───────────────────────────────────────────────────────────
    {
        auto e = CreateEntity("SunLight");
        auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
        t.position = glm::vec3(0.0f, 20.0f, 0.0f);
        auto& pl = GetRegistry().AddComponent<ecs::PointLightComponent>(e);
        pl.color = glm::vec3(1.0f, 0.95f, 0.8f);
        pl.intensity = 25.0f;
    }

    std::cout << "Route1Scene: Scene ready (" << GetRegistry().EntityCount() << " entities)" << std::endl;
}

void Route1Scene::OnExit() {
    mTerrainModel.reset();
    mPlayerModel.reset();
    mTrunkModel.reset();
    mCanopyModel.reset();
    mRockModel.reset();
    mGrassModel.reset();
    mNPCModel.reset();
    mFencePostModel.reset();
    Scene::OnExit();
}

void Route1Scene::Update(float dt) {
    Scene::Update(dt);
}

// ─── Helper: Tree (trunk cube + canopy sphere, static collider) ──────────────

void Route1Scene::CreateTree(const std::string& name, const glm::vec3& pos) {
    // Trunk: tall thin box
    auto trunk = CreateEntity(name + "_Trunk");
    auto& tt = GetRegistry().AddComponent<ecs::TransformComponent>(trunk);
    tt.position = pos + glm::vec3(0.0f, 1.0f, 0.0f); // center of trunk
    tt.scale = glm::vec3(0.3f, 2.0f, 0.3f);

    auto& tr = GetRegistry().AddComponent<ecs::RenderComponent>(trunk);
    tr.model = mTrunkModel.get();
    tr.primitiveDesc = "cube:1:0.45:0.28:0.12";
    tr.castShadow = true;

    physics::ColliderComponent tcol;
    tcol.type = physics::ColliderComponent::Type::AABB;
    tcol.halfExtents = glm::vec3(0.15f, 1.0f, 0.15f);
    tcol.layer = physics::LAYER_STATIC;
    tcol.mask = physics::LAYER_PLAYER | physics::LAYER_NPC | physics::LAYER_POKEMON;
    GetRegistry().AddComponent<physics::ColliderComponent>(trunk, tcol);

    // Canopy: sphere on top
    auto canopy = CreateEntity(name + "_Canopy");
    auto& ct = GetRegistry().AddComponent<ecs::TransformComponent>(canopy);
    ct.position = pos + glm::vec3(0.0f, 2.8f, 0.0f);
    ct.scale = glm::vec3(1.5f, 1.2f, 1.5f);

    auto& cr = GetRegistry().AddComponent<ecs::RenderComponent>(canopy);
    cr.model = mCanopyModel.get();
    cr.primitiveDesc = "sphere:1:10:6:0.15:0.55:0.15";
    cr.castShadow = true;
}

// ─── Helper: Rock (sphere, static collider) ──────────────────────────────────

void Route1Scene::CreateRock(const std::string& name, const glm::vec3& pos, float scale) {
    auto e = CreateEntity(name);
    auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
    t.position = pos + glm::vec3(0.0f, scale * 0.3f, 0.0f); // half-buried
    t.scale = glm::vec3(scale);

    auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
    r.model = mRockModel.get();
    r.primitiveDesc = "sphere:1:8:6:0.5:0.5:0.48";
    r.castShadow = true;

    physics::ColliderComponent col;
    col.type = physics::ColliderComponent::Type::Sphere;
    col.radius = scale * 0.5f;
    col.layer = physics::LAYER_STATIC;
    col.mask = physics::LAYER_PLAYER | physics::LAYER_NPC | physics::LAYER_POKEMON;
    GetRegistry().AddComponent<physics::ColliderComponent>(e, col);
}

// ─── Helper: Tall Grass zone (visual plane + trigger collider) ───────────────

void Route1Scene::CreateGrassZone(const std::string& name, const glm::vec3& pos, float radius) {
    auto e = CreateEntity(name);
    auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
    t.position = pos + glm::vec3(0.0f, 0.05f, 0.0f); // slightly above terrain
    t.scale = glm::vec3(radius * 2.0f, 1.0f, radius * 2.0f);

    auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
    r.model = mGrassModel.get();
    r.primitiveDesc = "plane:1:1:0.3:0.7:0.2";
    r.castShadow = false;

    physics::ColliderComponent col;
    col.type = physics::ColliderComponent::Type::Sphere;
    col.radius = radius;
    col.isTrigger = true;
    col.layer = physics::LAYER_TRIGGER;
    col.mask = physics::LAYER_PLAYER;
    GetRegistry().AddComponent<physics::ColliderComponent>(e, col);
}

// ─── Helper: Fence post (small thin cube, static collider) ───────────────────

void Route1Scene::CreateFencePost(const std::string& name, const glm::vec3& pos) {
    auto e = CreateEntity(name);
    auto& t = GetRegistry().AddComponent<ecs::TransformComponent>(e);
    t.position = pos + glm::vec3(0.0f, 0.4f, 0.0f);
    t.scale = glm::vec3(0.15f, 0.8f, 0.15f);

    auto& r = GetRegistry().AddComponent<ecs::RenderComponent>(e);
    r.model = mFencePostModel.get();
    r.primitiveDesc = "cube:1:0.6:0.4:0.2";
    r.castShadow = true;

    physics::ColliderComponent col;
    col.type = physics::ColliderComponent::Type::AABB;
    col.halfExtents = glm::vec3(0.075f, 0.4f, 0.075f);
    col.layer = physics::LAYER_STATIC;
    col.mask = physics::LAYER_PLAYER;
    GetRegistry().AddComponent<physics::ColliderComponent>(e, col);
}
