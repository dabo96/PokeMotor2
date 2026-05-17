#include "LuaBindings_ECS.h"
#include "ScriptEngine.h"
#include "ScriptComponent.h"
#include "Registry.h"
#include "CommonComponents.h"
#include "CollisionSystem.h"
#include "Entity.h"

namespace scripting {

// Wrapper class exposing Registry to Lua as "World"
class LuaWorld {
public:
    explicit LuaWorld(ecs::Registry* reg) : mRegistry(reg) {}

    ecs::Entity createEntity() { return mRegistry->CreateEntity(); }
    void destroyEntity(ecs::Entity e) { mRegistry->DestroyEntity(e); }
    bool isAlive(ecs::Entity e) { return mRegistry->IsAlive(e); }
    size_t entityCount() { return mRegistry->EntityCount(); }

    // --- TransformComponent ---
    bool hasTransform(ecs::Entity e) { return mRegistry->HasComponent<ecs::TransformComponent>(e); }
    ecs::TransformComponent& getTransform(ecs::Entity e) { return mRegistry->GetComponent<ecs::TransformComponent>(e); }
    ecs::TransformComponent& addTransform(ecs::Entity e) { return mRegistry->AddComponent<ecs::TransformComponent>(e); }
    void removeTransform(ecs::Entity e) { mRegistry->RemoveComponent<ecs::TransformComponent>(e); }

    // --- TagComponent ---
    bool hasTag(ecs::Entity e) { return mRegistry->HasComponent<ecs::TagComponent>(e); }
    ecs::TagComponent& getTag(ecs::Entity e) { return mRegistry->GetComponent<ecs::TagComponent>(e); }
    ecs::TagComponent& addTag(ecs::Entity e, const std::string& name) {
        return mRegistry->AddComponent<ecs::TagComponent>(e, ecs::TagComponent{name});
    }

    // --- RigidBodyComponent ---
    bool hasRigidBody(ecs::Entity e) { return mRegistry->HasComponent<physics::RigidBodyComponent>(e); }
    physics::RigidBodyComponent& getRigidBody(ecs::Entity e) { return mRegistry->GetComponent<physics::RigidBodyComponent>(e); }
    physics::RigidBodyComponent& addRigidBody(ecs::Entity e) { return mRegistry->AddComponent<physics::RigidBodyComponent>(e); }
    void removeRigidBody(ecs::Entity e) { mRegistry->RemoveComponent<physics::RigidBodyComponent>(e); }

    // --- ColliderComponent ---
    bool hasCollider(ecs::Entity e) { return mRegistry->HasComponent<physics::ColliderComponent>(e); }
    physics::ColliderComponent& getCollider(ecs::Entity e) { return mRegistry->GetComponent<physics::ColliderComponent>(e); }
    physics::ColliderComponent& addCollider(ecs::Entity e) { return mRegistry->AddComponent<physics::ColliderComponent>(e); }
    void removeCollider(ecs::Entity e) { mRegistry->RemoveComponent<physics::ColliderComponent>(e); }

    // --- RenderComponent ---
    bool hasRender(ecs::Entity e) { return mRegistry->HasComponent<ecs::RenderComponent>(e); }
    ecs::RenderComponent& getRender(ecs::Entity e) { return mRegistry->GetComponent<ecs::RenderComponent>(e); }

    // --- ScriptComponent ---
    bool hasScript(ecs::Entity e) { return mRegistry->HasComponent<ScriptComponent>(e); }

    // --- Find by name ---
    ecs::Entity findByName(const std::string& name) {
        ecs::Entity found = ecs::NULL_ENTITY;
        mRegistry->Each<ecs::TagComponent>([&](ecs::Entity e, ecs::TagComponent& tag) {
            if (tag.name == name) found = e;
        });
        return found;
    }

    // --- Iteration ---
    void eachTransform(sol::function callback) {
        mRegistry->Each<ecs::TransformComponent>([&](ecs::Entity e, ecs::TransformComponent& t) {
            callback(e, std::ref(t));
        });
    }

    void eachTag(sol::function callback) {
        mRegistry->Each<ecs::TagComponent>([&](ecs::Entity e, ecs::TagComponent& t) {
            callback(e, std::ref(t));
        });
    }

    // --- Attach script at runtime ---
    void attachScript(ecs::Entity e, const std::string& scriptPath) {
        if (mRegistry->HasComponent<ScriptComponent>(e)) {
            // Already has a script — don't add another
            return;
        }
        auto& sc = mRegistry->AddComponent<ScriptComponent>(e);
        sc.scriptPath = scriptPath;
        sc.initialized = false;
    }

    ecs::Registry* GetRegistry() const { return mRegistry; }

private:
    ecs::Registry* mRegistry;
};

void RegisterECSBindings(sol::state& lua)
{
    // Entity type alias (just uint32_t, but give it a name)
    lua["NULL_ENTITY"] = ecs::NULL_ENTITY;

    // -------------------------------------------------------------------------
    // TransformComponent
    // -------------------------------------------------------------------------
    lua.new_usertype<ecs::TransformComponent>("Transform",
        "position", &ecs::TransformComponent::position,
        "rotation", &ecs::TransformComponent::rotation,
        "scale", &ecs::TransformComponent::scale,
        "getMatrix", &ecs::TransformComponent::GetMatrix
    );

    // -------------------------------------------------------------------------
    // TagComponent
    // -------------------------------------------------------------------------
    lua.new_usertype<ecs::TagComponent>("Tag",
        "name", &ecs::TagComponent::name,
        "layer", &ecs::TagComponent::layer
    );

    // -------------------------------------------------------------------------
    // RigidBodyComponent
    // -------------------------------------------------------------------------
    lua.new_usertype<physics::RigidBodyComponent>("RigidBody",
        "velocity", &physics::RigidBodyComponent::velocity,
        "acceleration", &physics::RigidBodyComponent::acceleration,
        "gravity", &physics::RigidBodyComponent::gravity,
        "useGravity", &physics::RigidBodyComponent::useGravity,
        "grounded", &physics::RigidBodyComponent::grounded
    );

    // -------------------------------------------------------------------------
    // ColliderComponent
    // -------------------------------------------------------------------------
    lua.new_usertype<physics::ColliderComponent>("Collider",
        "offset", &physics::ColliderComponent::offset,
        "halfExtents", &physics::ColliderComponent::halfExtents,
        "radius", &physics::ColliderComponent::radius,
        "height", &physics::ColliderComponent::height,
        "isTrigger", &physics::ColliderComponent::isTrigger,
        "layer", &physics::ColliderComponent::layer,
        "mask", &physics::ColliderComponent::mask
    );

    // -------------------------------------------------------------------------
    // RenderComponent (read-only visibility control)
    // -------------------------------------------------------------------------
    lua.new_usertype<ecs::RenderComponent>("RenderComp",
        "visible", &ecs::RenderComponent::visible,
        "castShadow", &ecs::RenderComponent::castShadow
    );

    // -------------------------------------------------------------------------
    // CollisionLayer enum
    // -------------------------------------------------------------------------
    lua.new_enum("Layer",
        "Default", physics::LAYER_DEFAULT,
        "Player", physics::LAYER_PLAYER,
        "NPC", physics::LAYER_NPC,
        "Pokemon", physics::LAYER_POKEMON,
        "Terrain", physics::LAYER_TERRAIN,
        "Trigger", physics::LAYER_TRIGGER,
        "Static", physics::LAYER_STATIC,
        "All", physics::LAYER_ALL
    );

    // -------------------------------------------------------------------------
    // World (Registry wrapper)
    // -------------------------------------------------------------------------
    lua.new_usertype<LuaWorld>("World",
        // Entity management
        "createEntity", &LuaWorld::createEntity,
        "destroyEntity", &LuaWorld::destroyEntity,
        "isAlive", &LuaWorld::isAlive,
        "entityCount", &LuaWorld::entityCount,

        // Transform
        "hasTransform", &LuaWorld::hasTransform,
        "getTransform", &LuaWorld::getTransform,
        "addTransform", &LuaWorld::addTransform,
        "removeTransform", &LuaWorld::removeTransform,

        // Tag
        "hasTag", &LuaWorld::hasTag,
        "getTag", &LuaWorld::getTag,
        "addTag", &LuaWorld::addTag,

        // RigidBody
        "hasRigidBody", &LuaWorld::hasRigidBody,
        "getRigidBody", &LuaWorld::getRigidBody,
        "addRigidBody", &LuaWorld::addRigidBody,
        "removeRigidBody", &LuaWorld::removeRigidBody,

        // Collider
        "hasCollider", &LuaWorld::hasCollider,
        "getCollider", &LuaWorld::getCollider,
        "addCollider", &LuaWorld::addCollider,
        "removeCollider", &LuaWorld::removeCollider,

        // Render
        "hasRender", &LuaWorld::hasRender,
        "getRender", &LuaWorld::getRender,

        // Script
        "hasScript", &LuaWorld::hasScript,
        "attachScript", &LuaWorld::attachScript,

        // Query
        "findByName", &LuaWorld::findByName,
        "eachTransform", &LuaWorld::eachTransform,
        "eachTag", &LuaWorld::eachTag
    );

    // world global starts as nil — set via SetWorldGlobal when registry is available
    lua["world"] = sol::nil;
}

void SetWorldGlobal(sol::state& lua, ecs::Registry* registry)
{
    if (registry) {
        lua["world"] = LuaWorld(registry);
    } else {
        lua["world"] = sol::nil;
    }
}

} // namespace scripting
