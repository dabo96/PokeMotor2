#include "ScriptSystem.h"
#include "ScriptComponent.h"
#include "ScriptEngine.h"
#include "CommonComponents.h"

namespace scripting {

void ScriptSystem::Init(ecs::Registry& registry)
{
    if (mInitialized) return;

    auto& engine = ScriptEngine::Instance();

    // Subscribe to collision events — forward to Lua OnCollision callbacks
    mCollisionListenerID = events::EventBus::Instance().Subscribe<events::CollisionEvent>(
        [&registry](const events::CollisionEvent& evt) {
            auto callOnCollision = [&](ecs::Entity self, ecs::Entity other,
                                       const glm::vec3& point, const glm::vec3& normal) {
                if (!registry.HasComponent<ScriptComponent>(self)) return;
                auto& sc = registry.GetComponent<ScriptComponent>(self);
                if (!sc.initialized || !sc.onCollision.valid()) return;

                auto result = sc.onCollision(sc.instance, other, point, normal);
                if (!result.valid()) {
                    sol::error err = result;
                    ScriptEngine::LogError("OnCollision", err.what());
                }
            };

            callOnCollision(evt.entityA, evt.entityB, evt.contactPoint, evt.contactNormal);
            callOnCollision(evt.entityB, evt.entityA, evt.contactPoint, -evt.contactNormal);
        }
    );

    // Subscribe to trigger events — forward to Lua OnTriggerEnter/Exit
    mTriggerListenerID = events::EventBus::Instance().Subscribe<events::TriggerEvent>(
        [&registry](const events::TriggerEvent& evt) {
            auto callTrigger = [&](ecs::Entity self, ecs::Entity other, bool entered) {
                if (!registry.HasComponent<ScriptComponent>(self)) return;
                auto& sc = registry.GetComponent<ScriptComponent>(self);
                if (!sc.initialized) return;

                if (entered && sc.onTriggerEnter.valid()) {
                    auto result = sc.onTriggerEnter(sc.instance, other);
                    if (!result.valid()) {
                        sol::error err = result;
                        ScriptEngine::LogError("OnTriggerEnter", err.what());
                    }
                } else if (!entered && sc.onTriggerExit.valid()) {
                    auto result = sc.onTriggerExit(sc.instance, other);
                    if (!result.valid()) {
                        sol::error err = result;
                        ScriptEngine::LogError("OnTriggerExit", err.what());
                    }
                }
            };

            callTrigger(evt.trigger, evt.other, evt.entered);
            callTrigger(evt.other, evt.trigger, evt.entered);
        }
    );

    // Register hot-reload callback to re-cache functions and property schemas
    engine.SetHotReloadCallback([&registry](const std::string& scriptPath) {
        auto& eng = ScriptEngine::Instance();
        registry.Each<ScriptComponent>([&](ecs::Entity entity, ScriptComponent& sc) {
            if (sc.scriptPath == scriptPath && sc.initialized) {
                // Re-cache function references from updated class table
                sc.onCreate = sc.instance["OnCreate"];
                sc.onUpdate = sc.instance["OnUpdate"];
                sc.onFixedUpdate = sc.instance["OnFixedUpdate"];
                sc.onDestroy = sc.instance["OnDestroy"];
                sc.onCollision = sc.instance["OnCollision"];
                sc.onTriggerEnter = sc.instance["OnTriggerEnter"];
                sc.onTriggerExit = sc.instance["OnTriggerExit"];
                sc.onHotReload = sc.instance["OnHotReload"];
                // Re-cache property schema
                sc.propertySchema = &eng.GetPropertySchema(scriptPath);
            }
        });
    });

    mInitialized = true;
    std::cout << "[Scripting] ScriptSystem initialized" << std::endl;
}

void ScriptSystem::Update(ecs::Registry& registry, float dt)
{
    auto& engine = ScriptEngine::Instance();
    if (!engine.IsInitialized()) return;

    engine.SetDeltaTime(dt);

    // Initialize any newly-added scripts
    InitializeNewScripts(registry);

    // Check hot-reload
    engine.CheckHotReload(dt);

    // Call OnUpdate on all initialized scripts
    registry.Each<ScriptComponent>([&](ecs::Entity entity, ScriptComponent& sc) {
        if (!sc.initialized || !sc.onUpdate.valid()) return;

        auto result = sc.onUpdate(sc.instance, dt);
        if (!result.valid()) {
            sol::error err = result;
            ScriptEngine::LogError("OnUpdate(" + sc.scriptPath + ")", err.what());
        }
    });

    // Update coroutines (C3)
    engine.GetCoroutineManager().Update(dt);
}

void ScriptSystem::FixedUpdate(ecs::Registry& registry, float dt)
{
    auto& engine = ScriptEngine::Instance();
    if (!engine.IsInitialized()) return;

    registry.Each<ScriptComponent>([&](ecs::Entity entity, ScriptComponent& sc) {
        if (!sc.initialized || !sc.onFixedUpdate.valid()) return;

        auto result = sc.onFixedUpdate(sc.instance, dt);
        if (!result.valid()) {
            sol::error err = result;
            ScriptEngine::LogError("OnFixedUpdate(" + sc.scriptPath + ")", err.what());
        }
    });
}

void ScriptSystem::Shutdown(ecs::Registry& registry)
{
    // Call OnDestroy on all scripts
    registry.Each<ScriptComponent>([&](ecs::Entity entity, ScriptComponent& sc) {
        if (!sc.initialized || !sc.onDestroy.valid()) return;

        auto result = sc.onDestroy(sc.instance);
        if (!result.valid()) {
            sol::error err = result;
            ScriptEngine::LogError("OnDestroy(" + sc.scriptPath + ")", err.what());
        }
    });

    // Unsubscribe from events
    if (mCollisionListenerID != 0)
        events::EventBus::Instance().Unsubscribe(mCollisionListenerID);
    if (mTriggerListenerID != 0)
        events::EventBus::Instance().Unsubscribe(mTriggerListenerID);

    mInitialized = false;
}

void ScriptSystem::InitializeNewScripts(ecs::Registry& registry)
{
    auto& engine = ScriptEngine::Instance();

    registry.Each<ScriptComponent>([&](ecs::Entity entity, ScriptComponent& sc) {
        if (sc.initialized) return;
        if (sc.scriptPath.empty()) return;

        // Create instance from script class (applies property defaults)
        sc.instance = engine.CreateScriptInstance(sc.scriptPath, entity, registry);
        if (!sc.instance.valid()) {
            ScriptEngine::LogError("Init", "Failed to create instance for " + sc.scriptPath);
            return;
        }

        // Cache property schema
        sc.propertySchema = &engine.GetPropertySchema(sc.scriptPath);

        // Apply serialized property overrides (from scene file) on top of defaults
        if (!sc.propertyOverrides.empty()) {
            engine.ApplyPropertyOverrides(sc.instance, *sc.propertySchema, sc.propertyOverrides);
        }

        // Cache function references
        CacheFunctions(sc);

        sc.initialized = true;

        // Call OnCreate
        if (sc.onCreate.valid()) {
            auto result = sc.onCreate(sc.instance);
            if (!result.valid()) {
                sol::error err = result;
                ScriptEngine::LogError("OnCreate(" + sc.scriptPath + ")", err.what());
            }
        }
    });
}

void ScriptSystem::CacheFunctions(ScriptComponent& sc)
{
    if (!sc.instance.valid()) return;

    // Look up through metatable (__index = class table)
    sc.onCreate = sc.instance["OnCreate"];
    sc.onUpdate = sc.instance["OnUpdate"];
    sc.onFixedUpdate = sc.instance["OnFixedUpdate"];
    sc.onDestroy = sc.instance["OnDestroy"];
    sc.onCollision = sc.instance["OnCollision"];
    sc.onTriggerEnter = sc.instance["OnTriggerEnter"];
    sc.onTriggerExit = sc.instance["OnTriggerExit"];
    sc.onHotReload = sc.instance["OnHotReload"];
}

} // namespace scripting
