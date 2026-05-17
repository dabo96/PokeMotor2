#pragma once
#include "GBuffer.h"
#include "IBL.h"
#include "PostProcess.h"
#include "ShadowMap.h"
#include "ParticleSystem.h"
#include "DayNightCycle.h"
#include "SDFGenerator.h"
#include "VoxelGI.h"
#include "SDFRayTracer.h"
#include "HybridTracer.h"
#include "SpriteRenderer.h"
#include "Shader.h"
#include "../Core/Camera.h"
#include "../Core/Scene/Scene.h"
#include <memory>
#include <unordered_map>
#include <algorithm>

class Renderer {
public:
    Renderer() = default;
    ~Renderer();

    void Init(int width, int height);
    void Resize(int width, int height);

    // Main render pipeline
    void Render(scene::Scene& scene, Camera& camera, float deltaTime);

    // Load environment for IBL
    void LoadEnvironment(const std::string& hdrPath);

    // Settings
    void SetVolumetricFogEnabled(bool enabled) { mVolumetricFogEnabled = enabled; }
    void SetCelShadingBands(int bands) { mCelShadingBands = bands; }
    void SetOutlineThickness(float thickness) { mOutlineThickness = thickness; }
    void SetFogDensity(float density) { mFogDensity = density; }
    void SetFade(float opacity, const glm::vec3& color = glm::vec3(0.0f)) { mFadeOpacity = opacity; mFadeColor = color; }
    float GetFadeOpacity() const { return mFadeOpacity; }
    void SetBloomEnabled(bool enabled) { mBloomEnabled = enabled; }
    void SetBloomIterations(int iters) { mBloomIterations = std::max(1, std::min(iters, 8)); }
    void SetDoFEnabled(bool enabled) { mDoFEnabled = enabled; }
    void SetDoFParams(float focusDist, float focusRange, float maxBlur) {
        mDoFFocusDistance = focusDist;
        mDoFFocusRange = focusRange;
        mDoFMaxBlur = maxBlur;
    }
    void SetShadowsEnabled(bool enabled) { mShadowsEnabled = enabled; }
    void SetLocalLightsEnabled(bool enabled) { mLocalLightsEnabled = enabled; }
    bool GetLocalLightsEnabled() const { return mLocalLightsEnabled; }
    void SetRimLightEnabled(bool enabled) { mRimEnabled = enabled; }
    void SetRimLightColor(const glm::vec3& c) { mRimColor = c; }
    void SetRimLightPower(float p) { mRimPower = p; }
    void SetRimLightIntensity(float i) { mRimIntensity = i; }
    void SetColorGradingEnabled(bool enabled) { mColorGradingEnabled = enabled; }
    void SetColorGradingTemperature(float t) { mCGTemperature = t; }
    void SetColorGradingTint(float t) { mCGTint = t; }
    void SetColorGradingSaturation(float s) { mCGSaturation = s; }
    void SetColorGradingContrast(float c) { mCGContrast = c; }
    void SetColorGradingBrightness(float b) { mCGBrightness = b; }
    void SetColorGradingLift(const glm::vec3& v) { mCGLiftShadows = v; }
    void SetColorGradingGamma(const glm::vec3& v) { mCGGammaMiddle = v; }
    void SetColorGradingGain(const glm::vec3& v) { mCGGainHighlights = v; }
    void SetTAAEnabled(bool enabled) { mTAAEnabled = enabled; }
    void SetTAASharpenStrength(float s) { mTAASharpenStrength = s; }
    void SetMotionBlurEnabled(bool enabled) { mMotionBlurEnabled = enabled; }
    void SetMotionBlurScale(float s) { mMotionBlurScale = s; }
    void SetMotionBlurSamples(int n) { mMotionBlurSamples = n; }
    void SetCSMFadeEnabled(bool enabled) { mCSMFadeEnabled = enabled; }
    void SetNormalOffsetEnabled(bool enabled) { mNormalOffsetEnabled = enabled; }
    void SetNormalOffsetScale(float s) { mNormalOffsetScale = s; }
    void SetGITemporalEnabled(bool enabled) { mGITemporalEnabled = enabled; }
    void SetParticlesEnabled(bool enabled) { mParticlesEnabled = enabled; }
    ParticleSystem& GetParticleSystem() { return mParticleSystem; }
    DayNightCycle& GetDayNightCycle() { return mDayNightCycle; }
    SDFGenerator& GetSDFGenerator() { return mSDFGenerator; }
    VoxelGI& GetVoxelGI() { return mVoxelGI; }

    void SetExposure(float e) { mExposure = e; }
    float GetExposure() const { return mExposure; }
    void SetGIDiffuseIntensity(float i) { mGIDiffuseIntensity = i; }
    float GetGIDiffuseIntensity() const { return mGIDiffuseIntensity; }
    void SetGISpecularIntensity(float i) { mGISpecularIntensity = i; }
    float GetGISpecularIntensity() const { return mGISpecularIntensity; }
    void SetVXGIEnabled(bool enabled) { mVoxelGI.SetEnabled(enabled); if (enabled) mVoxelsDirty = true; }
    void SetClipmapEnabled(bool enabled) { mVoxelGI.SetClipmapEnabled(enabled); mVoxelsDirty = true; }
    void SetSDFShadowsEnabled(bool enabled) { mSDFRayTracer.SetEnabled(enabled); if (enabled) mSDFDirty = true; }
    void SetBounceIterations(int n) { mVoxelGI.SetBounceIterations(n); }
    int GetBounceIterations() const { return mVoxelGI.GetBounceIterations(); }
    SDFRayTracer& GetSDFRayTracer() { return mSDFRayTracer; }
    HybridTracer& GetHybridTracer() { return mHybridTracer; }
    void SetHybridTracerEnabled(bool enabled) { mHybridTracer.SetEnabled(enabled); }
    void SetSpritesEnabled(bool enabled) { mSpritesEnabled = enabled; }
    bool GetSpritesEnabled() const { return mSpritesEnabled; }
    SpriteRenderer& GetSpriteRenderer() { return mSpriteRenderer; }
    const GBuffer& GetGBuffer() const { return mGBuffer; }

    // Debug view (0=off, 1=albedo, 2=metallic, 3=roughness, 4=normals, 5=AO, 6=IBL specular)
    void SetDebugView(int view) { mDebugView = view; }
    int GetDebugView() const { return mDebugView; }

    // Generate SDFs for all entities that have SDFComponent but haven't been generated yet
    void GenerateSDFs(scene::Scene& scene);

    // Screen-space offset for the 3D viewport (used by CompositePass to position output)
    void SetViewportOffset(int x, int y) { mViewportOffsetX = x; mViewportOffsetY = y; }

private:
    int mWidth = 0, mHeight = 0;
    int mViewportOffsetX = 0, mViewportOffsetY = 0;  // screen position of the 3D viewport

    GBuffer mGBuffer;
    IBL mIBL;
    PostProcess mPostProcess;
    ShadowMap mShadowMap;
    ParticleSystem mParticleSystem;
    DayNightCycle mDayNightCycle;
    SDFGenerator mSDFGenerator;
    VoxelGI mVoxelGI;
    SDFRayTracer mSDFRayTracer;
    HybridTracer mHybridTracer;
    SpriteRenderer mSpriteRenderer;

    // HDR framebuffer for lighting pass output
    unsigned int mHdrFBO = 0;
    unsigned int mHdrColorTexture = 0;
    unsigned int mHdrDepthRBO = 0;

    // GI temporal accumulation buffers (screen-resolution RGBA16F)
    unsigned int mGICurrentTex = 0;     // Written by lighting pass MRT
    unsigned int mGIHistoryTex = 0;     // Previous frame's filtered GI
    unsigned int mGIFilteredTex = 0;    // Output of temporal filter (becomes next frame's history)
    Shader* mGITemporalShader = nullptr;
    bool mGITemporalEnabled = false;

    // Default 1x1 textures for missing material maps
    unsigned int mDefaultWhite = 0;   // diffuse default
    unsigned int mDefaultNormal = 0;  // flat normal (0.5, 0.5, 1.0)
    unsigned int mDefaultBlack = 0;   // metallic default (0)
    unsigned int mDefaultGray = 0;    // roughness default (0.5)
    unsigned int mDissolveNoise = 0;  // procedural noise for dissolve effect

    // SSBO for bone matrices (avoids per-bone uniform uploads)
    unsigned int mBoneSSBO = 0;

    // Shaders
    Shader* mGeometryShader = nullptr;
    Shader* mLightingShader = nullptr;
    Shader* mCompositeShader = nullptr;
    Shader* mDepthPrepassShader = nullptr;

    // Settings — Core pipeline (Lumen-like + PBR + IBL) enabled by default
    bool mShadowsEnabled = true;       // Core: CSM shadows
    bool mLocalLightsEnabled = true;    // Debug: point + spot lights
    bool mVolumetricFogEnabled = false; // Optional post-process
    int mCelShadingBands = 0;          // Optional stylized (0 = disabled)
    float mOutlineThickness = 0.0f;    // Optional stylized (0 = disabled)
    float mFogDensity = 0.02f;
    bool mBloomEnabled = false;        // Optional post-process
    int mBloomIterations = 5;
    bool mDoFEnabled = false;          // Optional post-process
    float mDoFFocusDistance = 5.0f;
    float mDoFFocusRange = 4.0f;
    float mDoFMaxBlur = 6.0f;
    bool mRimEnabled = false;          // Optional stylized
    glm::vec3 mRimColor{1.0f, 0.95f, 0.8f};
    float mRimPower = 3.0f;
    float mRimIntensity = 0.6f;
    float mFadeOpacity = 0.0f;        // Scene transition fade (0 = no fade, 1 = full color)
    glm::vec3 mFadeColor{0.0f};       // Fade target color (default black)
    bool mColorGradingEnabled = false; // Optional post-process
    float mCGTemperature = 0.15f;
    float mCGTint = 0.0f;
    float mCGSaturation = 1.15f;
    float mCGContrast = 1.05f;
    float mCGBrightness = 0.0f;
    glm::vec3 mCGLiftShadows{0.0f};
    glm::vec3 mCGGammaMiddle{1.0f};
    glm::vec3 mCGGainHighlights{1.0f};
    bool mParticlesEnabled = false;    // Optional
    bool mSpritesEnabled = false;      // Optional: billboard sprites with deferred lighting
    bool mEnvironmentLoaded = false;
    std::string mCurrentEnvironmentPath;  // Track loaded HDR to detect scene changes
    bool mTAAEnabled = false;          // Optional post-process
    float mTAASharpenStrength = 0.0f; // CAS sharpening (C4)
    bool mMotionBlurEnabled = false;   // Optional: multi-sample blur along per-pixel velocity
    float mMotionBlurScale = 1.0f;     // Strength multiplier on the motion vector
    int mMotionBlurSamples = 8;        // Number of samples along the motion vector
    bool mCSMFadeEnabled = false;     // CSM cascade fade (C4)
    bool mNormalOffsetEnabled = false; // Shadow normal offset bias (C4)
    float mNormalOffsetScale = 1.0f;  // World-space normal offset magnitude (C4)
    float mExposure = 1.0f;           // Tone mapping exposure
    float mGIDiffuseIntensity = 3.14159265f; // VXGI indirect diffuse multiplier (compensates 1/π in light injection — Round 1 B1 fix)
    float mGISpecularIntensity = 0.5f; // VXGI indirect specular multiplier
    int mDebugView = 0;               // Debug visualization mode

    // TAA state: previous frame matrices and jitter
    glm::mat4 mPrevViewProjection{1.0f};
    int mFrameIndex = 0;

    // Dirty tracking for voxelization and SDF composition caching
    bool mVoxelsDirty = true;
    bool mSDFDirty = true;
    std::unordered_map<ecs::Entity, glm::mat4> mPrevEntityTransforms;
    size_t mPrevEntityCount = 0;

    void ShadowPass(scene::Scene& scene, Camera& camera, const glm::vec3& lightDir);
    void GeometryPass(scene::Scene& scene, Camera& camera);
    void LightingPass(scene::Scene& scene, Camera& camera);
    void VolumetricFogPass(Camera& camera, const glm::vec3& lightDir);
    void BloomPass();
    void DoFPass(Camera& camera);
    void ParticlePass(scene::Scene& scene, Camera& camera, float deltaTime);
    void VoxelizePass(scene::Scene& scene, Camera& camera);
    void LightInjectPass(scene::Scene& scene, Camera& camera);
    void SDFRayTracePass(scene::Scene& scene);
    void VoxelBouncePass();
    void TAAPass();
    void MotionBlurPass();
    void GITemporalPass();
    void HiZPass();
    void ScreenSpaceTracePass(scene::Scene& scene, Camera& camera);
    void CompositePass();

    void CreateHDRBuffer();
    void CreateDefaultTextures();
    void CreateBoneSSBO();
    void UpdateSceneDirtyFlags(scene::Scene& scene);
    void UpdatePrevTransforms(scene::Scene& scene);
    void DepthPrepass(scene::Scene& scene, Camera& camera);
    void Cleanup();

    void InstallDebugCallback();
    void ValidateShaders();
    void DetectGLExtensions();
    static void APIENTRY GLDebugCallback(GLenum source, GLenum type, GLuint id,
                                         GLenum severity, GLsizei length,
                                         const GLchar* message, const void* userParam);

    bool mConservativeRasterAvailable = false;  // GL_NV_conservative_raster
};
