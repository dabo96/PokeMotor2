#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class Model;

/// Configuration for terrain generation. Serialized with the scene so terrain
/// can be regenerated on load (Play/Stop restore, file load).
///
/// Two modes:
/// - Heightmap: set heightmapPath to a grayscale image. Uses Generate().
/// - Flat:      set isFlat=true, leave heightmapPath empty. Uses GenerateFlat().
struct TerrainConfig {
    std::string heightmapPath;       ///< Grayscale heightmap image path (empty = flat terrain)
    std::string texturePath;         ///< Diffuse texture path (grass, dirt, etc.)
    float width       = 100.0f;     ///< Terrain size in world units (X axis)
    float depth       = 100.0f;     ///< Terrain size in world units (Z axis)
    float heightScale = 20.0f;      ///< Max Y displacement from heightmap
    float uvTiling    = 10.0f;      ///< Texture UV repeats across terrain surface
    int   resolution  = 256;        ///< Grid resolution (vertex count per axis)
    glm::vec3 color{0.35f, 0.55f, 0.3f}; ///< Vertex color for flat terrain (GenerateFlat only)
    bool isFlat       = false;      ///< If true, uses GenerateFlat() instead of heightmap-based Generate()
};

struct TerrainResult {
    std::shared_ptr<Model> model;
    std::vector<glm::vec3> positions;     // for TerrainCollider
    std::vector<unsigned int> indices;    // for TerrainCollider
};

class TerrainGenerator {
public:
    static TerrainResult Generate(const TerrainConfig& config);

    // Generate a flat terrain with gentle procedural hills (no heightmap file needed)
    static TerrainResult GenerateFlat(float width, float depth, float uvTiling = 10.0f,
                                       int resolution = 128, const glm::vec3& color = glm::vec3(0.35f, 0.55f, 0.3f));
};
