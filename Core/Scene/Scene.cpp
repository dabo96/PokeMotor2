#include "Scene.h"
#include "../../Rendering/Model.h"
#include "../../Rendering/LODModel.h"
#include "../../Rendering/Animator.h"
#include "../../Rendering/TerrainGenerator.h"
#include "../ECS/TransformSystem.h"
#include <iostream>

namespace scene {

static ecs::TransformSystem sTransformSystem;

Scene::Scene(const std::string& name) : mName(name) {}

void Scene::OnEnter() {
    // Generate terrain from heightmap if configured
    if (!terrainConfig.heightmapPath.empty()) {
        auto result = TerrainGenerator::Generate(terrainConfig);
        if (result.model) {
            mTerrainModel = result.model;
            auto terrainEntity = CreateStaticModel("Terrain", mTerrainModel.get(), glm::vec3(0.0f));

            auto collider = std::make_shared<physics::TerrainCollider>();
            collider->BuildFromMesh(result.positions, result.indices);
            mCollisionSystem.SetTerrain(collider);

            std::cout << "Scene: Terrain loaded from " << terrainConfig.heightmapPath << std::endl;
        }
    }
}

void Scene::OnExit() {
    mRegistry.Clear();
}

void Scene::Update(float dt) {
    // Transform hierarchy propagation (parent → child world matrices)
    sTransformSystem.Update(mRegistry, dt);

    mCollisionSystem.Update(mRegistry, dt);
}

void Scene::SetParent(ecs::Entity child, ecs::Entity parent) {
    // Set parent on child
    if (!mRegistry.HasComponent<ecs::ParentComponent>(child)) {
        mRegistry.AddComponent<ecs::ParentComponent>(child, ecs::ParentComponent{parent});
    } else {
        // Remove from old parent's children list first
        RemoveParent(child);
        mRegistry.GetComponent<ecs::ParentComponent>(child).parent = parent;
    }

    // Add child to parent's children list
    if (!mRegistry.HasComponent<ecs::ChildrenComponent>(parent)) {
        mRegistry.AddComponent<ecs::ChildrenComponent>(parent, ecs::ChildrenComponent{});
    }
    auto& children = mRegistry.GetComponent<ecs::ChildrenComponent>(parent);
    children.children.push_back(child);
}

void Scene::RemoveParent(ecs::Entity child) {
    if (!mRegistry.HasComponent<ecs::ParentComponent>(child)) return;

    ecs::Entity parent = mRegistry.GetComponent<ecs::ParentComponent>(child).parent;

    // Remove from parent's children list
    if (mRegistry.IsAlive(parent) && mRegistry.HasComponent<ecs::ChildrenComponent>(parent)) {
        auto& children = mRegistry.GetComponent<ecs::ChildrenComponent>(parent).children;
        children.erase(std::remove(children.begin(), children.end(), child), children.end());
    }

    mRegistry.RemoveComponent<ecs::ParentComponent>(child);
}

ecs::Entity Scene::CreateEntity(const std::string& name) {
    auto entity = mRegistry.CreateEntity();
    if (!name.empty()) {
        mRegistry.AddComponent<ecs::TagComponent>(entity, ecs::TagComponent{name});
    }
    return entity;
}

ecs::Entity Scene::CreateStaticModel(const std::string& name, Model* model,
                                      const glm::vec3& position,
                                      const glm::vec3& scale,
                                      const glm::quat& rotation,
                                      const std::string& modelPath) {
    auto entity = CreateEntity(name);
    auto& transform = mRegistry.AddComponent<ecs::TransformComponent>(entity);
    transform.position = position;
    transform.scale = scale;
    transform.rotation = rotation;

    auto& render = mRegistry.AddComponent<ecs::RenderComponent>(entity);
    render.model = model;
    render.modelPath = modelPath;

    return entity;
}

ecs::Entity Scene::CreateStaticLODModel(const std::string& name, LODModel* model,
                                         const glm::vec3& position,
                                         const glm::vec3& scale) {
    auto entity = CreateEntity(name);
    auto& transform = mRegistry.AddComponent<ecs::TransformComponent>(entity);
    transform.position = position;
    transform.scale = scale;

    auto& render = mRegistry.AddComponent<ecs::RenderComponent>(entity);
    render.lodModel = model;

    return entity;
}

ecs::Entity Scene::CreateAnimatedModel(const std::string& name, Model* model,
                                        const glm::vec3& position,
                                        const glm::vec3& scale,
                                        bool autoPlay) {
    auto entity = CreateStaticModel(name, model, position, scale);

    if (model && model->HasAnimations()) {
        auto animator = std::make_shared<anim::Animator>();
        animator->SetSkeleton(model->GetSkeletonRoot());
        animator->SetBoneInfoMap(model->GetBoneInfoMap());
        animator->SetBoneCount(model->GetBoneCount());
        for (auto& clip : model->GetAnimationClips()) {
            animator->AddClip(clip);
        }

        auto& animComp = mRegistry.AddComponent<ecs::AnimationComponent>(entity);
        animComp.animator = animator;
        animComp.loop = true;

        if (autoPlay && animator->GetClipCount() > 0) {
            animator->PlayClip(0, true);
            animComp.currentClip = 0;
            animComp.playing = true;
        }
    }

    return entity;
}

glm::vec3 Scene::FindSpawnPoint(const std::string& spawnId) const {
    if (spawnId.empty()) return playerSpawnPosition;

    auto& reg = const_cast<ecs::Registry&>(mRegistry);
    for (auto [entity, sp, transform] :
         reg.GetView<ecs::SpawnPointComponent, ecs::TransformComponent>()) {
        if (sp.spawnId == spawnId) {
            return transform.position;
        }
    }

    std::cerr << "Scene: Spawn point '" << spawnId << "' not found, using default" << std::endl;
    return playerSpawnPosition;
}

} // namespace scene
