#pragma once
#include "Scene.h"
#include <json.hpp>
#include <string>
#include <memory>

namespace scene {

/// Serializes/deserializes scenes to/from JSON.
///
/// Supports two workflows:
/// 1. File-based (Save/Load buttons): SaveToFile / LoadFromFile
/// 2. In-memory (Play/Stop snapshots): SaveToJson / LoadFromJson
///
/// Handles 17+ component types, terrain regeneration, parent-child hierarchy,
/// and primitive recreation from descriptor strings (e.g. "sphere:0.5:16:8:0.2:0.6:1.0").
/// Terrain entities (name="Terrain") are excluded from serialization and regenerated
/// from TerrainConfig on load.
class SceneSerializer {
public:
    /// Creates a new Scene from a JSON file. Regenerates terrain + collider from config.
    /// Used by editor Load button and Play/Stop restore flow.
    static std::shared_ptr<Scene> LoadFromFile(const std::string& jsonPath);

    /// Writes scene to a JSON file. Delegates to SaveToJson internally.
    static bool SaveToFile(const Scene& scene, const std::string& jsonPath);

    /// Serializes scene metadata + all entities to a JSON object in memory.
    /// Skips terrain entities (regenerated from TerrainConfig on load).
    /// Used by EnterPlayMode() to snapshot before gameplay.
    static nlohmann::json SaveToJson(const Scene& scene);

    /// Clears an existing scene's registry and repopulates from JSON data.
    /// Preserves scene-level state (terrain, HDR, lighting). Re-attaches terrain model.
    /// Note: for Play/Stop, prefer the file-based approach (ExitPlayMode uses LoadFromFile).
    static void LoadFromJson(Scene& scene, const nlohmann::json& data);
};

} // namespace scene
