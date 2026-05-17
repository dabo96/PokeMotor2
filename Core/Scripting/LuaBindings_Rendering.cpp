#include "LuaBindings_Rendering.h"
#include "ScriptEngine.h"
#include "ScriptComponent.h"
#include "ResourceManager.h"
#include "Registry.h"
#include "CommonComponents.h"
#include "Entity.h"

#include <iostream>

namespace scripting {

void RegisterRenderingBindings(sol::state& lua)
{
    // -------------------------------------------------------------------------
    // Log namespace
    // -------------------------------------------------------------------------
    auto logNs = lua.create_named_table("Log");

    logNs["info"] = [](const std::string& msg) {
        std::cout << "[Lua] " << msg << std::endl;
    };

    logNs["warn"] = [](const std::string& msg) {
        std::cout << "[Lua WARN] " << msg << std::endl;
    };

    logNs["error"] = [](const std::string& msg) {
        std::cerr << "[Lua ERROR] " << msg << std::endl;
    };

    // -------------------------------------------------------------------------
    // Engine namespace
    // -------------------------------------------------------------------------
    auto engineNs = lua.create_named_table("Engine");

    engineNs["getDeltaTime"] = []() -> float {
        return ScriptEngine::Instance().GetDeltaTime();
    };

    engineNs["getTime"] = []() -> float {
        return ScriptEngine::Instance().GetTime();
    };

    engineNs["attachScript"] = [](ecs::Entity entity, const std::string& scriptPath) {
        auto& engine = ScriptEngine::Instance();
        auto* registry = engine.GetRegistry();
        if (!registry) return;
        if (!registry->IsAlive(entity)) return;

        if (registry->HasComponent<ScriptComponent>(entity)) return;

        auto& sc = registry->AddComponent<ScriptComponent>(entity);
        sc.scriptPath = scriptPath;
        sc.initialized = false;
    };

    // -------------------------------------------------------------------------
    // Resources namespace
    // -------------------------------------------------------------------------
    auto resourcesNs = lua.create_named_table("Resources");

    resourcesNs["loadModel"] = [](const std::string& path) -> bool {
        auto model = ResourceManager::Instance().LoadModel(path);
        return model != nullptr;
    };

    // Load model and set it on an entity's RenderComponent (safe: ResourceManager owns the shared_ptr)
    resourcesNs["setEntityModel"] = [](ecs::Entity entity, const std::string& path) -> bool {
        auto& engine = ScriptEngine::Instance();
        auto* registry = engine.GetRegistry();
        if (!registry || !registry->IsAlive(entity)) return false;

        auto model = ResourceManager::Instance().LoadModel(path);
        if (!model) return false;

        if (!registry->HasComponent<ecs::RenderComponent>(entity)) {
            auto& rc = registry->AddComponent<ecs::RenderComponent>(entity);
            rc.model = model.get();
        } else {
            auto& rc = registry->GetComponent<ecs::RenderComponent>(entity);
            rc.model = model.get();
        }
        return true;
    };

    // -------------------------------------------------------------------------
    // Sprite namespace (runtime sprite property control)
    // -------------------------------------------------------------------------
    auto spriteNs = lua.create_named_table("Sprite");

    spriteNs["setUnlit"] = [](ecs::Entity entity, bool unlit) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).unlit = unlit;
    };

    spriteNs["setFlipX"] = [](ecs::Entity entity, bool flip) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).flipX = flip;
    };

    spriteNs["setFlipY"] = [](ecs::Entity entity, bool flip) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).flipY = flip;
    };

    spriteNs["setColor"] = [](ecs::Entity entity, float r, float g, float b, sol::optional<float> a) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        auto& sp = reg->GetComponent<ecs::SpriteComponent>(entity);
        sp.color = glm::vec4(r, g, b, a.value_or(sp.color.a));
    };

    spriteNs["setFrame"] = [](ecs::Entity entity, int frame) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).currentFrame = frame;
    };

    spriteNs["setVisible"] = [](ecs::Entity entity, bool visible) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).visible = visible;
    };

    spriteNs["setSize"] = [](ecs::Entity entity, float w, float h) {
        auto* reg = ScriptEngine::Instance().GetRegistry();
        if (!reg || !reg->IsAlive(entity)) return;
        if (!reg->HasComponent<ecs::SpriteComponent>(entity)) return;
        reg->GetComponent<ecs::SpriteComponent>(entity).size = glm::vec2(w, h);
    };
}

} // namespace scripting
