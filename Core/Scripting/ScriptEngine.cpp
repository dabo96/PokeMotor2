#include "ScriptEngine.h"
#include "ScriptComponent.h"
#include "../Debug/DebugConsole.h"
#include "LuaBindings_ECS.h"
#include "Registry.h"
#include "CommonComponents.h"
#include "CollisionSystem.h"
#include "../Camera.h"
#include "../CameraController.h"

// Binding registration declarations
namespace scripting {
    void RegisterMathBindings(sol::state& lua);
    void RegisterECSBindings(sol::state& lua);
    void RegisterInputBindings(sol::state& lua);
    void RegisterPhysicsBindings(sol::state& lua);
    void RegisterEventsBindings(sol::state& lua);
    void RegisterSceneBindings(sol::state& lua);
    void RegisterRenderingBindings(sol::state& lua);
    void RegisterAudioBindings(sol::state& lua);
    void RegisterAnimationBindings(sol::state& lua);
    void RegisterDebugBindings(sol::state& lua);
    void RegisterGameUIBindings(sol::state& lua);
    void RegisterFileSystemBindings(sol::state& lua);
    void RegisterTweenBindings(sol::state& lua);
}

namespace scripting {

ScriptEngine& ScriptEngine::Instance()
{
    static ScriptEngine instance;
    return instance;
}

void ScriptEngine::Init()
{
    if (mInitialized) return;

    mLua.open_libraries(
        sol::lib::base,
        sol::lib::package,
        sol::lib::string,
        sol::lib::table,
        sol::lib::math,
        sol::lib::os,
        sol::lib::io,
        sol::lib::coroutine
    );

    // Add scripts directory to Lua package path
    std::string scriptPath = "scripts/?.lua;scripts/?/init.lua";
    mLua["package"]["path"] = scriptPath + ";" + mLua["package"]["path"].get<std::string>();

    RegisterBindings();

    mInitialized = true;
    std::cout << "[Scripting] ScriptEngine initialized" << std::endl;
}

void ScriptEngine::Shutdown()
{
    if (!mInitialized) return;

    // Clear all tracked instances
    mInstances.clear();
    mLoadedScripts.clear();
    mFileTimestamps.clear();

    // Collect garbage before destroying state
    mLua.collect_garbage();

    mInitialized = false;
    std::cout << "[Scripting] ScriptEngine shut down" << std::endl;
}

void ScriptEngine::RegisterBindings()
{
    RegisterMathBindings(mLua);
    RegisterECSBindings(mLua);
    RegisterInputBindings(mLua);
    RegisterPhysicsBindings(mLua);
    RegisterEventsBindings(mLua);
    RegisterSceneBindings(mLua);
    RegisterRenderingBindings(mLua);
    RegisterAudioBindings(mLua);
    RegisterAnimationBindings(mLua);
    RegisterDebugBindings(mLua);
    RegisterGameUIBindings(mLua);
    RegisterFileSystemBindings(mLua);
    RegisterTweenBindings(mLua);

    // Coroutine support (C3)
    mLua.set_function("StartCoroutine", [this](sol::table instance, sol::function fn) {
        ecs::Entity entity = instance["entity"].get_or<ecs::Entity>(ecs::NULL_ENTITY);
        mCoroutineManager.StartCoroutine(mLua, fn, instance, entity);
    });

    // Camera bindings
    auto cameraNs = mLua.create_named_table("Camera");

    // Read-only state
    cameraNs["getPosition"] = [this]() -> glm::vec3 {
        return mCamera ? mCamera->Position : glm::vec3(0.0f);
    };
    cameraNs["getFront"] = [this]() -> glm::vec3 {
        return mCamera ? mCamera->Front : glm::vec3(0.0f, 0.0f, -1.0f);
    };
    cameraNs["getRight"] = [this]() -> glm::vec3 {
        return mCamera ? mCamera->Right : glm::vec3(1.0f, 0.0f, 0.0f);
    };
    cameraNs["getUp"] = [this]() -> glm::vec3 {
        return mCamera ? mCamera->Up : glm::vec3(0.0f, 1.0f, 0.0f);
    };

    // Mode management
    cameraNs["setMode"] = [this](const std::string& mode) {
        if (!mCameraController) return;
        if (mode == "thirdperson") mCameraController->SetMode(CameraController::Mode::ThirdPerson);
        else if (mode == "fixed")  mCameraController->SetMode(CameraController::Mode::Fixed);
        else if (mode == "follow") mCameraController->SetMode(CameraController::Mode::Follow);
        else if (mode == "cinematic") mCameraController->SetMode(CameraController::Mode::Cinematic);
    };
    cameraNs["getMode"] = [this]() -> std::string {
        if (!mCameraController) return "thirdperson";
        switch (mCameraController->GetMode()) {
            case CameraController::Mode::ThirdPerson: return "thirdperson";
            case CameraController::Mode::Fixed:       return "fixed";
            case CameraController::Mode::Follow:      return "follow";
            case CameraController::Mode::Cinematic:    return "cinematic";
        }
        return "thirdperson";
    };

    // Camera shake
    cameraNs["shake"] = [this](float intensity, float duration) {
        if (mCameraController) mCameraController->Shake(intensity, duration);
    };

    // FOV tween
    cameraNs["tweenFOV"] = [this](float targetFOV, float duration) {
        if (mCameraController) mCameraController->TweenFOV(targetFOV, duration);
    };

    // Distance tween (ThirdPerson mode)
    cameraNs["tweenDistance"] = [this](float targetDist, float duration) {
        if (mCameraController) mCameraController->TweenDistance(targetDist, duration);
    };

    // Fixed mode
    cameraNs["setFixedPosition"] = [this](float x, float y, float z) {
        if (mCameraController) mCameraController->SetFixedPosition(glm::vec3(x, y, z));
    };
    cameraNs["setFixedLookAt"] = [this](float x, float y, float z) {
        if (mCameraController) mCameraController->SetFixedLookAt(glm::vec3(x, y, z));
    };

    // Follow mode
    cameraNs["setFollowOffset"] = [this](float x, float y, float z) {
        if (mCameraController) mCameraController->SetFollowOffset(glm::vec3(x, y, z));
    };

    // Spline paths (cinematic)
    cameraNs["startPath"] = [this](sol::table posTable, sol::table lookTable,
                                    float duration, sol::optional<bool> loop) {
        if (!mCameraController) return;
        std::vector<glm::vec3> positions, lookAts;
        for (auto& [k, v] : posTable) {
            sol::table pt = v.as<sol::table>();
            positions.push_back(glm::vec3(pt[1].get<float>(), pt[2].get<float>(), pt[3].get<float>()));
        }
        for (auto& [k, v] : lookTable) {
            sol::table pt = v.as<sol::table>();
            lookAts.push_back(glm::vec3(pt[1].get<float>(), pt[2].get<float>(), pt[3].get<float>()));
        }
        mCameraController->StartPath(positions, lookAts, duration, loop.value_or(false));
    };
    cameraNs["stopPath"] = [this]() {
        if (mCameraController) mCameraController->StopPath();
    };
    cameraNs["isPathActive"] = [this]() -> bool {
        return mCameraController && mCameraController->IsPathActive();
    };
    cameraNs["getPathProgress"] = [this]() -> float {
        return mCameraController ? mCameraController->GetPathProgress() : 0.0f;
    };
}

sol::table ScriptEngine::LoadScript(const std::string& path)
{
    // Check cache first
    auto it = mLoadedScripts.find(path);
    if (it != mLoadedScripts.end()) {
        return it->second;
    }

    // Execute script file — expects it to return a table (the "class")
    auto result = mLua.safe_script_file(path, sol::script_pass_on_error);
    if (!result.valid()) {
        sol::error err = result;
        LogError("LoadScript(" + path + ")", err.what());
        return sol::nil;
    }

    sol::object obj = result;
    if (obj.get_type() != sol::type::table) {
        LogError("LoadScript(" + path + ")", "Script must return a table");
        return sol::nil;
    }

    sol::table classTable = obj.as<sol::table>();
    mLoadedScripts[path] = classTable;

    // Record file timestamp for hot-reload
    try {
        mFileTimestamps[path] = std::filesystem::last_write_time(path);
    } catch (...) {}

    std::cout << "[Scripting] Loaded script: " << path << std::endl;
    return classTable;
}

sol::table ScriptEngine::CreateScriptInstance(const std::string& path, ecs::Entity entity, ecs::Registry& registry)
{
    sol::table classTable = LoadScript(path);
    if (!classTable.valid()) {
        return sol::nil;
    }

    // Create instance table
    sol::table instance = mLua.create_table();

    // Set metatable with __index pointing to class table for method lookup
    sol::table meta = mLua.create_table();
    meta[sol::meta_function::index] = classTable;
    instance[sol::metatable_key] = meta;

    // Inject entity ID and world reference
    instance["entity"] = entity;

    // Apply default property values from schema
    const auto& schema = GetPropertySchema(path);
    ApplyPropertyDefaults(instance, schema);

    TrackInstance(path, instance);

    return instance;
}

void ScriptEngine::DestroyScriptInstance(sol::table& instance)
{
    if (!instance.valid()) return;

    // Find and untrack
    for (auto& [path, instances] : mInstances) {
        for (auto it = instances.begin(); it != instances.end(); ++it) {
            if (it->pointer() == instance.pointer()) {
                instances.erase(it);
                break;
            }
        }
    }

    instance = sol::nil;
}

void ScriptEngine::CheckHotReload(float dt)
{
    mHotReloadTimer += dt;
    if (mHotReloadTimer < HOT_RELOAD_INTERVAL) return;
    mHotReloadTimer = 0.0f;

    for (auto& [path, lastTime] : mFileTimestamps) {
        try {
            auto currentTime = std::filesystem::last_write_time(path);
            if (currentTime != lastTime) {
                lastTime = currentTime;
                std::cout << "[Scripting] Hot-reloading: " << path << std::endl;

                // Re-execute the script to get the new class table
                auto result = mLua.safe_script_file(path, sol::script_pass_on_error);
                if (!result.valid()) {
                    sol::error err = result;
                    LogError("HotReload(" + path + ")", err.what());
                    continue;
                }

                sol::object obj = result;
                if (obj.get_type() != sol::type::table) {
                    LogError("HotReload(" + path + ")", "Script must return a table");
                    continue;
                }

                sol::table newClassTable = obj.as<sol::table>();
                mLoadedScripts[path] = newClassTable;

                // Update __index metatable for all existing instances of this script
                auto instIt = mInstances.find(path);
                if (instIt != mInstances.end()) {
                    for (auto& inst : instIt->second) {
                        if (!inst.valid()) continue;

                        sol::table meta = inst[sol::metatable_key];
                        if (meta.valid()) {
                            meta[sol::meta_function::index] = newClassTable;
                        }

                        // Call OnHotReload if available
                        sol::protected_function onHotReload = newClassTable["OnHotReload"];
                        if (onHotReload.valid()) {
                            auto res = onHotReload(inst);
                            if (!res.valid()) {
                                sol::error e = res;
                                LogError("OnHotReload(" + path + ")", e.what());
                            }
                        }
                    }
                }

                // Invalidate property schema cache so it's re-extracted
                mPropertySchemas.erase(path);

                // Notify listeners (ScriptSystem re-caches functions, DebugUI shows toast)
                if (mHotReloadCallback) {
                    mHotReloadCallback(path);
                }

                // Log to DebugConsole
                std::string filename = std::filesystem::path(path).filename().string();
                DebugConsole::Instance().Log("[Hot-Reload] " + filename + " reloaded");
                std::cout << "[Scripting] Hot-reload complete: " << path << std::endl;
            }
        } catch (const std::exception& e) {
            LogError("HotReload", e.what());
        }
    }
}

void ScriptEngine::ReloadAllScripts()
{
    std::cout << "[Scripting] Reloading all scripts..." << std::endl;
    for (auto& [path, _] : mLoadedScripts) {
        // Force reload by resetting timestamp
        mFileTimestamps[path] = std::filesystem::file_time_type::min();
    }
    CheckHotReload(HOT_RELOAD_INTERVAL); // Force immediate check
}

void ScriptEngine::RunGlobalScript(const std::string& path)
{
    auto result = mLua.safe_script_file(path, sol::script_pass_on_error);
    if (!result.valid()) {
        sol::error err = result;
        LogError("RunGlobalScript(" + path + ")", err.what());
    } else {
        std::cout << "[Scripting] Executed global script: " << path << std::endl;
    }

    // Track timestamp for hot-reload
    try {
        mFileTimestamps[path] = std::filesystem::last_write_time(path);
    } catch (...) {}
}

sol::state& ScriptEngine::GetLuaState()
{
    return mLua;
}

void ScriptEngine::LogError(const std::string& context, const std::string& msg)
{
    std::string formatted = "[Script] " + context + ": " + msg;
    std::cerr << formatted << std::endl;
    DebugConsole::Instance().Error(formatted);
}

void ScriptEngine::SetRegistry(ecs::Registry* registry)
{
    mRegistry = registry;
    if (mInitialized) {
        SetWorldGlobal(mLua, registry);
    }
}

void ScriptEngine::SetCollisionSystem(physics::CollisionSystem* collision)
{
    mCollisionSystem = collision;
}

void ScriptEngine::TrackInstance(const std::string& scriptPath, sol::table instance)
{
    mInstances[scriptPath].push_back(instance);
}

void ScriptEngine::UntrackInstance(const std::string& scriptPath, sol::table instance)
{
    auto it = mInstances.find(scriptPath);
    if (it == mInstances.end()) return;

    auto& vec = it->second;
    for (auto vit = vec.begin(); vit != vec.end(); ++vit) {
        if (vit->pointer() == instance.pointer()) {
            vec.erase(vit);
            break;
        }
    }
}

// ─── Property System (C3) ────────────────────────────────────────────────────

const ScriptPropertySchema& ScriptEngine::GetPropertySchema(const std::string& scriptPath)
{
    auto it = mPropertySchemas.find(scriptPath);
    if (it != mPropertySchemas.end()) return it->second;

    // Extract from class table
    auto classIt = mLoadedScripts.find(scriptPath);
    if (classIt != mLoadedScripts.end() && classIt->second.valid()) {
        mPropertySchemas[scriptPath] = ExtractPropertySchema(classIt->second);
    } else {
        mPropertySchemas[scriptPath] = {}; // empty schema
    }
    return mPropertySchemas[scriptPath];
}

// Helper to avoid sol2 get_or ambiguity
namespace {
    template<typename T>
    T solGet(const sol::table& t, const char* key, T fallback) {
        sol::object obj = t[key];
        if (obj.valid() && obj.is<T>()) return obj.as<T>();
        return fallback;
    }
    template<typename T>
    T solGetIdx(const sol::table& t, int idx, T fallback) {
        sol::object obj = t[idx];
        if (obj.valid() && obj.is<T>()) return obj.as<T>();
        return fallback;
    }
}

ScriptPropertySchema ScriptEngine::ExtractPropertySchema(const sol::table& classTable)
{
    ScriptPropertySchema schema;
    sol::optional<sol::table> props = classTable["Properties"];
    if (!props) return schema;

    for (auto& [key, value] : *props) {
        if (key.get_type() != sol::type::string) continue;
        if (value.get_type() != sol::type::table) continue;

        PropertyDef def;
        def.name = key.as<std::string>();
        sol::table pt = value.as<sol::table>();

        std::string typeStr = solGet<std::string>(pt, "type", "float");

        if (typeStr == "float") {
            def.type = PropertyType::Float;
            def.defaultValue = solGet<float>(pt, "default", 0.0f);
        } else if (typeStr == "int") {
            def.type = PropertyType::Int;
            def.defaultValue = solGet<int>(pt, "default", 0);
        } else if (typeStr == "bool") {
            def.type = PropertyType::Bool;
            def.defaultValue = solGet<bool>(pt, "default", false);
        } else if (typeStr == "string") {
            def.type = PropertyType::String;
            def.defaultValue = solGet<std::string>(pt, "default", std::string(""));
        } else if (typeStr == "color") {
            def.type = PropertyType::Color;
            sol::optional<sol::table> dt = pt["default"];
            if (dt) {
                def.defaultValue = glm::vec3(
                    solGetIdx<float>(dt.value(), 1, 1.0f),
                    solGetIdx<float>(dt.value(), 2, 1.0f),
                    solGetIdx<float>(dt.value(), 3, 1.0f));
            } else {
                def.defaultValue = glm::vec3(1.0f);
            }
        } else if (typeStr == "vec3") {
            def.type = PropertyType::Vec3;
            sol::optional<sol::table> dt = pt["default"];
            if (dt) {
                def.defaultValue = glm::vec3(
                    solGetIdx<float>(dt.value(), 1, 0.0f),
                    solGetIdx<float>(dt.value(), 2, 0.0f),
                    solGetIdx<float>(dt.value(), 3, 0.0f));
            } else {
                def.defaultValue = glm::vec3(0.0f);
            }
        }

        sol::optional<float> minVal = pt["min"];
        sol::optional<float> maxVal = pt["max"];
        if (minVal && maxVal) {
            def.min = *minVal;
            def.max = *maxVal;
            def.hasRange = true;
        }

        def.tooltip = solGet<std::string>(pt, "tooltip", std::string(""));

        schema.properties.push_back(std::move(def));
    }
    return schema;
}

void ScriptEngine::ApplyPropertyDefaults(sol::table instance, const ScriptPropertySchema& schema)
{
    for (const auto& prop : schema.properties) {
        // Only set if not already present on instance
        if (instance[prop.name].valid()) continue;

        std::visit([&](const auto& val) {
            using T = std::decay_t<decltype(val)>;
            if constexpr (std::is_same_v<T, glm::vec3>) {
                sol::table t = mLua.create_table();
                t[1] = val.x; t[2] = val.y; t[3] = val.z;
                instance[prop.name] = t;
            } else {
                instance[prop.name] = val;
            }
        }, prop.defaultValue);
    }
}

void ScriptEngine::ApplyPropertyOverrides(sol::table instance, const ScriptPropertySchema& schema,
                                           const json& overrides)
{
    for (const auto& prop : schema.properties) {
        if (!overrides.contains(prop.name)) continue;
        const auto& val = overrides[prop.name];

        switch (prop.type) {
        case PropertyType::Float:
            if (val.is_number()) instance[prop.name] = val.get<float>();
            break;
        case PropertyType::Int:
            if (val.is_number()) instance[prop.name] = val.get<int>();
            break;
        case PropertyType::Bool:
            if (val.is_boolean()) instance[prop.name] = val.get<bool>();
            break;
        case PropertyType::String:
            if (val.is_string()) instance[prop.name] = val.get<std::string>();
            break;
        case PropertyType::Color:
        case PropertyType::Vec3:
            if (val.is_array() && val.size() >= 3) {
                sol::table t = mLua.create_table();
                t[1] = val[0].get<float>();
                t[2] = val[1].get<float>();
                t[3] = val[2].get<float>();
                instance[prop.name] = t;
            }
            break;
        }
    }
}

} // namespace scripting
