#pragma once

#include <string>
#include <vector>
#include <functional>
#include <unordered_map>
#include <filesystem>
#include <sol/sol.hpp>
#include <json.hpp>
#include "Entity.h"
#include "ScriptProperty.h"
#include "CoroutineManager.h"

class CameraController;
using json = nlohmann::json;

class Camera;
namespace ecs { class Registry; }
namespace physics { class CollisionSystem; }

namespace scripting {

class ScriptEngine {
public:
    static ScriptEngine& Instance();

    void Init();
    void Shutdown();

    // Script management
    sol::table LoadScript(const std::string& path);
    sol::table CreateScriptInstance(const std::string& path, ecs::Entity entity, ecs::Registry& registry);
    void DestroyScriptInstance(sol::table& instance);

    // Hot-reload
    void CheckHotReload(float dt);
    void ReloadAllScripts();

    // Hot-reload callback (notifies ScriptSystem to re-cache functions)
    using HotReloadCallback = std::function<void(const std::string& scriptPath)>;
    void SetHotReloadCallback(HotReloadCallback cb) { mHotReloadCallback = std::move(cb); }

    // Global scripts (not attached to entities)
    void RunGlobalScript(const std::string& path);

    // Access to Lua state
    sol::state& GetLuaState();

    // Error handling
    static void LogError(const std::string& context, const std::string& msg);

    // Property system (C3)
    const ScriptPropertySchema& GetPropertySchema(const std::string& scriptPath);
    void ApplyPropertyDefaults(sol::table instance, const ScriptPropertySchema& schema);
    void ApplyPropertyOverrides(sol::table instance, const ScriptPropertySchema& schema, const json& overrides);

    // Coroutine manager (C3)
    CoroutineManager& GetCoroutineManager() { return mCoroutineManager; }

    // System references
    void SetRegistry(ecs::Registry* registry);
    void SetCollisionSystem(physics::CollisionSystem* collision);
    void SetCamera(::Camera* camera) { mCamera = camera; }
    void SetCameraController(::CameraController* ctrl) { mCameraController = ctrl; }

    ecs::Registry* GetRegistry() const { return mRegistry; }
    physics::CollisionSystem* GetCollisionSystem() const { return mCollisionSystem; }
    ::Camera* GetCamera() const { return mCamera; }

    float GetDeltaTime() const { return mDeltaTime; }
    float GetTime() const { return mTime; }
    void SetDeltaTime(float dt) { mDeltaTime = dt; }
    void SetTime(float time) { mTime = time; }

    bool IsInitialized() const { return mInitialized; }

    // Instance tracking for hot-reload
    void TrackInstance(const std::string& scriptPath, sol::table instance);
    void UntrackInstance(const std::string& scriptPath, sol::table instance);

private:
    ScriptEngine() = default;
    ~ScriptEngine() = default;
    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;

    sol::state mLua;
    bool mInitialized = false;

    // Loaded class tables keyed by script path
    std::unordered_map<std::string, sol::table> mLoadedScripts;

    // File modification times for hot-reload
    std::unordered_map<std::string, std::filesystem::file_time_type> mFileTimestamps;
    float mHotReloadTimer = 0.0f;
    static constexpr float HOT_RELOAD_INTERVAL = 1.0f;

    // System references
    ecs::Registry* mRegistry = nullptr;
    physics::CollisionSystem* mCollisionSystem = nullptr;
    ::Camera* mCamera = nullptr;
    ::CameraController* mCameraController = nullptr;

    float mDeltaTime = 0.0f;
    float mTime = 0.0f;

    // Instances tracking for hot-reload (scriptPath -> list of instance tables)
    std::unordered_map<std::string, std::vector<sol::table>> mInstances;

    // Property schema cache (C3)
    std::unordered_map<std::string, ScriptPropertySchema> mPropertySchemas;

    // Hot-reload callback
    HotReloadCallback mHotReloadCallback;

    // Coroutine manager
    CoroutineManager mCoroutineManager;

    void RegisterBindings();
    ScriptPropertySchema ExtractPropertySchema(const sol::table& classTable);
};

} // namespace scripting
