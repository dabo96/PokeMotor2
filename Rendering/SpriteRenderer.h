#pragma once
#include "Shader.h"
#include "../Core/ECS/Registry.h"
#include "../Core/Camera.h"
#include "ShadowMap.h"
#include <glm/glm.hpp>
#include <vector>

// Per-instance data uploaded to SSBO (std430 layout)
struct SpriteInstanceData {
    glm::mat4 model;         // 64 bytes
    glm::mat4 prevModel;     // 64 bytes
    glm::vec4 color;         // 16 bytes
    glm::vec4 uvOffsetScale; // 16 bytes (offset.xy, scale.xy)
    glm::vec4 material;      // 16 bytes (alphaClip, metallic, roughness, 0)
};

class SpriteRenderer {
public:
    SpriteRenderer() = default;
    ~SpriteRenderer();

    void Init();
    void Cleanup();

    // Per-pass rendering (called by Renderer in the appropriate pipeline stage)
    void RenderGBufferPass(ecs::Registry& registry, Camera& camera,
                           const glm::mat4& projection, const glm::mat4& view,
                           const glm::mat4& prevViewProjection,
                           const std::unordered_map<ecs::Entity, glm::mat4>& prevTransforms);

    void RenderShadowPass(ecs::Registry& registry, Camera& camera,
                          ShadowMap& shadowMap, int cascade);

    void RenderDepthPrepass(ecs::Registry& registry, Camera& camera,
                            const glm::mat4& projection, const glm::mat4& view);

    void RenderVoxelizePass(ecs::Registry& registry, Camera& camera, Shader* voxelizeShader);

    // Update sprite animations (call once per frame before rendering)
    void UpdateAnimations(ecs::Registry& registry, float deltaTime);

    // Shader access
    Shader* GetGBufferShader() { return mGBufferShader; }
    Shader* GetShadowShader() { return mShadowShader; }

private:
    // Compute billboard model matrix for a sprite entity
    glm::mat4 ComputeBillboardMatrix(const glm::vec3& position, const glm::vec3& scale,
                                     const glm::mat4& transform,
                                     uint8_t billboardMode, const Camera& camera) const;

    // Compute atlas UV offset and scale from sprite sheet grid + current frame
    void ComputeAtlasUV(const glm::ivec2& gridSize, int frame,
                        glm::vec2& outOffset, glm::vec2& outScale) const;

    // Shared quad geometry (unit quad in XY plane, centered at origin)
    unsigned int mQuadVAO = 0;
    unsigned int mQuadVBO = 0;
    unsigned int mQuadEBO = 0;

    // SSBO for instanced sprite data
    unsigned int mInstanceSSBO = 0;
    static constexpr int SSBO_BINDING = 3;

    // CPU-side batch buffer
    struct BatchEntry {
        unsigned int textureID;
        SpriteInstanceData data;
    };
    std::vector<BatchEntry> mBatchBuffer;
    std::vector<SpriteInstanceData> mUploadBuffer;

    // Shaders
    Shader* mGBufferShader = nullptr;
    Shader* mShadowShader = nullptr;

    void CreateQuadVAO();

    // Draw all batches (sorts by texture, uploads SSBO, draws instanced)
    void FlushBatches();
};
