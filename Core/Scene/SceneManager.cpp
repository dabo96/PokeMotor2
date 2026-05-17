#include "SceneManager.h"
#include "SceneSerializer.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <json.hpp>

namespace scene {

SceneManager& SceneManager::Instance() {
    static SceneManager instance;
    return instance;
}

void SceneManager::RegisterScene(const std::string& name,
                                  std::function<std::shared_ptr<Scene>()> factory) {
    mFactories[name] = std::move(factory);
}

void SceneManager::RegisterJsonScene(const std::string& name, const std::string& jsonPath) {
    mFactories[name] = [jsonPath]() {
        return SceneSerializer::LoadFromFile(jsonPath);
    };
}

void SceneManager::ScanSceneDirectory(const std::string& directory) {
    namespace fs = std::filesystem;
    if (!fs::exists(directory) || !fs::is_directory(directory)) {
        std::cerr << "SceneManager: Scene directory not found: " << directory << std::endl;
        return;
    }

    for (const auto& entry : fs::directory_iterator(directory)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() != ".json") continue;
        // Skip internal files (e.g. _playmode_snapshot.json)
        if (entry.path().stem().string().starts_with("_")) continue;

        // Read only the "name" field to avoid loading the full scene
        std::ifstream file(entry.path());
        if (!file.is_open()) continue;

        try {
            auto data = nlohmann::json::parse(file);
            std::string sceneName = data.value("name", "");
            if (sceneName.empty()) {
                sceneName = entry.path().stem().string();
            }
            RegisterJsonScene(sceneName, entry.path().string());
            std::cout << "SceneManager: Registered scene '" << sceneName
                      << "' from " << entry.path().filename().string() << std::endl;
        } catch (const nlohmann::json::parse_error& e) {
            std::cerr << "SceneManager: Failed to parse " << entry.path().string()
                      << ": " << e.what() << std::endl;
        }
    }
}

void SceneManager::ChangeScene(const std::string& name, const std::string& spawnId) {
    mPendingTransition = TransitionType::Change;
    mPendingSceneName = name;
    mPendingSpawnId = spawnId;
}

void SceneManager::PushScene(const std::string& name) {
    mPendingTransition = TransitionType::Push;
    mPendingSceneName = name;
}

void SceneManager::PopScene() {
    mPendingTransition = TransitionType::Pop;
}

void SceneManager::Update(float dt) {
    ApplyTransition();

    if (!mSceneStack.empty()) {
        mSceneStack.back()->Update(dt);
    }
}

Scene* SceneManager::GetActiveScene() {
    if (mSceneStack.empty()) return nullptr;
    return mSceneStack.back().get();
}

const std::string& SceneManager::GetActiveSceneName() const {
    static std::string empty;
    if (mSceneStack.empty()) return empty;
    return mSceneStack.back()->GetName();
}

void SceneManager::ApplyTransition() {
    if (mPendingTransition == TransitionType::None) return;

    switch (mPendingTransition) {
        case TransitionType::Change: {
            // Exit all current scenes
            for (auto it = mSceneStack.rbegin(); it != mSceneStack.rend(); ++it) {
                (*it)->OnExit();
            }
            mSceneStack.clear();

            // Create and enter new scene
            auto it = mFactories.find(mPendingSceneName);
            if (it != mFactories.end()) {
                auto scene = it->second();
                scene->OnEnter();
                mSceneStack.push_back(std::move(scene));
            } else {
                std::cerr << "SceneManager: Unknown scene '" << mPendingSceneName << "'" << std::endl;
            }
            break;
        }

        case TransitionType::Push: {
            auto it = mFactories.find(mPendingSceneName);
            if (it != mFactories.end()) {
                auto scene = it->second();
                scene->OnEnter();
                mSceneStack.push_back(std::move(scene));
            }
            break;
        }

        case TransitionType::Pop: {
            if (!mSceneStack.empty()) {
                mSceneStack.back()->OnExit();
                mSceneStack.pop_back();
            }
            break;
        }

        default: break;
    }

    mPendingTransition = TransitionType::None;
    mPendingSceneName.clear();
}

} // namespace scene
