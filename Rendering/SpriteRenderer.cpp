#include "SpriteRenderer.h"
#include "Mesh.h"
#include "../Core/ECS/CommonComponents.h"
#include <glad/glad.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <iostream>

SpriteRenderer::~SpriteRenderer() {
    Cleanup();
}

void SpriteRenderer::Init() {
    CreateQuadVAO();

    // Create instance SSBO
    glGenBuffers(1, &mInstanceSSBO);

    mGBufferShader = new Shader("Shaders/sprite_gbuffer.vert", "Shaders/sprite_gbuffer.frag");
    mShadowShader = new Shader("Shaders/sprite_shadow.vert", "Shaders/sprite_shadow.frag");

    if (mGBufferShader->IsValid()) {
        mGBufferShader->Use();
        mGBufferShader->SetInt("texture_diffuse1", 0);
    }
    if (mShadowShader->IsValid()) {
        mShadowShader->Use();
        mShadowShader->SetInt("texture_diffuse1", 0);
    }

    std::cout << "SpriteRenderer initialized (instanced batching)." << std::endl;
}

void SpriteRenderer::Cleanup() {
    if (mQuadVAO) { glDeleteVertexArrays(1, &mQuadVAO); mQuadVAO = 0; }
    if (mQuadVBO) { glDeleteBuffers(1, &mQuadVBO); mQuadVBO = 0; }
    if (mQuadEBO) { glDeleteBuffers(1, &mQuadEBO); mQuadEBO = 0; }
    if (mInstanceSSBO) { glDeleteBuffers(1, &mInstanceSSBO); mInstanceSSBO = 0; }
    delete mGBufferShader; mGBufferShader = nullptr;
    delete mShadowShader; mShadowShader = nullptr;
}

void SpriteRenderer::CreateQuadVAO() {
    Vertex vertices[4];

    vertices[0].Position = glm::vec3(-0.5f, -0.5f, 0.0f);
    vertices[0].Normal   = glm::vec3(0.0f, 0.0f, 1.0f);
    vertices[0].TexCoords = glm::vec2(0.0f, 0.0f);
    vertices[0].Tangent  = glm::vec3(1.0f, 0.0f, 0.0f);
    vertices[0].Bitangent = glm::vec3(0.0f, 1.0f, 0.0f);

    vertices[1].Position = glm::vec3(0.5f, -0.5f, 0.0f);
    vertices[1].Normal   = glm::vec3(0.0f, 0.0f, 1.0f);
    vertices[1].TexCoords = glm::vec2(1.0f, 0.0f);
    vertices[1].Tangent  = glm::vec3(1.0f, 0.0f, 0.0f);
    vertices[1].Bitangent = glm::vec3(0.0f, 1.0f, 0.0f);

    vertices[2].Position = glm::vec3(0.5f, 0.5f, 0.0f);
    vertices[2].Normal   = glm::vec3(0.0f, 0.0f, 1.0f);
    vertices[2].TexCoords = glm::vec2(1.0f, 1.0f);
    vertices[2].Tangent  = glm::vec3(1.0f, 0.0f, 0.0f);
    vertices[2].Bitangent = glm::vec3(0.0f, 1.0f, 0.0f);

    vertices[3].Position = glm::vec3(-0.5f, 0.5f, 0.0f);
    vertices[3].Normal   = glm::vec3(0.0f, 0.0f, 1.0f);
    vertices[3].TexCoords = glm::vec2(0.0f, 1.0f);
    vertices[3].Tangent  = glm::vec3(1.0f, 0.0f, 0.0f);
    vertices[3].Bitangent = glm::vec3(0.0f, 1.0f, 0.0f);

    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < MAX_BONE_INFLUENCE; j++) {
            vertices[i].BoneIDs[j] = -1;
            vertices[i].Weights[j] = 0.0f;
        }
    }

    unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };

    glGenVertexArrays(1, &mQuadVAO);
    glGenBuffers(1, &mQuadVBO);
    glGenBuffers(1, &mQuadEBO);

    glBindVertexArray(mQuadVAO);

    glBindBuffer(GL_ARRAY_BUFFER, mQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, mQuadEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, TexCoords));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Tangent));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Bitangent));
    glEnableVertexAttribArray(5);
    glVertexAttribIPointer(5, 4, GL_INT, sizeof(Vertex), (void*)offsetof(Vertex, BoneIDs));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, Weights));

    glBindVertexArray(0);
}

// ─── Billboard Matrix ────────────────────────────────────────────────────────

glm::mat4 SpriteRenderer::ComputeBillboardMatrix(
    const glm::vec3& position, const glm::vec3& scale,
    const glm::mat4& transform, uint8_t billboardMode,
    const Camera& camera) const
{
    using BM = ecs::SpriteComponent::BillboardMode;

    if (static_cast<BM>(billboardMode) == BM::None) {
        glm::mat4 m = transform;
        m = glm::scale(m, glm::vec3(scale.x, scale.y, 1.0f));
        return m;
    }

    glm::mat4 model(1.0f);
    model = glm::translate(model, position);

    if (static_cast<BM>(billboardMode) == BM::Full) {
        glm::vec3 look = glm::normalize(camera.Position - position);
        glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), look));
        glm::vec3 up = glm::cross(look, right);

        glm::mat4 rot(1.0f);
        rot[0] = glm::vec4(right, 0.0f);
        rot[1] = glm::vec4(up, 0.0f);
        rot[2] = glm::vec4(look, 0.0f);
        model = model * rot;
    } else {
        glm::vec3 toCamera = camera.Position - position;
        toCamera.y = 0.0f;
        if (glm::length(toCamera) > 0.001f) {
            toCamera = glm::normalize(toCamera);
            float angle = atan2(toCamera.x, toCamera.z);
            model = glm::rotate(model, angle, glm::vec3(0.0f, 1.0f, 0.0f));
        }
    }

    model = glm::scale(model, glm::vec3(scale.x, scale.y, 1.0f));
    return model;
}

// ─── Atlas UV ────────────────────────────────────────────────────────────────

void SpriteRenderer::ComputeAtlasUV(const glm::ivec2& gridSize, int frame,
                                     glm::vec2& outOffset, glm::vec2& outScale) const
{
    int cols = glm::max(gridSize.x, 1);
    int rows = glm::max(gridSize.y, 1);
    float frameW = 1.0f / static_cast<float>(cols);
    float frameH = 1.0f / static_cast<float>(rows);

    int totalFrames = cols * rows;
    int safeFrame = (totalFrames > 0) ? (frame % totalFrames) : 0;

    int col = safeFrame % cols;
    int row = safeFrame / cols;

    outOffset = glm::vec2(col * frameW, row * frameH);
    outScale = glm::vec2(frameW, frameH);
}

// ─── Animation Update ────────────────────────────────────────────────────────

void SpriteRenderer::UpdateAnimations(ecs::Registry& registry, float deltaTime) {
    for (auto [entity, sprite] : registry.GetView<ecs::SpriteComponent>()) {
        if (!sprite.animated || !sprite.visible) continue;
        if (sprite.frameRate <= 0.0f) continue;

        sprite.frameAccumulator += deltaTime;
        float frameDuration = 1.0f / sprite.frameRate;

        while (sprite.frameAccumulator >= frameDuration) {
            sprite.frameAccumulator -= frameDuration;
            sprite.currentFrame++;
            if (sprite.currentFrame > sprite.frameEnd) {
                sprite.currentFrame = sprite.looping ? sprite.frameStart : sprite.frameEnd;
                if (!sprite.looping) {
                    sprite.animated = false;
                    break;
                }
            }
        }
    }
}

// ─── Batch Flush (sort by texture, upload SSBO, draw instanced) ─────────────

void SpriteRenderer::FlushBatches() {
    if (mBatchBuffer.empty()) return;

    // Sort by texture for minimal texture binds
    std::sort(mBatchBuffer.begin(), mBatchBuffer.end(),
        [](const BatchEntry& a, const BatchEntry& b) {
            return a.textureID < b.textureID;
        });

    // Build contiguous upload buffer and draw per texture group
    unsigned int currentTex = mBatchBuffer[0].textureID;
    mUploadBuffer.clear();

    auto drawGroup = [&]() {
        if (mUploadBuffer.empty()) return;

        // Upload instance data to SSBO
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, mInstanceSSBO);
        glBufferData(GL_SHADER_STORAGE_BUFFER,
            mUploadBuffer.size() * sizeof(SpriteInstanceData),
            mUploadBuffer.data(), GL_DYNAMIC_DRAW);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SSBO_BINDING, mInstanceSSBO);

        // Bind texture with sprite-appropriate filtering
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, currentTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        // Draw all instances in this group
        glDrawElementsInstanced(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr,
            static_cast<GLsizei>(mUploadBuffer.size()));

        // Restore default filtering for other systems that may share this texture
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        mUploadBuffer.clear();
    };

    for (auto& entry : mBatchBuffer) {
        if (entry.textureID != currentTex) {
            drawGroup();
            currentTex = entry.textureID;
        }
        mUploadBuffer.push_back(entry.data);
    }
    drawGroup();

    mBatchBuffer.clear();
}

// ─── G-Buffer Pass ───────────────────────────────────────────────────────────

void SpriteRenderer::RenderGBufferPass(ecs::Registry& registry, Camera& camera,
                                        const glm::mat4& projection, const glm::mat4& view,
                                        const glm::mat4& prevViewProjection,
                                        const std::unordered_map<ecs::Entity, glm::mat4>& prevTransforms) {
    if (!mGBufferShader || !mGBufferShader->IsValid()) return;

    mBatchBuffer.clear();

    for (auto [entity, transform, sprite] : registry.GetView<ecs::TransformComponent, ecs::SpriteComponent>()) {
        if (!sprite.visible || !sprite.textureID) continue;

        glm::vec3 position = transform.GetWorldPosition();
        glm::vec3 scale(sprite.size.x, sprite.size.y, 1.0f);

        glm::mat4 model = ComputeBillboardMatrix(
            position, scale, transform.worldMatrix,
            static_cast<uint8_t>(sprite.billboardMode), camera);

        glm::mat4 prevModel = model;
        auto prevIt = prevTransforms.find(entity);
        if (prevIt != prevTransforms.end()) {
            prevModel = ComputeBillboardMatrix(
                glm::vec3(prevIt->second[3]), scale, prevIt->second,
                static_cast<uint8_t>(sprite.billboardMode), camera);
        }

        glm::vec2 uvOffset, uvScale;
        ComputeAtlasUV(sprite.sheetGridSize, sprite.currentFrame, uvOffset, uvScale);

        // Pack flags into material.w: bit0=flipX, bit1=flipY, bit2=unlit
        float flags = static_cast<float>(
            (sprite.flipX ? 1 : 0) |
            (sprite.flipY ? 2 : 0) |
            (sprite.unlit ? 4 : 0));

        SpriteInstanceData inst;
        inst.model = model;
        inst.prevModel = prevModel;
        inst.color = sprite.color;
        inst.uvOffsetScale = glm::vec4(uvOffset, uvScale);
        inst.material = glm::vec4(sprite.alphaClip, sprite.metallic, sprite.roughness, flags);

        mBatchBuffer.push_back({sprite.textureID, inst});
    }

    if (mBatchBuffer.empty()) return;

    mGBufferShader->Use();
    mGBufferShader->SetMat4("projection", projection);
    mGBufferShader->SetMat4("view", view);
    mGBufferShader->SetMat4("prevViewProjection", prevViewProjection);

    glDisable(GL_CULL_FACE);
    glBindVertexArray(mQuadVAO);

    FlushBatches();

    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

// ─── Shadow Pass ─────────────────────────────────────────────────────────────

void SpriteRenderer::RenderShadowPass(ecs::Registry& registry, Camera& camera,
                                       ShadowMap& shadowMap, int cascade) {
    if (!mShadowShader || !mShadowShader->IsValid()) return;

    mBatchBuffer.clear();

    for (auto [entity, transform, sprite] : registry.GetView<ecs::TransformComponent, ecs::SpriteComponent>()) {
        if (!sprite.visible || !sprite.textureID || !sprite.castShadow || sprite.unlit) continue;

        glm::vec3 position = transform.GetWorldPosition();
        glm::vec3 scale(sprite.size.x, sprite.size.y, 1.0f);

        glm::mat4 model = ComputeBillboardMatrix(
            position, scale, transform.worldMatrix,
            static_cast<uint8_t>(sprite.billboardMode), camera);

        glm::vec2 uvOffset, uvScale;
        ComputeAtlasUV(sprite.sheetGridSize, sprite.currentFrame, uvOffset, uvScale);

        SpriteInstanceData inst;
        inst.model = model;
        inst.prevModel = model; // unused in shadow
        inst.color = glm::vec4(1.0f); // unused in shadow
        inst.uvOffsetScale = glm::vec4(uvOffset, uvScale);
        inst.material = glm::vec4(sprite.alphaClip, 0.0f, 0.0f, 0.0f);

        mBatchBuffer.push_back({sprite.textureID, inst});
    }

    if (mBatchBuffer.empty()) return;

    mShadowShader->Use();
    mShadowShader->SetMat4("lightSpaceMatrix", shadowMap.GetLightSpaceMatrix(cascade));

    glDisable(GL_CULL_FACE);
    glBindVertexArray(mQuadVAO);

    FlushBatches();

    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

// ─── Depth Prepass ───────────────────────────────────────────────────────────

void SpriteRenderer::RenderDepthPrepass(ecs::Registry& registry, Camera& camera,
                                         const glm::mat4& projection, const glm::mat4& view) {
    if (!mShadowShader || !mShadowShader->IsValid()) return;

    mBatchBuffer.clear();

    for (auto [entity, transform, sprite] : registry.GetView<ecs::TransformComponent, ecs::SpriteComponent>()) {
        if (!sprite.visible || !sprite.textureID) continue;

        glm::vec3 position = transform.GetWorldPosition();
        glm::vec3 scale(sprite.size.x, sprite.size.y, 1.0f);

        glm::mat4 model = ComputeBillboardMatrix(
            position, scale, transform.worldMatrix,
            static_cast<uint8_t>(sprite.billboardMode), camera);

        glm::vec2 uvOffset, uvScale;
        ComputeAtlasUV(sprite.sheetGridSize, sprite.currentFrame, uvOffset, uvScale);

        SpriteInstanceData inst;
        inst.model = model;
        inst.prevModel = model;
        inst.color = glm::vec4(1.0f);
        inst.uvOffsetScale = glm::vec4(uvOffset, uvScale);
        inst.material = glm::vec4(sprite.alphaClip, 0.0f, 0.0f, 0.0f);

        mBatchBuffer.push_back({sprite.textureID, inst});
    }

    if (mBatchBuffer.empty()) return;

    mShadowShader->Use();
    mShadowShader->SetMat4("lightSpaceMatrix", projection * view);

    glDisable(GL_CULL_FACE);
    glBindVertexArray(mQuadVAO);

    FlushBatches();

    glBindVertexArray(0);
    glEnable(GL_CULL_FACE);
}

// ─── Voxelize Pass (non-batched — uses external shader) ─────────────────────

void SpriteRenderer::RenderVoxelizePass(ecs::Registry& registry, Camera& camera,
                                         Shader* voxelizeShader) {
    if (!voxelizeShader) return;

    glBindVertexArray(mQuadVAO);

    for (auto [entity, transform, sprite] : registry.GetView<ecs::TransformComponent, ecs::SpriteComponent>()) {
        if (!sprite.visible || !sprite.textureID) continue;

        glm::vec3 position = transform.GetWorldPosition();
        glm::vec3 scale(sprite.size.x, sprite.size.y, 1.0f);

        glm::mat4 model = ComputeBillboardMatrix(
            position, scale, transform.worldMatrix,
            static_cast<uint8_t>(sprite.billboardMode), camera);

        voxelizeShader->SetMat4("model", model);
        glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
        voxelizeShader->SetMat3("normalMatrix", normalMatrix);
        voxelizeShader->SetVec3("uEmissiveColor", glm::vec3(0.0f));
        voxelizeShader->SetFloat("uAlphaClip", sprite.alphaClip);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, sprite.textureID);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    }

    glBindVertexArray(0);
}
