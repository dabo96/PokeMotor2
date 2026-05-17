#include "LuaBindings_Scene.h"
#include "SceneManager.h"
#include "SceneSerializer.h"
#include <iostream>

namespace scripting {

void RegisterSceneBindings(sol::state& lua)
{
    auto sceneNs = lua.create_named_table("Scene");

    // Scene.change(name) or Scene.change(name, spawnId) or Scene.change(name, opts)
    // opts = { spawnId = "entrance", transition = "fade"|"wipe"|"slide", duration = 0.8 }
    sceneNs["change"] = [](const std::string& sceneName, sol::optional<sol::object> arg2) {
        std::string spawnId;

        if (arg2.has_value()) {
            auto& val = arg2.value();
            if (val.is<std::string>()) {
                spawnId = val.as<std::string>();
            } else if (val.is<sol::table>()) {
                sol::table opts = val.as<sol::table>();
                spawnId = opts.get_or<std::string>("spawnId", "");
            }
        }

        scene::SceneManager::Instance().ChangeScene(sceneName, spawnId);
    };

    sceneNs["push"] = [](const std::string& sceneName) {
        scene::SceneManager::Instance().PushScene(sceneName);
    };

    sceneNs["pop"] = []() {
        scene::SceneManager::Instance().PopScene();
    };

    sceneNs["getActiveName"] = []() -> std::string {
        return scene::SceneManager::Instance().GetActiveSceneName();
    };

    sceneNs["hasScene"] = []() -> bool {
        return scene::SceneManager::Instance().HasScene();
    };

    // Scene.load(jsonPath) — load a scene from a JSON file and switch to it
    sceneNs["load"] = [](const std::string& jsonPath) -> bool {
        auto loaded = scene::SceneSerializer::LoadFromFile(jsonPath);
        if (!loaded) {
            std::cerr << "Scene.load: Failed to load " << jsonPath << std::endl;
            return false;
        }
        auto& sm = scene::SceneManager::Instance();
        sm.RegisterScene(loaded->GetName(), [loaded]() { return loaded; });
        sm.ChangeScene(loaded->GetName());
        return true;
    };

    // Scene.getMetadata() — returns metadata table of the active scene
    sceneNs["getMetadata"] = [](sol::this_state ts) -> sol::table {
        sol::state_view lua(ts);
        sol::table meta = lua.create_table();
        auto* scene = scene::SceneManager::Instance().GetActiveScene();
        if (scene) {
            meta["name"] = scene->GetName();
            meta["backgroundMusic"] = scene->backgroundMusic;
            meta["skybox"] = scene->skyboxPath;
            meta["encounterTable"] = scene->encounterTableRef;
            sol::table ambient = lua.create_table();
            ambient[1] = scene->ambientColor.x;
            ambient[2] = scene->ambientColor.y;
            ambient[3] = scene->ambientColor.z;
            meta["ambientColor"] = ambient;
        }
        return meta;
    };
}

} // namespace scripting
