#include "Renderer.h"
#include "Model.h"
#include "LODModel.h"
#include "Animator.h"
#include "../Core/ECS/CommonComponents.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <SDL3/SDL_timer.h>
#include <iostream>
#include <cstdlib>
#include <cstring>
#include <cmath>

// glad.h on this project doesn't expose GL_NV_conservative_raster constants.
// Define manually; glEnable/glDisable are core entry points and don't need loading.
#ifndef GL_CONSERVATIVE_RASTERIZATION_NV
#define GL_CONSERVATIVE_RASTERIZATION_NV 0x9346
#endif

// Halton sequence for TAA sub-pixel jitter (base 2 and 3)
static float Halton(int index, int base) {
    float result = 0.0f;
    float f = 1.0f;
    int i = index;
    while (i > 0) {
        f /= static_cast<float>(base);
        result += f * (i % base);
        i /= base;
    }
    return result;
}

Renderer::~Renderer() {
    Cleanup();
}

static unsigned int CreateSinglePixelTexture(unsigned char r, unsigned char g, unsigned char b, unsigned char a = 255) {
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    unsigned char data[] = { r, g, b, a };
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

// Hash-based noise for dissolve texture (value noise)
static float HashNoise(int x, int y) {
    int n = x + y * 57;
    n = (n << 13) ^ n;
    return (1.0f - ((n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff) / 1073741824.0f) * 0.5f + 0.5f;
}

static float SmoothNoise(float x, float y) {
    int ix = (int)std::floor(x);
    int iy = (int)std::floor(y);
    float fx = x - ix;
    float fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    float a = HashNoise(ix, iy);
    float b = HashNoise(ix + 1, iy);
    float c = HashNoise(ix, iy + 1);
    float d = HashNoise(ix + 1, iy + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}

static unsigned int CreateNoiseTexture(int size) {
    std::vector<unsigned char> data(size * size);
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            float n = SmoothNoise(x * 0.1f, y * 0.1f) * 0.5f
                    + SmoothNoise(x * 0.2f, y * 0.2f) * 0.25f
                    + SmoothNoise(x * 0.4f, y * 0.4f) * 0.125f;
            n = n / 0.875f; // normalize to ~[0,1]
            data[y * size + x] = static_cast<unsigned char>(std::min(std::max(n, 0.0f), 1.0f) * 255.0f);
        }
    }
    unsigned int tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, size, size, 0, GL_RED, GL_UNSIGNED_BYTE, data.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return tex;
}

void Renderer::CreateDefaultTextures() {
    mDefaultWhite  = CreateSinglePixelTexture(255, 255, 255, 255); // diffuse
    mDefaultNormal = CreateSinglePixelTexture(128, 128, 255, 255); // flat normal (0.5,0.5,1.0)
    mDefaultBlack  = CreateSinglePixelTexture(0,   0,   0,   255); // metallic = 0
    mDefaultGray   = CreateSinglePixelTexture(128, 128, 128, 255); // roughness = 0.5
    mDissolveNoise = CreateNoiseTexture(256);
}

void Renderer::Init(int width, int height) {
    mWidth = width;
    mHeight = height;

    InstallDebugCallback();
    DetectGLExtensions();

    // Enable OpenGL capabilities
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);

    // Initialize subsystems
    mGBuffer.Init(width, height);
    mPostProcess.Init(width, height);
    CreateHDRBuffer();
    CreateDefaultTextures();

    // Initialize shadow maps
    mShadowMap.Init();

    // Initialize particle system
    mParticleSystem.Init();

    // Initialize sprite renderer
    mSpriteRenderer.Init();

    // Initialize SDF generator
    mSDFGenerator.Init();

    // Initialize Voxel GI
    mVoxelGI.Init(128);

    // Initialize SDF Ray Tracer
    mSDFRayTracer.Init(width, height, 128);

    // Initialize Hybrid Tracer (Hi-Z + screen-space tracing)
    mHybridTracer.Init(width, height);

    // Load shaders
    mGeometryShader = new Shader("Shaders/geometry_pass.vert", "Shaders/geometry_pass.frag");
    mLightingShader = new Shader("Shaders/screen_quad.vert", "Shaders/lighting_pass.frag");
    mCompositeShader = new Shader("Shaders/screen_quad.vert", "Shaders/composite.frag");
    mDepthPrepassShader = new Shader("Shaders/depth_prepass.vert", "Shaders/depth_prepass.frag");
    mGITemporalShader = new Shader("Shaders/gi_temporal.comp");

    ValidateShaders();

    // Create SSBO for bone matrices
    CreateBoneSSBO();

    // Set fixed texture unit assignments for geometry pass
    mGeometryShader->Use();
    mGeometryShader->SetInt("texture_diffuse1", 0);
    mGeometryShader->SetInt("texture_normal1", 1);
    mGeometryShader->SetInt("texture_metallic1", 2);
    mGeometryShader->SetInt("texture_roughness1", 3);
    mGeometryShader->SetInt("texture_ao1", 4);
    mGeometryShader->SetInt("texture_metallic_roughness1", 5);
    mGeometryShader->SetInt("dissolveNoise", 6);

    std::cout << "Renderer initialized (" << width << "x" << height << ")" << std::endl;
}

void Renderer::Resize(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (width == mWidth && height == mHeight) return;
    mWidth = width;
    mHeight = height;

    mGBuffer.Resize(width, height);
    mPostProcess.Resize(width, height);
    mSDFRayTracer.Resize(width, height);
    mHybridTracer.Resize(width, height);

    if (mHdrFBO) {
        glDeleteFramebuffers(1, &mHdrFBO);
        glDeleteTextures(1, &mHdrColorTexture);
        glDeleteTextures(1, &mGICurrentTex);
        glDeleteTextures(1, &mGIHistoryTex);
        glDeleteTextures(1, &mGIFilteredTex);
        glDeleteRenderbuffers(1, &mHdrDepthRBO);
    }
    CreateHDRBuffer();
}

void Renderer::CreateHDRBuffer() {
    glGenFramebuffers(1, &mHdrFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, mHdrFBO);

    glGenTextures(1, &mHdrColorTexture);
    glBindTexture(GL_TEXTURE_2D, mHdrColorTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, mWidth, mHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mHdrColorTexture, 0);

    // GI indirect output (MRT attachment 1) — for temporal accumulation
    glGenTextures(1, &mGICurrentTex);
    glBindTexture(GL_TEXTURE_2D, mGICurrentTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, mWidth, mHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, mGICurrentTex, 0);

    // GI temporal history and filtered output textures
    for (GLuint* tex : {&mGIHistoryTex, &mGIFilteredTex}) {
        glGenTextures(1, tex);
        glBindTexture(GL_TEXTURE_2D, *tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, mWidth, mHeight, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Enable both draw buffers for MRT
    GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, drawBuffers);

    glGenRenderbuffers(1, &mHdrDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, mHdrDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, mWidth, mHeight);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, mHdrDepthRBO);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Renderer: HDR framebuffer not complete!" << std::endl;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::LoadEnvironment(const std::string& hdrPath) {
    if (!hdrPath.empty()) {
        mIBL.Init(hdrPath);
        mEnvironmentLoaded = true;
        mCurrentEnvironmentPath = hdrPath;
    }
}

void Renderer::Render(scene::Scene& scene, Camera& camera, float deltaTime) {
    // Reload environment if scene changed (e.g. after loading a saved scene)
    if (!scene.hdrEnvironmentPath.empty() && scene.hdrEnvironmentPath != mCurrentEnvironmentPath) {
        LoadEnvironment(scene.hdrEnvironmentPath);
    }

    // Generate SDFs for entities that need them (lazy, one-time per entity)
    GenerateSDFs(scene);

    // Update dirty flags by comparing current vs previous entity transforms
    UpdateSceneDirtyFlags(scene);

    // Day/Night Cycle: update and apply to scene lighting
    if (mDayNightCycle.IsEnabled()) {
        mDayNightCycle.Update(deltaTime);
        scene.directionalLightDir = mDayNightCycle.GetSunDirection();
        scene.directionalLightColor = mDayNightCycle.GetLightColor();
        scene.directionalLightIntensity = mDayNightCycle.GetLightIntensity();
    }

    // Update skeletal animations
    {
        auto& registry = scene.GetRegistry();
        for (auto [entity, animComp] : registry.GetView<ecs::AnimationComponent>()) {
            if (animComp.animator && animComp.playing) {
                animComp.animator->Update(deltaTime);
            }
        }
    }

    // Update sprite animations
    if (mSpritesEnabled) {
        mSpriteRenderer.UpdateAnimations(scene.GetRegistry(), deltaTime);
    }

    // Sync ECS light components → scene light arrays (position follows transform)
    {
        auto& registry = scene.GetRegistry();
        scene.pointLights.clear();
        for (auto [entity, transform, pl] : registry.GetView<ecs::TransformComponent, ecs::PointLightComponent>()) {
            scene.pointLights.push_back({transform.GetWorldPosition(), pl.color, pl.intensity});
        }
        scene.spotLights.clear();
        for (auto [entity, transform, sl] : registry.GetView<ecs::TransformComponent, ecs::SpotLightComponent>()) {
            // Direction is in local space; for now use the component direction directly
            scene.spotLights.push_back({transform.GetWorldPosition(), sl.direction, sl.color,
                                         sl.intensity, sl.cutOff, sl.outerCutOff});
        }
    }

    mFrameIndex++;

    // 0. Shadow Pass (CSM)
    if (mShadowsEnabled) {
        ShadowPass(scene, camera, scene.directionalLightDir);
    }

    // 0.5. Voxel GI: geometry voxelization only when scene changed,
    // but light injection + bounce runs every frame (dynamic lights)
    if (mVoxelGI.IsEnabled()) {
        // Camera-following: update grid centers and mark dirty if cascades moved
        int movedCascades = mVoxelGI.UpdateCenter(camera.Position);
        if (movedCascades & 1) mVoxelsDirty = true;

        if (mVoxelsDirty) {
            VoxelizePass(scene, camera);
            mVoxelsDirty = false;
        } else {
            // Re-inject lights into existing voxels (geometry unchanged, lights may have moved)
            LightInjectPass(scene, camera);
        }
    }

    // 0.75. Depth Prepass (populate depth buffer to eliminate overdraw in G-Buffer fill)
    DepthPrepass(scene, camera);

    // 1. Geometry Pass (fill G-Buffer + motion vectors, uses GL_LEQUAL against prepass depth)
    GeometryPass(scene, camera);

    // Store current viewProjection for next frame's motion vectors
    glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();

    // 1.5. Hi-Z Pass (generate depth mip chain for screen-space tracing)
    if (mHybridTracer.IsEnabled()) {
        HiZPass();
    }

    // 2. Screen-Space Trace Pass (contact shadows + SSR)
    if (mHybridTracer.IsEnabled()) {
        mHybridTracer.SetExternalDenoiserActive(false);
        ScreenSpaceTracePass(scene, camera);
    }

    // 2.5. SDF Ray Trace Pass (soft shadows + AO) — recompose only when scene changed
    if (mSDFRayTracer.IsEnabled()) {
        SDFRayTracePass(scene);
    }

    // 3. Lighting Pass (PBR Stylized + IBL + Cel-Shading)
    LightingPass(scene, camera);

    // 3.5. GI Temporal Accumulation (filter indirect GI using motion vectors)
    if (mGITemporalEnabled && mVoxelGI.IsEnabled()) {
        GITemporalPass();
    }

    // 4. Render skybox into HDR buffer (blit depth from GBuffer first)
    if (mEnvironmentLoaded) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, mGBuffer.GetFBO());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mHdrFBO);
        glBlitFramebuffer(0, 0, mWidth, mHeight, 0, 0, mWidth, mHeight,
                          GL_DEPTH_BUFFER_BIT, GL_NEAREST);

        glBindFramebuffer(GL_FRAMEBUFFER, mHdrFBO);
        // Only draw to color attachment 0 (HDR color), not GI attachment
        GLenum singleBuffer = GL_COLOR_ATTACHMENT0;
        glDrawBuffers(1, &singleBuffer);

        glEnable(GL_DEPTH_TEST);
        glm::vec3 skyTint = mDayNightCycle.IsEnabled() ? mDayNightCycle.GetSkyTint() : glm::vec3(1.0f);
        mIBL.DrawSkybox(view, projection, skyTint);
        glDisable(GL_DEPTH_TEST);

        // Restore both draw buffers
        GLenum drawBuffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, drawBuffers);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 4.5 Particle Pass (forward-rendered into HDR buffer)
    if (mParticlesEnabled) {
        ParticlePass(scene, camera, deltaTime);
    }

    // 5. TAA Pass (temporal resolve on HDR buffer)
    if (mTAAEnabled) {
        TAAPass();
    }

    // 6. Volumetric Fog & God Rays
    if (mVolumetricFogEnabled) {
        VolumetricFogPass(camera, scene.directionalLightDir);
    }

    // 7. Bloom (use TAA output if enabled)
    if (mBloomEnabled) {
        BloomPass();
    }

    // 8. Depth of Field
    if (mDoFEnabled) {
        DoFPass(camera);
    }

    // 8.5 Motion Blur (applied last so it operates on the fully-resolved scene)
    if (mMotionBlurEnabled) {
        MotionBlurPass();
    }

    // 9. Composite (combine everything + tone mapping)
    CompositePass();

    // Save current viewProjection as previous for next frame
    mPrevViewProjection = projection * view;

    // Store current transforms for next frame's motion vectors and dirty detection
    UpdatePrevTransforms(scene);
}

void Renderer::ShadowPass(scene::Scene& scene, Camera& camera, const glm::vec3& lightDir) {
    // Shadow far plane: 100 units (not 1000). Scene geometry is within ~30 units.
    // Tighter cascades = higher shadow resolution = less aliasing.
    mShadowMap.CalculateCascades(camera, lightDir, 0.1f, 100.0f);

    Shader* depthShader = mShadowMap.GetShader();
    depthShader->Use();

    auto& registry = scene.GetRegistry();

    for (int c = 0; c < ShadowMap::NUM_CASCADES; c++) {
        mShadowMap.BindCascade(c);
        depthShader->SetMat4("lightSpaceMatrix", mShadowMap.GetLightSpaceMatrix(c));

        for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
            if (!render.visible || !render.castShadow) continue;

            depthShader->SetMat4("model", transform.worldMatrix);

            if (render.model) {
                render.model->Draw(*depthShader);
            } else if (render.lodModel) {
                float dist = glm::length(camera.Position - transform.GetWorldPosition());
                render.lodModel->Draw(*depthShader, dist);
            }
        }

        // Render sprite shadows (alpha-tested)
        if (mSpritesEnabled) {
            mSpriteRenderer.RenderShadowPass(registry, camera, mShadowMap, c);
        }

        mShadowMap.Unbind(mWidth, mHeight);
    }
}

void Renderer::GeometryPass(scene::Scene& scene, Camera& camera) {
    mGBuffer.Bind();
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_BLEND);

    mGeometryShader->Use();

    // Diagnostic: verify geometry shader is valid (print once)
    static bool checkedOnce = false;
    if (!checkedOnce) {
        checkedOnce = true;
        if (!mGeometryShader->IsValid()) {
            std::cerr << "!!! GEOMETRY SHADER INVALID at draw time! GBuffer will be empty. !!!" << std::endl;
        }
        GLint currentProgram = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
        if (currentProgram != (GLint)mGeometryShader->ID) {
            std::cerr << "!!! GEOMETRY SHADER NOT ACTIVE! Expected " << mGeometryShader->ID
                      << " got " << currentProgram << " !!!" << std::endl;
        }
        GLboolean colorMask[4];
        glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
        if (!colorMask[0] || !colorMask[1] || !colorMask[2] || !colorMask[3]) {
            std::cerr << "!!! COLOR MASK DISABLED in GeometryPass! !!!" << std::endl;
        }
        // Check GBuffer FBO draw buffers
        GLint drawBuf0 = 0;
        glGetIntegerv(GL_DRAW_BUFFER0, &drawBuf0);
        std::cout << "GeometryPass FBO draw buffer 0: " << std::hex << drawBuf0 << std::dec << std::endl;
    }

    glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();

    // TAA: apply sub-pixel jitter to projection matrix
    glm::mat4 jitteredProjection = projection;
    if (mTAAEnabled) {
        int jitterIdx = mFrameIndex % 16;
        float jitterX = (Halton(jitterIdx + 1, 2) - 0.5f) / static_cast<float>(mWidth);
        float jitterY = (Halton(jitterIdx + 1, 3) - 0.5f) / static_cast<float>(mHeight);
        jitteredProjection[2][0] += jitterX * 2.0f;
        jitteredProjection[2][1] += jitterY * 2.0f;
    }

    mGeometryShader->SetMat4("projection", jitteredProjection);
    mGeometryShader->SetMat4("view", view);
    mGeometryShader->SetMat4("prevViewProjection", mPrevViewProjection);

    // Bind default textures to all units the shader samples — even if the
    // material doesn't provide one and a bool guard skips the read, the sampler
    // is still statically declared and the driver validates each unit.
    // Unit 0: diffuse (white), Unit 1: normal (flat), Unit 2: metallic (black),
    // Unit 3: roughness (gray), Unit 4: ao (white),
    // Unit 5: metallic_roughness combined (gray = 0.5 roughness, 0 metallic-ish),
    // Unit 6: dissolveNoise (procedural noise — always valid since CreateDefaultTextures).
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, mDefaultWhite);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, mDefaultNormal);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, mDefaultBlack);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, mDefaultGray);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, mDefaultWhite);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, mDefaultGray);
    glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, mDissolveNoise);

    auto& registry = scene.GetRegistry();
    for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
        if (!render.visible) continue;

        glm::mat4 model = transform.worldMatrix;
        mGeometryShader->SetMat4("model", model);
        // Use previous frame's transform for accurate motion vectors
        glm::mat4 prevModel = model;
        auto prevIt = mPrevEntityTransforms.find(entity);
        if (prevIt != mPrevEntityTransforms.end()) {
            prevModel = prevIt->second;
        }
        mGeometryShader->SetMat4("prevModel", prevModel);
        glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
        mGeometryShader->SetMat3("normalMatrix", normalMatrix);

        // Set emissive color if entity has EmissiveComponent
        if (registry.HasComponent<ecs::EmissiveComponent>(entity)) {
            auto& em = registry.GetComponent<ecs::EmissiveComponent>(entity);
            mGeometryShader->SetVec3("emissiveColor", em.color * em.intensity);
        } else {
            mGeometryShader->SetVec3("emissiveColor", glm::vec3(0.0f));
        }

        // Subsurface scattering
        if (registry.HasComponent<ecs::SSSComponent>(entity)) {
            auto& sss = registry.GetComponent<ecs::SSSComponent>(entity);
            mGeometryShader->SetFloat("sssStrength", sss.strength);
            mGeometryShader->SetVec3("sssTintColor", sss.tintColor);
        } else {
            mGeometryShader->SetFloat("sssStrength", 0.0f);
            mGeometryShader->SetVec3("sssTintColor", glm::vec3(0.0f));
        }

        // Dissolve effect
        if (registry.HasComponent<ecs::DissolveComponent>(entity)) {
            auto& dis = registry.GetComponent<ecs::DissolveComponent>(entity);
            mGeometryShader->SetBool("dissolveEnabled", true);
            mGeometryShader->SetFloat("dissolveAmount", dis.amount);
            mGeometryShader->SetVec3("dissolveEdgeColor", dis.edgeColor);
            mGeometryShader->SetFloat("dissolveEdgeWidth", dis.edgeWidth);
            mGeometryShader->SetFloat("dissolveNoiseScale", dis.noiseScale);
            glActiveTexture(GL_TEXTURE6);
            glBindTexture(GL_TEXTURE_2D, mDissolveNoise);
        } else {
            mGeometryShader->SetBool("dissolveEnabled", false);
        }

        // Skeletal animation: upload bone matrices via SSBO (single GPU transfer)
        bool animated = false;
        if (registry.HasComponent<ecs::AnimationComponent>(entity)) {
            auto& animComp = registry.GetComponent<ecs::AnimationComponent>(entity);
            if (animComp.animator && animComp.animator->HasBones()) {
                animated = true;
                auto& matrices = animComp.animator->GetFinalBoneMatrices();
                int count = std::min(static_cast<int>(matrices.size()), anim::MAX_BONES);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, mBoneSSBO);
                glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, count * sizeof(glm::mat4), glm::value_ptr(matrices[0]));
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mBoneSSBO);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            }
        }
        mGeometryShader->SetBool("hasAnimation", animated);

        if (render.model) {
            render.model->Draw(*mGeometryShader);
        } else if (render.lodModel) {
            float dist = glm::length(camera.Position - transform.GetWorldPosition());
            render.lodModel->Draw(*mGeometryShader, dist);
        }

        // No need to re-bind defaults after draw: the fragment shader uses boolean
        // guards (hasDiffuseMap, hasNormalMap, etc.) to skip unbound texture units.
    }

    // Render sprites into G-Buffer
    if (mSpritesEnabled) {
        mSpriteRenderer.RenderGBufferPass(registry, camera,
            jitteredProjection, view, mPrevViewProjection, mPrevEntityTransforms);
    }

    glDepthFunc(GL_LESS); // Restore default depth function
    mGBuffer.Unbind();
}

void Renderer::LightingPass(scene::Scene& scene, Camera& camera) {
    glBindFramebuffer(GL_FRAMEBUFFER, mHdrFBO);

    GLenum singleBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &singleBuf);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    mLightingShader->Use();

    // Verify shader is active (one-time diagnostic)
    static bool lightingChecked = false;
    if (!lightingChecked) {
        lightingChecked = true;
        GLint prog = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
        bool valid = mLightingShader->IsValid();
        std::cout << "=== LIGHTING SHADER DIAGNOSTIC ===" << std::endl;
        std::cout << "  Program ID: " << mLightingShader->ID << std::endl;
        std::cout << "  Active program: " << prog << std::endl;
        std::cout << "  IsValid: " << valid << std::endl;
        if (!valid || prog != (GLint)mLightingShader->ID) {
            std::cerr << "!!! LIGHTING SHADER FAILED! ID=" << mLightingShader->ID
                      << " active=" << prog << " valid=" << valid << std::endl;
            // Print the link log for diagnosis
            char log[4096];
            GLsizei len = 0;
            glGetProgramInfoLog(mLightingShader->ID, 4096, &len, log);
            if (len > 0) std::cerr << "  Link log: " << log << std::endl;
        }
        std::cout << "==================================" << std::endl;
    }

    // Bind G-Buffer textures
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetPositionTexture());
    mLightingShader->SetInt("gPosition", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetNormalTexture());
    mLightingShader->SetInt("gNormal", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetAlbedoTexture());
    mLightingShader->SetInt("gAlbedo", 2);

    // Emissive
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetEmissiveTexture());
    mLightingShader->SetInt("gEmissive", 7);

    // IBL textures
    if (mEnvironmentLoaded) {
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_CUBE_MAP, mIBL.GetIrradianceMap());
        mLightingShader->SetInt("irradianceMap", 4);

        glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_CUBE_MAP, mIBL.GetPrefilterMap());
        mLightingShader->SetInt("prefilterMap", 5);

        glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, mIBL.GetBRDFLUTTexture());
        mLightingShader->SetInt("brdfLUT", 6);
    }
    mLightingShader->SetBool("iblEnabled", mEnvironmentLoaded);

    // Camera
    mLightingShader->SetVec3("viewPos", camera.Position);

    mLightingShader->SetVec3("sssTintColor", glm::vec3(1.0f, 0.2f, 0.1f));

    glm::vec3 ambientColor = mDayNightCycle.IsEnabled() ? mDayNightCycle.GetAmbientColor() : glm::vec3(0.15f);
    mLightingShader->SetVec3("ambientColor", ambientColor);

    // Directional light
    mLightingShader->SetVec3("dirLight.direction", glm::normalize(scene.directionalLightDir));
    mLightingShader->SetVec3("dirLight.color", scene.directionalLightColor);
    mLightingShader->SetFloat("dirLight.intensity", scene.directionalLightIntensity);

    // Point lights
    int numPointLights = mLocalLightsEnabled ? std::min((int)scene.pointLights.size(), 32) : 0;
    mLightingShader->SetInt("numPointLights", numPointLights);
    for (int i = 0; i < numPointLights; i++) {
        std::string prefix = "pointLights[" + std::to_string(i) + "].";
        mLightingShader->SetVec3(prefix + "position", scene.pointLights[i].position);
        mLightingShader->SetVec3(prefix + "color", scene.pointLights[i].color);
        mLightingShader->SetFloat(prefix + "intensity", scene.pointLights[i].intensity);
    }

    // Spot lights
    int numSpotLights = mLocalLightsEnabled ? std::min((int)scene.spotLights.size(), 16) : 0;
    mLightingShader->SetInt("numSpotLights", numSpotLights);
    for (int i = 0; i < numSpotLights; i++) {
        std::string prefix = "spotLights[" + std::to_string(i) + "].";
        mLightingShader->SetVec3(prefix + "position", scene.spotLights[i].position);
        mLightingShader->SetVec3(prefix + "direction", scene.spotLights[i].direction);
        mLightingShader->SetVec3(prefix + "color", scene.spotLights[i].color);
        mLightingShader->SetFloat(prefix + "intensity", scene.spotLights[i].intensity);
        mLightingShader->SetFloat(prefix + "cutOff", scene.spotLights[i].cutOff);
        mLightingShader->SetFloat(prefix + "outerCutOff", scene.spotLights[i].outerCutOff);
    }

    mLightingShader->SetInt("celBands", mCelShadingBands);

    mLightingShader->SetBool("rimEnabled", mRimEnabled);
    mLightingShader->SetVec3("rimColor", mRimColor);
    mLightingShader->SetFloat("rimPower", mRimPower);
    mLightingShader->SetFloat("rimIntensity", mRimIntensity);

    // Cascaded Shadow Maps
    mLightingShader->SetBool("shadowsEnabled", mShadowsEnabled);
    if (mShadowsEnabled) {
        glm::mat4 view = camera.GetViewMatrix();
        mLightingShader->SetMat4("viewMatrix", view);

        const char* smNames[] = { "shadowMap0", "shadowMap1", "shadowMap2" };
        for (int i = 0; i < ShadowMap::NUM_CASCADES; i++) {
            glActiveTexture(GL_TEXTURE8 + i);
            glBindTexture(GL_TEXTURE_2D, mShadowMap.GetShadowMap(i));
            mLightingShader->SetInt(smNames[i], 8 + i);
            mLightingShader->SetMat4("lightSpaceMatrices[" + std::to_string(i) + "]",
                                      mShadowMap.GetLightSpaceMatrix(i));
            mLightingShader->SetFloat("cascadeSplits[" + std::to_string(i) + "]",
                                       mShadowMap.GetCascadeSplit(i));
        }
    }

    // CSM QoL (C4)
    mLightingShader->SetBool("csmFadeEnabled", mCSMFadeEnabled);
    mLightingShader->SetFloat("shadowFarPlane", 100.0f);
    mLightingShader->SetBool("normalOffsetEnabled", mNormalOffsetEnabled);
    mLightingShader->SetFloat("normalOffsetScale", mNormalOffsetScale);

    // SDF
    bool sdfActive = mSDFRayTracer.IsEnabled() && mSDFRayTracer.HasSDFData();
    mLightingShader->SetBool("sdfShadowsEnabled", sdfActive);
    if (sdfActive) {
        glActiveTexture(GL_TEXTURE12);
        glBindTexture(GL_TEXTURE_2D, mSDFRayTracer.GetOutputTexture());
        mLightingShader->SetInt("sdfShadowAO", 12);
    }

    GLuint globalSDFTex = sdfActive ? mSDFRayTracer.GetGlobalSDF() : mVoxelGI.GetRadianceTexture();
    glBindTextureUnit(3, globalSDFTex);
    mLightingShader->SetInt("globalSDF", 3);
    if (sdfActive) {
        mLightingShader->SetVec3("sdfGridMin", mVoxelGI.GetGridMin());
        mLightingShader->SetVec3("sdfGridMax", mVoxelGI.GetGridMax());
        mLightingShader->SetInt("sdfResolution", 128);
    }

    // Screen-space tracing
    bool hybridActive = mHybridTracer.IsEnabled();
    mLightingShader->SetBool("contactShadowEnabled", hybridActive && mHybridTracer.IsContactShadowEnabled());
    mLightingShader->SetBool("ssrEnabled", hybridActive && mHybridTracer.IsSSREnabled());
    if (hybridActive) {
        glActiveTexture(GL_TEXTURE13);
        glBindTexture(GL_TEXTURE_2D, mHybridTracer.GetContactShadowTexture());
        mLightingShader->SetInt("contactShadowTex", 13);
        glActiveTexture(GL_TEXTURE14);
        glBindTexture(GL_TEXTURE_2D, mHybridTracer.GetSSRTexture());
        mLightingShader->SetInt("ssrTex", 14);
    }

    mLightingShader->SetFloat("giDiffuseIntensity", mGIDiffuseIntensity);
    mLightingShader->SetFloat("giSpecularIntensity", mGISpecularIntensity);

    // Debug view
    mLightingShader->SetInt("debugView", mDebugView);

    // VXGI textures - MUST bind valid 3D textures to all sampler3D units
    int baseUnit = 15;
    mVoxelGI.BindRadianceAniso(baseUnit);
    mLightingShader->SetInt("voxelRadiancePosX", baseUnit + 0);
    mLightingShader->SetInt("voxelRadianceNegX", baseUnit + 1);
    mLightingShader->SetInt("voxelRadiancePosY", baseUnit + 2);
    mLightingShader->SetInt("voxelRadianceNegY", baseUnit + 3);
    mLightingShader->SetInt("voxelRadiancePosZ", baseUnit + 4);
    mLightingShader->SetInt("voxelRadianceNegZ", baseUnit + 5);
    mLightingShader->SetInt("voxelOpacity", baseUnit + 6);

    bool clipmapActive = mVoxelGI.IsClipmapEnabled();
    mLightingShader->SetBool("clipmapEnabled", clipmapActive);
    // ALWAYS set far cascade sampler units — even when clipmap is off, the sampler3D
    // uniforms must point to valid 3D texture units to avoid NVIDIA type mismatch.
    mLightingShader->SetInt("voxelFarRadiancePosX", baseUnit + 7);
    mLightingShader->SetInt("voxelFarRadianceNegX", baseUnit + 8);
    mLightingShader->SetInt("voxelFarRadiancePosY", baseUnit + 9);
    mLightingShader->SetInt("voxelFarRadianceNegY", baseUnit + 10);
    mLightingShader->SetInt("voxelFarRadiancePosZ", baseUnit + 11);
    mLightingShader->SetInt("voxelFarRadianceNegZ", baseUnit + 12);
    mLightingShader->SetInt("voxelFarOpacity", baseUnit + 13);
    if (clipmapActive) {
        mLightingShader->SetVec3("voxelFarGridMin", mVoxelGI.GetFarGridMin());
        mLightingShader->SetVec3("voxelFarGridMax", mVoxelGI.GetFarGridMax());
        mLightingShader->SetInt("voxelFarResolution", mVoxelGI.GetFarResolution());
    }

    bool vxgiActive = mVoxelGI.IsEnabled();
    mLightingShader->SetBool("vxgiEnabled", vxgiActive);
    if (vxgiActive) {
        mLightingShader->SetVec3("voxelGridMin", mVoxelGI.GetGridMin());
        mLightingShader->SetVec3("voxelGridMax", mVoxelGI.GetGridMax());
        mLightingShader->SetInt("voxelResolution", mVoxelGI.GetResolution());
    }

    mLightingShader->SetBool("giTemporalEnabled", mGITemporalEnabled);
    if (mGITemporalEnabled) {
        int giPrevUnit = baseUnit + 14;
        glBindTextureUnit(giPrevUnit, mGIFilteredTex);
        mLightingShader->SetInt("giFilteredPrev", giPrevUnit);
    }

    // Render fullscreen quad
    glBindVertexArray(mPostProcess.GetQuadVAO());
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Restore dual draw buffers for subsequent passes (skybox, particles)
    GLenum drawBufs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, drawBufs);

    glEnable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::GITemporalPass() {
    mGITemporalShader->Use();

    // Bind current GI (from lighting pass MRT)
    glBindTextureUnit(0, mGICurrentTex);
    mGITemporalShader->SetInt("uGICurrent", 0);

    // Bind history (previous frame's filtered output)
    glBindTextureUnit(1, mGIHistoryTex);
    mGITemporalShader->SetInt("uGIHistory", 1);

    // Motion vectors from G-Buffer
    glBindTextureUnit(2, mGBuffer.GetMotionTexture());
    mGITemporalShader->SetInt("uMotionTex", 2);

    // Depth
    glBindTextureUnit(3, mGBuffer.GetDepthTexture());
    mGITemporalShader->SetInt("uDepthCurrent", 3);

    // Output: filtered GI
    glBindImageTexture(0, mGIFilteredTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    mGITemporalShader->SetVec2("uResolution", glm::vec2(mWidth, mHeight));
    mGITemporalShader->SetFloat("uBlendFactor", 0.85f);

    int groupsX = (mWidth + 7) / 8;
    int groupsY = (mHeight + 7) / 8;
    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    // Swap: filtered becomes history for next frame
    std::swap(mGIFilteredTex, mGIHistoryTex);
}

void Renderer::ParticlePass(scene::Scene& scene, Camera& camera, float deltaTime) {
    // Sync emitter positions from ECS
    auto& registry = scene.GetRegistry();
    for (auto [entity, transform, emitter] :
         registry.GetView<ecs::TransformComponent, ecs::ParticleEmitterComponent>()) {
        if (emitter.needsRegistration) {
            emitter.emitterID = mParticleSystem.AddEmitter(emitter.config);
            emitter.needsRegistration = false;
        }
        mParticleSystem.SetEmitterPosition(emitter.emitterID, transform.GetWorldPosition());
    }

    // Update simulation (compute shader dispatch)
    mParticleSystem.Update(deltaTime);

    // Render into HDR FBO (only color attachment 0, not GI)
    glBindFramebuffer(GL_FRAMEBUFFER, mHdrFBO);
    GLenum singleBuf = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &singleBuf);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE); // additive blending

    glm::mat4 projection = glm::perspective(
        glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();

    mParticleSystem.Render(view, projection, camera.Position);

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // Restore both draw buffers
    GLenum drawBufs[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, drawBufs);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::VolumetricFogPass(Camera& camera, const glm::vec3& lightDir) {
    glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();
    glm::mat4 invViewProj = glm::inverse(projection * view);

    glm::vec3 fogColor = mDayNightCycle.IsEnabled()
        ? mDayNightCycle.GetLightColor() * mDayNightCycle.GetSkyTint()
        : glm::vec3(1.0f, 0.95f, 0.8f);

    unsigned int voxelTex = mVoxelGI.IsEnabled() ? mVoxelGI.GetRadianceTexture() : 0;

    // Cascade-0 shadow for per-step occlusion of god rays. Without this, fog
    // scatters sunlight uniformly regardless of geometric occlusion.
    unsigned int fogShadowMap = mShadowsEnabled ? mShadowMap.GetShadowMap(0) : 0;
    glm::mat4 fogLightMatrix = mShadowMap.GetLightSpaceMatrix(0);

    // Seconds since program start (drives the Perlin noise scroll for animated fog).
    float currentTime = static_cast<float>(SDL_GetTicks()) * 0.001f;

    mPostProcess.RenderVolumetricFog(mGBuffer.GetDepthTexture(), invViewProj,
                                      camera.Position, lightDir, fogColor, mFogDensity,
                                      voxelTex, mVoxelGI.GetGridMin(), mVoxelGI.GetGridMax(),
                                      /*giFogIntensity*/ 0.5f,
                                      fogShadowMap, fogLightMatrix,
                                      /*noiseScale*/ 0.15f, /*noiseStrength*/ 0.4f,
                                      currentTime);
}

void Renderer::TAAPass() {
    // Swap first: previous "current" becomes history, new "current" is write target
    mPostProcess.SwapTAAHistory();
    mPostProcess.SetTAASharpenStrength(mTAASharpenStrength);
    mPostProcess.RenderTAA(mHdrColorTexture, mGBuffer.GetMotionTexture());
}

void Renderer::BloomPass() {
    // Use TAA result if enabled, otherwise raw HDR
    unsigned int sourceTexture = mTAAEnabled ? mPostProcess.GetTAATexture() : mHdrColorTexture;
    mPostProcess.RenderBloom(sourceTexture, 1.0f, mBloomIterations);
}

void Renderer::MotionBlurPass() {
    // Source = whatever the latest post-process step produced. Matches the
    // CompositePass()'s sceneTexture-selection order so the motion blur
    // operates on the same image the composite would have used.
    unsigned int sourceTexture = mHdrColorTexture;
    if (mTAAEnabled) sourceTexture = mPostProcess.GetTAATexture();
    if (mDoFEnabled) sourceTexture = mPostProcess.GetDoFTexture();
    mPostProcess.RenderMotionBlur(sourceTexture, mGBuffer.GetMotionTexture(),
                                   mMotionBlurScale, mMotionBlurSamples);
}

void Renderer::DoFPass(Camera& camera) {
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;
    // Use TAA result if enabled
    unsigned int sourceTexture = mTAAEnabled ? mPostProcess.GetTAATexture() : mHdrColorTexture;
    mPostProcess.RenderDoF(sourceTexture, mGBuffer.GetDepthTexture(),
                            mDoFFocusDistance, mDoFFocusRange, mDoFMaxBlur,
                            nearPlane, farPlane);
}

void Renderer::CompositePass() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(mViewportOffsetX, mViewportOffsetY, mWidth, mHeight);
    glDisable(GL_DEPTH_TEST);

    mCompositeShader->Use();

    // HDR scene: pick the latest result in the chain (MotionBlur > DoF > TAA > raw HDR)
    unsigned int sceneTexture = mHdrColorTexture;
    if (mTAAEnabled) sceneTexture = mPostProcess.GetTAATexture();
    if (mDoFEnabled) sceneTexture = mPostProcess.GetDoFTexture();
    if (mMotionBlurEnabled) sceneTexture = mPostProcess.GetMotionBlurTexture();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture);
    mCompositeShader->SetInt("sceneTexture", 0);

    // Volumetric fog — bind a valid 1x1 placeholder when disabled to avoid
    // "texture object 0 has no defined base level" driver warnings.
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mVolumetricFogEnabled ? mPostProcess.GetVolumetricTexture() : mDefaultBlack);
    mCompositeShader->SetInt("volumetricTexture", 1);
    mCompositeShader->SetBool("volumetricEnabled", mVolumetricFogEnabled);

    // G-Buffer normal for Sobel edge detection
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetNormalTexture());
    mCompositeShader->SetInt("gNormal", 2);

    // Depth for Sobel
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetDepthTexture());
    mCompositeShader->SetInt("depthTexture", 3);

    // Bloom — placeholder when off (same reason as volumetric).
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, mBloomEnabled ? mPostProcess.GetBloomTexture() : mDefaultBlack);
    mCompositeShader->SetInt("bloomTexture", 4);
    mCompositeShader->SetBool("bloomEnabled", mBloomEnabled);

    // G-Buffer emissive (for unlit sprite detection in Sobel)
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, mGBuffer.GetEmissiveTexture());
    mCompositeShader->SetInt("gEmissive", 5);

    // Color Grading
    mCompositeShader->SetBool("colorGradingEnabled", mColorGradingEnabled);
    mCompositeShader->SetFloat("cgTemperature", mCGTemperature);
    mCompositeShader->SetFloat("cgTint", mCGTint);
    mCompositeShader->SetFloat("cgSaturation", mCGSaturation);
    mCompositeShader->SetFloat("cgContrast", mCGContrast);
    mCompositeShader->SetFloat("cgBrightness", mCGBrightness);
    mCompositeShader->SetVec3("cgLiftShadows", mCGLiftShadows);
    mCompositeShader->SetVec3("cgGammaMiddle", mCGGammaMiddle);
    mCompositeShader->SetVec3("cgGainHighlights", mCGGainHighlights);

    // Cel-shading outline settings
    mCompositeShader->SetFloat("outlineThickness", mOutlineThickness);
    mCompositeShader->SetVec2("texelSize", glm::vec2(1.0f / mWidth, 1.0f / mHeight));
    mCompositeShader->SetFloat("exposure", mExposure);

    // Fade transition
    mCompositeShader->SetFloat("fadeOpacity", mFadeOpacity);
    mCompositeShader->SetVec3("fadeColor", mFadeColor);

    glBindVertexArray(mPostProcess.GetQuadVAO());
    glDrawArrays(GL_TRIANGLES, 0, 6);

    glEnable(GL_DEPTH_TEST);
}

void Renderer::HiZPass() {
    mHybridTracer.GenerateHiZ(mGBuffer.GetDepthTexture());
}

void Renderer::ScreenSpaceTracePass(scene::Scene& scene, Camera& camera) {
    glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();

    // Step 1: contact shadows (+ SSR if ray sorting is disabled)
    mHybridTracer.TraceScreenSpace(
        mGBuffer.GetPositionTexture(),
        mGBuffer.GetNormalTexture(),
        mGBuffer.GetAlbedoTexture(),
        mHdrColorTexture,
        view, projection,
        camera.Position,
        scene.directionalLightDir
    );

    // Step 2: Sorted ray SSR with packet tracing (if enabled)
    if (mHybridTracer.IsSSREnabled() && mHybridTracer.IsRaySortingEnabled()) {
        mHybridTracer.TraceSSRSorted(
            mGBuffer.GetPositionTexture(),
            mGBuffer.GetNormalTexture(),
            mGBuffer.GetAlbedoTexture(),
            mHdrColorTexture,
            view, projection,
            camera.Position
        );
    }

    // Step 3: SVGF denoise SSR (temporal accumulation + spatial a-trous filter)
    if (mHybridTracer.IsSSREnabled()) {
        mHybridTracer.ResolveSSRSVGF(
            mGBuffer.GetMotionTexture(),
            mGBuffer.GetNormalTexture(),
            mGBuffer.GetPositionTexture()
        );
    }
}

void Renderer::SDFRayTracePass(scene::Scene& scene) {
    // Only recompose global SDF when entity transforms have changed
    if (mSDFDirty) {
        mSDFRayTracer.ComposeGlobalSDF(scene, mVoxelGI.GetGridMin(), mVoxelGI.GetGridMax());
        mSDFDirty = false;
    }

    // Only ray trace if we actually have SDF geometry; skip if the global SDF is empty
    // (tracing an empty SDF wastes GPU time and could produce bad values on some drivers)
    if (!mSDFRayTracer.HasSDFData()) return;

    mSDFRayTracer.Trace(mGBuffer.GetPositionTexture(), mGBuffer.GetNormalTexture(),
                         scene.directionalLightDir, mWidth, mHeight);
}

void Renderer::VoxelizePass(scene::Scene& scene, Camera& camera) {
    // Save current GL state
    GLint prevViewport[4];
    glGetIntegerv(GL_VIEWPORT, prevViewport);
    GLint prevFBO;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

    // Disable depth, color writes, culling — we just want to rasterize for imageStore
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Conservative rasterization: cover every voxel that a triangle touches,
    // even if the triangle's edge misses the voxel center. Eliminates the
    // "cracks" artifact (book p.18, fig 14-16) where thin/oblique geometry
    // leaves gaps in the voxel coverage.
    if (mConservativeRasterAvailable) {
        glEnable(GL_CONSERVATIVE_RASTERIZATION_NV);
    }

    Shader* voxShader = mVoxelGI.GetVoxelizeShader();

    // Voxelize into each active cascade (different grid bounds, potentially different resolution)
    int numCascades = mVoxelGI.GetNumActiveCascades();
    for (int cascade = 0; cascade < numCascades; cascade++) {
        const VoxelCascade& c = mVoxelGI.GetCascade(cascade);

        // Set viewport to this cascade's resolution
        glViewport(0, 0, c.resolution, c.resolution);

        // Clear this cascade's voxel textures
        mVoxelGI.Clear(cascade);

        // Setup voxelize shader with this cascade's grid params
        voxShader->Use();
        mVoxelGI.BindForVoxelization(cascade);
        voxShader->SetInt("texture_diffuse1", 0);

        // Render all visible entities into this cascade
        auto& registry = scene.GetRegistry();
        voxShader->SetFloat("uAlphaClip", 0.0f); // No alpha clip for meshes

        for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
            if (!render.visible || !render.model) continue;

            glm::mat4 model = transform.worldMatrix;
            voxShader->SetMat4("model", model);
            glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(model)));
            voxShader->SetMat3("normalMatrix", normalMatrix);

            // Pass emissive color if the entity has an EmissiveComponent
            glm::vec3 emissiveColor(0.0f);
            if (registry.HasComponent<ecs::EmissiveComponent>(entity)) {
                auto& emComp = registry.GetComponent<ecs::EmissiveComponent>(entity);
                emissiveColor = emComp.color * emComp.intensity;
            }
            voxShader->SetVec3("uEmissiveColor", emissiveColor);

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, mDefaultWhite);

            render.model->Draw(*voxShader);
        }

        // Voxelize sprites into GI grid
        if (mSpritesEnabled) {
            mSpriteRenderer.RenderVoxelizePass(registry, camera, voxShader);
        }

        // Memory barrier to ensure atomic voxel writes are visible
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    // Resolve atomic accumulators → RGBA8 for all cascades
    for (int cascade = 0; cascade < numCascades; cascade++) {
        mVoxelGI.ResolveVoxelization(cascade);
    }

    // Inject lights + bounce + mipmaps (shared with LightInjectPass)
    LightInjectPass(scene, camera);

    // Restore GL state
    if (mConservativeRasterAvailable) {
        glDisable(GL_CONSERVATIVE_RASTERIZATION_NV);
    }
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFBO);
}

void Renderer::VoxelBouncePass() {
    // Bounce is now integrated into LightInjectPass
}

void Renderer::LightInjectPass(scene::Scene& scene, Camera& camera) {
    // Re-inject all lights into existing voxels (geometry already voxelized).
    // Called every frame to support dynamic/moving lights.

    glm::vec3 ambientColor = mDayNightCycle.IsEnabled() ? mDayNightCycle.GetAmbientColor() : glm::vec3(0.15f);

    glm::mat4 lightSpaceMatrices[3];
    float cascadeSplits[3];
    GLuint shadowMaps[3] = {0, 0, 0};
    if (mShadowsEnabled) {
        for (int i = 0; i < 3; i++) {
            lightSpaceMatrices[i] = mShadowMap.GetLightSpaceMatrix(i);
            cascadeSplits[i] = mShadowMap.GetCascadeSplit(i);
            shadowMaps[i] = mShadowMap.GetShadowMap(i);
        }
    }

    glm::mat4 viewMatrix = camera.GetViewMatrix();

    // Build light arrays (skip if local lights disabled)
    std::vector<VoxelPointLight> voxelPointLights;
    if (mLocalLightsEnabled) {
        for (const auto& pl : scene.pointLights) {
            voxelPointLights.push_back({pl.position, pl.color, pl.intensity});
        }
    }
    std::vector<VoxelSpotLight> voxelSpotLights;
    if (mLocalLightsEnabled) {
        for (const auto& sl : scene.spotLights) {
            voxelSpotLights.push_back({sl.position, sl.direction, sl.color,
                                        sl.intensity, sl.cutOff, sl.outerCutOff});
        }
    }

    // SDF for point/spot light shadows and bounce acceleration
    // Only pass the global SDF if it actually has composed geometry data
    GLuint globalSDF = (mSDFRayTracer.IsEnabled() && mSDFRayTracer.HasSDFData()) ? mSDFRayTracer.GetGlobalSDF() : 0;

    mVoxelGI.InjectLightAniso(scene.directionalLightDir, scene.directionalLightColor,
                               scene.directionalLightIntensity, ambientColor,
                               shadowMaps[0], shadowMaps[1], shadowMaps[2],
                               lightSpaceMatrices, cascadeSplits, viewMatrix,
                               voxelPointLights, voxelSpotLights, globalSDF);

    // Multi-bounce (SDF-accelerated)
    int bounceIters = mVoxelGI.GetBounceIterations();
    if (bounceIters > 0) {
        mVoxelGI.GenerateAnisotropicMipmaps();
        for (int i = 0; i < bounceIters; i++) {
            mVoxelGI.SwapRadianceBuffers();
            mVoxelGI.ComputeMultiBounce(globalSDF, i);
        }
    }

    // Final mipmaps for cone tracing
    mVoxelGI.GenerateAnisotropicMipmaps();
}

void Renderer::GenerateSDFs(scene::Scene& scene) {
    auto& registry = scene.GetRegistry();
    auto view = registry.GetView<ecs::RenderComponent, ecs::SDFComponent>();

    for (auto [entity, render, sdf] : view) {
        if (sdf.generated || !render.model) continue;

        auto result = mSDFGenerator.Generate(*render.model, sdf.resolution);
        sdf.sdfTexture = result.texture3D;
        sdf.aabbMin = result.aabbMin;
        sdf.aabbMax = result.aabbMax;
        sdf.generated = true;
    }
}

void Renderer::DepthPrepass(scene::Scene& scene, Camera& camera) {
    // Z-prepass: render depth only with a minimal shader to populate the depth buffer.
    // This allows the G-Buffer fill to use GL_LEQUAL and skip overdraw fragments.
    mGBuffer.Bind();
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    mDepthPrepassShader->Use();
    glm::mat4 projection = glm::perspective(glm::radians(camera.Zoom), (float)mWidth / mHeight, 0.1f, 1000.0f);
    glm::mat4 view = camera.GetViewMatrix();

    // Apply same TAA jitter as geometry pass for consistent depth
    if (mTAAEnabled) {
        int jitterIdx = mFrameIndex % 16;
        float jitterX = (Halton(jitterIdx + 1, 2) - 0.5f) / static_cast<float>(mWidth);
        float jitterY = (Halton(jitterIdx + 1, 3) - 0.5f) / static_cast<float>(mHeight);
        projection[2][0] += jitterX * 2.0f;
        projection[2][1] += jitterY * 2.0f;
    }

    mDepthPrepassShader->SetMat4("projection", projection);
    mDepthPrepassShader->SetMat4("view", view);

    auto& registry = scene.GetRegistry();
    for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
        if (!render.visible) continue;
        if (registry.HasComponent<ecs::DissolveComponent>(entity)) continue;

        mDepthPrepassShader->SetMat4("model", transform.worldMatrix);

        bool animated = false;
        if (registry.HasComponent<ecs::AnimationComponent>(entity)) {
            auto& animComp = registry.GetComponent<ecs::AnimationComponent>(entity);
            if (animComp.animator && animComp.animator->HasBones()) {
                animated = true;
                auto& matrices = animComp.animator->GetFinalBoneMatrices();
                int count = std::min(static_cast<int>(matrices.size()), anim::MAX_BONES);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, mBoneSSBO);
                glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, count * sizeof(glm::mat4), glm::value_ptr(matrices[0]));
                glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mBoneSSBO);
                glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            }
        }
        mDepthPrepassShader->SetBool("hasAnimation", animated);

        if (render.model) {
            render.model->Draw(*mDepthPrepassShader);
        } else if (render.lodModel) {
            float dist = glm::length(camera.Position - transform.GetWorldPosition());
            render.lodModel->Draw(*mDepthPrepassShader, dist);
        }
    }

    // NOTE: Sprites are NOT rendered in the depth prepass.
    // The shadow shader computes gl_Position as (P*V)*M*pos (combined matrix),
    // while the G-Buffer shader computes P*V*(M*pos) (separate multiplications).
    // Floating-point associativity differences cause depth mismatches, making
    // sprite fragments fail GL_LEQUAL in the G-Buffer pass → black pixels.
    // Sprites are simple quads so skipping them here has negligible impact.

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    mGBuffer.Unbind();
}

void Renderer::CreateBoneSSBO() {
    glGenBuffers(1, &mBoneSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, mBoneSSBO);
    // Pre-allocate for MAX_BONES matrices (128 * 64 bytes = 8KB)
    glBufferData(GL_SHADER_STORAGE_BUFFER, anim::MAX_BONES * sizeof(glm::mat4), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
}

void Renderer::UpdateSceneDirtyFlags(scene::Scene& scene) {
    // Compare current transforms against previous frame's stored transforms.
    // Do NOT update mPrevEntityTransforms here — it's needed for motion vectors in GeometryPass.
    auto& registry = scene.GetRegistry();
    bool anyChanged = false;
    size_t currentCount = 0;

    for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
        if (!render.visible) continue;
        currentCount++;

        glm::mat4 currentMatrix = transform.worldMatrix;
        auto it = mPrevEntityTransforms.find(entity);
        if (it == mPrevEntityTransforms.end() || it->second != currentMatrix) {
            anyChanged = true;
        }
    }

    if (currentCount != mPrevEntityCount) {
        anyChanged = true;
    }

    if (anyChanged) {
        mVoxelsDirty = true;
        mSDFDirty = true;
    }
}

void Renderer::UpdatePrevTransforms(scene::Scene& scene) {
    // Store current transforms for next frame's dirty detection and motion vectors
    auto& registry = scene.GetRegistry();
    mPrevEntityTransforms.clear();
    size_t count = 0;
    for (auto [entity, transform, render] : registry.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
        if (!render.visible) continue;
        count++;
        mPrevEntityTransforms[entity] = transform.worldMatrix;
    }
    mPrevEntityCount = count;
}

void Renderer::Cleanup() {
    mSDFGenerator.Cleanup();
    mVoxelGI.Cleanup();
    mSDFRayTracer.Cleanup();
    mHybridTracer.Cleanup();
    if (mHdrFBO) {
        glDeleteFramebuffers(1, &mHdrFBO);
        glDeleteTextures(1, &mHdrColorTexture);
        glDeleteTextures(1, &mGICurrentTex);
        glDeleteTextures(1, &mGIHistoryTex);
        glDeleteTextures(1, &mGIFilteredTex);
        glDeleteRenderbuffers(1, &mHdrDepthRBO);
    }
    if (mBoneSSBO) glDeleteBuffers(1, &mBoneSSBO);
    if (mDefaultWhite) glDeleteTextures(1, &mDefaultWhite);
    if (mDefaultNormal) glDeleteTextures(1, &mDefaultNormal);
    if (mDefaultBlack) glDeleteTextures(1, &mDefaultBlack);
    if (mDefaultGray) glDeleteTextures(1, &mDefaultGray);
    if (mDissolveNoise) glDeleteTextures(1, &mDissolveNoise);
    delete mGeometryShader;
    delete mLightingShader;
    delete mCompositeShader;
    delete mDepthPrepassShader;
    delete mGITemporalShader;
}

void APIENTRY Renderer::GLDebugCallback(GLenum source, GLenum type, GLuint id,
                                        GLenum severity, GLsizei /*length*/,
                                        const GLchar* message, const void* /*userParam*/) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    // NVIDIA-specific noise filters:
    // 131185 = "Buffer object memory hint" — allocation chatter.
    // 131169 = "Framebuffer detailed info: driver allocated storage" — pure info on FBO creation/resize.
    if (id == 131185 || id == 131169) return;

    const char* sourceStr = "?";
    switch (source) {
        case GL_DEBUG_SOURCE_API:             sourceStr = "API"; break;
        case GL_DEBUG_SOURCE_WINDOW_SYSTEM:   sourceStr = "Window"; break;
        case GL_DEBUG_SOURCE_SHADER_COMPILER: sourceStr = "Shader"; break;
        case GL_DEBUG_SOURCE_THIRD_PARTY:     sourceStr = "ThirdParty"; break;
        case GL_DEBUG_SOURCE_APPLICATION:     sourceStr = "App"; break;
        case GL_DEBUG_SOURCE_OTHER:           sourceStr = "Other"; break;
    }

    const char* typeStr = "?";
    switch (type) {
        case GL_DEBUG_TYPE_ERROR:               typeStr = "ERROR"; break;
        case GL_DEBUG_TYPE_DEPRECATED_BEHAVIOR: typeStr = "DEPRECATED"; break;
        case GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR:  typeStr = "UNDEFINED"; break;
        case GL_DEBUG_TYPE_PORTABILITY:         typeStr = "PORTABILITY"; break;
        case GL_DEBUG_TYPE_PERFORMANCE:         typeStr = "PERFORMANCE"; break;
        case GL_DEBUG_TYPE_MARKER:              typeStr = "MARKER"; break;
        case GL_DEBUG_TYPE_OTHER:               typeStr = "OTHER"; break;
    }

    const char* sevStr = "?";
    std::ostream* out = &std::cout;
    switch (severity) {
        case GL_DEBUG_SEVERITY_HIGH:   sevStr = "HIGH";   out = &std::cerr; break;
        case GL_DEBUG_SEVERITY_MEDIUM: sevStr = "MEDIUM"; out = &std::cerr; break;
        case GL_DEBUG_SEVERITY_LOW:    sevStr = "LOW";    break;
    }

    (*out) << "[GL " << sevStr << "][" << sourceStr << "/" << typeStr
           << "][id=" << id << "] " << message << std::endl;
}

void Renderer::InstallDebugCallback() {
    if (!glDebugMessageCallback) {
        std::cerr << "[GL] glDebugMessageCallback unavailable — driver lacks KHR_debug." << std::endl;
        return;
    }

    GLint flags = 0;
    glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
    if (!(flags & GL_CONTEXT_FLAG_DEBUG_BIT)) {
        std::cout << "[GL] Context not created with DEBUG bit — callback active but messages may be sparse." << std::endl;
    }

    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(&Renderer::GLDebugCallback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr, GL_TRUE);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);

    std::cout << "[GL] Debug callback installed." << std::endl;
}

void Renderer::DetectGLExtensions() {
    mConservativeRasterAvailable = false;
    GLint numExt = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExt);
    for (GLint i = 0; i < numExt; i++) {
        const char* ext = (const char*)glGetStringi(GL_EXTENSIONS, i);
        if (ext && std::strcmp(ext, "GL_NV_conservative_raster") == 0) {
            mConservativeRasterAvailable = true;
            break;
        }
    }
    std::cout << "[GL] GL_NV_conservative_raster: "
              << (mConservativeRasterAvailable ? "supported" : "NOT supported") << std::endl;
}

void Renderer::ValidateShaders() {
    struct Entry { const char* name; Shader* shader; bool critical; };
    Entry entries[] = {
        { "geometry_pass",  mGeometryShader,    true  },
        { "lighting_pass",  mLightingShader,    true  },
        { "composite",      mCompositeShader,   true  },
        { "depth_prepass",  mDepthPrepassShader, false },
        { "gi_temporal",    mGITemporalShader,  false },
    };
    int failed = 0;
    for (const auto& e : entries) {
        if (!e.shader || !e.shader->IsValid()) {
            const char* tag = e.critical ? "CRITICAL" : "WARN";
            std::cerr << "!!! [" << tag << "] Shader '" << e.name
                      << "' FAILED to compile/link." << std::endl;
            ++failed;
        }
    }
    if (failed == 0) std::cout << "[Renderer] All core shaders compiled OK." << std::endl;
}
