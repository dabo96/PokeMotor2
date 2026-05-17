#pragma once
#include "Scene.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <functional>

namespace scene {

class SceneManager {
public:
    static SceneManager& Instance();

    // Register a scene factory
    void RegisterScene(const std::string& name, std::function<std::shared_ptr<Scene>()> factory);

    // Register a JSON-based scene (lazy-loaded from file on first use)
    void RegisterJsonScene(const std::string& name, const std::string& jsonPath);

    // Scan a directory for .json scene files and register them all
    void ScanSceneDirectory(const std::string& directory);

    // Scene transitions
    void ChangeScene(const std::string& name, const std::string& spawnId = "");
    void PushScene(const std::string& name);   // Overlay (pause menu, etc.)
    void PopScene();

    // Update active scene(s)
    void Update(float dt);

    // Access
    Scene* GetActiveScene();
    const std::string& GetActiveSceneName() const;
    bool HasScene() const { return !mSceneStack.empty(); }

    // Pending spawn point (consumed after scene enters)
    const std::string& GetPendingSpawnId() const { return mPendingSpawnId; }
    void ClearPendingSpawnId() { mPendingSpawnId.clear(); }

private:
    SceneManager() = default;

    std::unordered_map<std::string, std::function<std::shared_ptr<Scene>()>> mFactories;
    std::vector<std::shared_ptr<Scene>> mSceneStack;

    // Pending transitions (applied at start of Update)
    enum class TransitionType { None, Change, Push, Pop };
    TransitionType mPendingTransition = TransitionType::None;
    std::string mPendingSceneName;
    std::string mPendingSpawnId;

    void ApplyTransition();
};

} // namespace scene
