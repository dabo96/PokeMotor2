#pragma once
#include "../ECS/Registry.h"
#include "../ECS/CommonComponents.h"
#include "../Physics/CollisionSystem.h"
#include "../../Rendering/TerrainGenerator.h"
#include <json.hpp>
#include <string>
#include <memory>
#include <functional>
#include <vector>

class Model;
class LODModel;
namespace anim { class Animator; }

namespace scene {

struct PointLightDef {
    glm::vec3 position;
    glm::vec3 color;
    float intensity;
};

struct SpotLightDef {
    glm::vec3 position;
    glm::vec3 direction;
    glm::vec3 color;
    float intensity;
    float cutOff;
    float outerCutOff;
};

class Scene {
public:
    Scene(const std::string& name = "Untitled");
    virtual ~Scene() = default;

    virtual void OnEnter();
    virtual void OnExit();
    virtual void Update(float dt);

    // Entity creation helpers
    ecs::Entity CreateEntity(const std::string& name = "");
    ecs::Entity CreateStaticModel(const std::string& name, Model* model,
                                   const glm::vec3& position,
                                   const glm::vec3& scale = glm::vec3(1.0f),
                                   const glm::quat& rotation = glm::quat(1, 0, 0, 0),
                                   const std::string& modelPath = "");
    ecs::Entity CreateStaticLODModel(const std::string& name, LODModel* model,
                                      const glm::vec3& position,
                                      const glm::vec3& scale = glm::vec3(1.0f));
    ecs::Entity CreateAnimatedModel(const std::string& name, Model* model,
                                     const glm::vec3& position,
                                     const glm::vec3& scale = glm::vec3(1.0f),
                                     bool autoPlay = true);

    // Hierarchy helpers
    void SetParent(ecs::Entity child, ecs::Entity parent);
    void RemoveParent(ecs::Entity child);

    // Access
    ecs::Registry& GetRegistry() { return mRegistry; }
    const std::string& GetName() const { return mName; }

    /// Find a named spawn point's position. Returns playerSpawnPosition if not found.
    glm::vec3 FindSpawnPoint(const std::string& spawnId) const;

    // Scene data
    TerrainConfig terrainConfig;
    std::string hdrEnvironmentPath;
    glm::vec3 directionalLightDir{-0.5f, -1.0f, -0.3f};
    glm::vec3 directionalLightColor{1.0f, 1.0f, 1.0f};
    float directionalLightIntensity{2.0f};
    glm::vec3 playerSpawnPosition{0.0f, 5.0f, 0.0f};
    std::vector<PointLightDef> pointLights;
    std::vector<SpotLightDef> spotLights;
    nlohmann::json rendererSettings;  // Renderer toggle states, saved/loaded with scene

    // Scene metadata (M3.2)
    std::string backgroundMusic;
    glm::vec3 ambientColor{0.1f, 0.1f, 0.15f};
    std::string skyboxPath;
    std::string encounterTableRef;

    physics::CollisionSystem& GetCollisionSystem() { return mCollisionSystem; }

    /// Returns the raw terrain model pointer, or nullptr if no terrain is loaded.
    /// Used by SceneSerializer::LoadFromJson to re-attach terrain after registry restore.
    Model* GetTerrainModel() const { return mTerrainModel ? mTerrainModel.get() : nullptr; }

    /// Sets the terrain model (shared ownership). Called by SceneSerializer::LoadFromFile
    /// after regenerating terrain from TerrainConfig.
    void SetTerrainModel(std::shared_ptr<Model> model) { mTerrainModel = model; }

protected:
    std::string mName;
    ecs::Registry mRegistry;
    physics::CollisionSystem mCollisionSystem;
    std::shared_ptr<Model> mTerrainModel;
};

} // namespace scene
