#include "TestScene.h"
#include "../Core/ResourceManager.h"
#include "../Rendering/Model.h"
#include "../Rendering/Primitives.h"
#include "../Rendering/TerrainGenerator.h"
#include "../Core/Scripting/ScriptComponent.h"
#include "../Core/Physics/CollisionSystem.h"
#include <iostream>

TestScene::TestScene() : Scene("TestScene") {
    hdrEnvironmentPath = "Assets/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
    directionalLightDir = glm::vec3(-0.5f, -1.0f, -0.3f);
}

void TestScene::OnEnter() {
    Scene::OnEnter();

    // Terrain with gentle rolling hills
    auto terrainResult = TerrainGenerator::GenerateFlat(100.0f, 100.0f, 10.0f, 128, glm::vec3(0.35f, 0.55f, 0.3f));
    if (terrainResult.model) {
        mFloorModel = terrainResult.model;
        CreateStaticModel("Terrain", mFloorModel.get(), glm::vec3(0.0f));

        auto collider = std::make_shared<physics::TerrainCollider>();
        collider->BuildFromMesh(terrainResult.positions, terrainResult.indices);
        GetCollisionSystem().SetTerrain(collider);

        std::cout << "TestScene: Terrain created (100x100, rolling hills)" << std::endl;
    }

    // Player character (sphere placeholder)
    {
        mPlayerModel = Primitives::CreateSphere(0.5f, 16, 8, glm::vec3(0.2f, 0.6f, 1.0f));

        auto playerEntity = CreateEntity("Player");
        auto& pt = GetRegistry().AddComponent<ecs::TransformComponent>(playerEntity);
        pt.position = glm::vec3(0.0f, 5.0f, 3.0f); // spawn above terrain

        auto& pr = GetRegistry().AddComponent<ecs::RenderComponent>(playerEntity);
        pr.model = mPlayerModel.get();
        pr.primitiveDesc = "sphere:0.5";

        auto& rb = GetRegistry().AddComponent<physics::RigidBodyComponent>(playerEntity);
        rb.useGravity = true;

        physics::ColliderComponent col;
        col.type = physics::ColliderComponent::Type::Sphere;
        col.radius = 0.5f;
        GetRegistry().AddComponent<physics::ColliderComponent>(playerEntity, col);

        auto& sc = GetRegistry().AddComponent<scripting::ScriptComponent>(playerEntity);
        sc.scriptPath = "Assets/Scripts/PlayerController.lua";

        // Third-person camera follows this entity
        GetRegistry().AddComponent<ecs::ThirdPersonCameraComponent>(playerEntity);

        std::cout << "TestScene: Player entity created." << std::endl;
    }

    std::cout << "TestScene: Scene ready." << std::endl;
}

void TestScene::OnExit() {
    mFloorModel.reset();
    mPlayerModel.reset();
    Scene::OnExit();
}

void TestScene::Update(float dt) {
    Scene::Update(dt);
}
