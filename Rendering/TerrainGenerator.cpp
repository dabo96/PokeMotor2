#include "TerrainGenerator.h"
#include "Mesh.h"
#include "Model.h"
#include "../Core/ResourceManager.h"
#include <stb_image.h>
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <iostream>
#include <cmath>

static unsigned int CreateColorTexture(const glm::vec3& color) {
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char data[] = {
        (unsigned char)(color.r * 255),
        (unsigned char)(color.g * 255),
        (unsigned char)(color.b * 255),
        255
    };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

// Sample heightmap with clamped coordinates
static float SampleHeight(const unsigned char* data, int imgW, int imgH, int channels, int ix, int iz) {
    ix = std::clamp(ix, 0, imgW - 1);
    iz = std::clamp(iz, 0, imgH - 1);
    return static_cast<float>(data[(iz * imgW + ix) * channels]) / 255.0f;
}

TerrainResult TerrainGenerator::Generate(const TerrainConfig& config) {
    TerrainResult result;

    // Load heightmap
    int imgW, imgH, channels;
    unsigned char* data = stbi_load(config.heightmapPath.c_str(), &imgW, &imgH, &channels, 0);
    if (!data) {
        std::cerr << "TerrainGenerator: Failed to load heightmap: " << config.heightmapPath << std::endl;
        return result;
    }

    // Determine grid resolution (downsample if image is larger than requested)
    int gridW = std::min(imgW, config.resolution);
    int gridH = std::min(imgH, config.resolution);

    float halfW = config.width * 0.5f;
    float halfD = config.depth * 0.5f;
    float stepX = config.width / static_cast<float>(gridW - 1);
    float stepZ = config.depth / static_cast<float>(gridH - 1);

    // Build height field (sampled from image)
    std::vector<float> heights(gridW * gridH);
    for (int iz = 0; iz < gridH; iz++) {
        for (int ix = 0; ix < gridW; ix++) {
            // Map grid coords to image coords
            int srcX = static_cast<int>(static_cast<float>(ix) / (gridW - 1) * (imgW - 1));
            int srcZ = static_cast<int>(static_cast<float>(iz) / (gridH - 1) * (imgH - 1));
            heights[iz * gridW + ix] = SampleHeight(data, imgW, imgH, channels, srcX, srcZ) * config.heightScale;
        }
    }

    // Helper to get height from grid
    auto getH = [&](int ix, int iz) -> float {
        ix = std::clamp(ix, 0, gridW - 1);
        iz = std::clamp(iz, 0, gridH - 1);
        return heights[iz * gridW + ix];
    };

    // Generate vertices
    std::vector<Vertex> vertices(gridW * gridH);
    result.positions.resize(gridW * gridH);

    for (int iz = 0; iz < gridH; iz++) {
        for (int ix = 0; ix < gridW; ix++) {
            int idx = iz * gridW + ix;
            float x = -halfW + ix * stepX;
            float z = -halfD + iz * stepZ;
            float y = heights[idx];

            // Normal from finite differences
            float hL = getH(ix - 1, iz);
            float hR = getH(ix + 1, iz);
            float hD = getH(ix, iz - 1);
            float hU = getH(ix, iz + 1);
            glm::vec3 normal = glm::normalize(glm::vec3(hL - hR, 2.0f * stepX, hD - hU));

            // Tangent along X
            glm::vec3 tangent = glm::normalize(glm::vec3(1.0f, (hR - hL) / (2.0f * stepX), 0.0f));
            glm::vec3 bitangent = glm::cross(normal, tangent);

            // UV with tiling
            float u = static_cast<float>(ix) / (gridW - 1) * config.uvTiling;
            float v = static_cast<float>(iz) / (gridH - 1) * config.uvTiling;

            Vertex& vert = vertices[idx];
            vert.Position = glm::vec3(x, y, z);
            vert.Normal = normal;
            vert.TexCoords = glm::vec2(u, v);
            vert.Tangent = tangent;
            vert.Bitangent = bitangent;
            for (int b = 0; b < MAX_BONE_INFLUENCE; b++) {
                vert.BoneIDs[b] = -1;
                vert.Weights[b] = 0.0f;
            }

            result.positions[idx] = glm::vec3(x, y, z);
        }
    }

    // Generate indices (two triangles per quad)
    int numQuads = (gridW - 1) * (gridH - 1);
    result.indices.reserve(numQuads * 6);

    for (int iz = 0; iz < gridH - 1; iz++) {
        for (int ix = 0; ix < gridW - 1; ix++) {
            unsigned int topLeft     = iz * gridW + ix;
            unsigned int topRight    = topLeft + 1;
            unsigned int bottomLeft  = (iz + 1) * gridW + ix;
            unsigned int bottomRight = bottomLeft + 1;

            // Triangle 1
            result.indices.push_back(topLeft);
            result.indices.push_back(bottomLeft);
            result.indices.push_back(topRight);

            // Triangle 2
            result.indices.push_back(topRight);
            result.indices.push_back(bottomLeft);
            result.indices.push_back(bottomRight);
        }
    }

    // Build texture list
    std::vector<TextureInfo> textures;
    if (!config.texturePath.empty()) {
        unsigned int texID = ResourceManager::Instance().LoadTexture(config.texturePath, false);
        if (texID) {
            textures.push_back({ texID, "texture_diffuse", config.texturePath });
        } else {
            textures.push_back({ CreateColorTexture(glm::vec3(0.35f, 0.55f, 0.3f)), "texture_diffuse", "_generated_" });
        }
    } else {
        textures.push_back({ CreateColorTexture(glm::vec3(0.35f, 0.55f, 0.3f)), "texture_diffuse", "_generated_" });
    }

    // Build mesh and model
    Mesh mesh(std::vector<Vertex>(vertices), std::vector<unsigned int>(result.indices), std::move(textures));
    std::vector<Mesh> meshes;
    meshes.push_back(std::move(mesh));
    result.model = std::make_shared<Model>(std::move(meshes));

    stbi_image_free(data);
    std::cout << "TerrainGenerator: Created " << gridW << "x" << gridH
              << " terrain (" << result.positions.size() << " verts, "
              << result.indices.size() / 3 << " tris)" << std::endl;

    return result;
}

TerrainResult TerrainGenerator::GenerateFlat(float width, float depth, float uvTiling,
                                              int resolution, const glm::vec3& color) {
    TerrainResult result;
    int gridW = resolution;
    int gridH = resolution;
    float halfW = width * 0.5f;
    float halfD = depth * 0.5f;
    float stepX = width / static_cast<float>(gridW - 1);
    float stepZ = depth / static_cast<float>(gridH - 1);

    // Procedural height: gentle rolling hills using sin waves
    auto getHeight = [&](float x, float z) -> float {
        return std::sin(x * 0.05f) * std::cos(z * 0.07f) * 1.5f
             + std::sin(x * 0.02f + z * 0.03f) * 2.0f;
    };

    std::vector<Vertex> vertices(gridW * gridH);
    result.positions.resize(gridW * gridH);

    for (int iz = 0; iz < gridH; iz++) {
        for (int ix = 0; ix < gridW; ix++) {
            int idx = iz * gridW + ix;
            float x = -halfW + ix * stepX;
            float z = -halfD + iz * stepZ;
            float y = getHeight(x, z);

            // Normal from finite differences
            float hL = getHeight(x - stepX, z);
            float hR = getHeight(x + stepX, z);
            float hD = getHeight(x, z - stepZ);
            float hU = getHeight(x, z + stepZ);
            glm::vec3 normal = glm::normalize(glm::vec3(hL - hR, 2.0f * stepX, hD - hU));

            glm::vec3 tangent = glm::normalize(glm::vec3(1.0f, (hR - hL) / (2.0f * stepX), 0.0f));
            glm::vec3 bitangent = glm::cross(normal, tangent);

            float u = static_cast<float>(ix) / (gridW - 1) * uvTiling;
            float v = static_cast<float>(iz) / (gridH - 1) * uvTiling;

            Vertex& vert = vertices[idx];
            vert.Position = glm::vec3(x, y, z);
            vert.Normal = normal;
            vert.TexCoords = glm::vec2(u, v);
            vert.Tangent = tangent;
            vert.Bitangent = bitangent;
            for (int b = 0; b < MAX_BONE_INFLUENCE; b++) {
                vert.BoneIDs[b] = -1;
                vert.Weights[b] = 0.0f;
            }

            result.positions[idx] = glm::vec3(x, y, z);
        }
    }

    result.indices.reserve((gridW - 1) * (gridH - 1) * 6);
    for (int iz = 0; iz < gridH - 1; iz++) {
        for (int ix = 0; ix < gridW - 1; ix++) {
            unsigned int tl = iz * gridW + ix;
            unsigned int tr = tl + 1;
            unsigned int bl = (iz + 1) * gridW + ix;
            unsigned int br = bl + 1;
            result.indices.push_back(tl);
            result.indices.push_back(bl);
            result.indices.push_back(tr);
            result.indices.push_back(tr);
            result.indices.push_back(bl);
            result.indices.push_back(br);
        }
    }

    std::vector<TextureInfo> textures;
    textures.push_back({ CreateColorTexture(color), "texture_diffuse", "_generated_" });

    Mesh mesh(std::move(vertices), std::vector<unsigned int>(result.indices), std::move(textures));
    std::vector<Mesh> meshes;
    meshes.push_back(std::move(mesh));
    result.model = std::make_shared<Model>(std::move(meshes));

    std::cout << "TerrainGenerator: Created flat terrain " << gridW << "x" << gridH
              << " (" << result.positions.size() << " verts)" << std::endl;

    return result;
}
