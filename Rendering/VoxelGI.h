#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

class Shader;

// Light data structs for voxel injection (mirrors Scene.h defs)
struct VoxelPointLight {
    glm::vec3 position;
    glm::vec3 color;
    float intensity;
};

struct VoxelSpotLight {
    glm::vec3 position;
    glm::vec3 direction;
    glm::vec3 color;
    float intensity;
    float cutOff;
    float outerCutOff;
};

// Per-cascade voxel data (textures + grid bounds)
struct VoxelCascade {
    int resolution = 0;
    int mipLevels = 0;
    float halfExtent = 0.0f;    // half-size of cubic grid
    glm::vec3 gridMin{0.0f};
    glm::vec3 gridMax{0.0f};

    // Voxelization textures (written by geometry pass)
    GLuint albedo = 0;      // RGBA8: albedo + opacity
    GLuint normal = 0;      // RGBA8: encoded normal

    // Anisotropic radiance: 6 directional faces (R11G11B10F, mipmapped)
    // Face order: +X, -X, +Y, -Y, +Z, -Z
    GLuint radiance[6] = {};
    GLuint radiancePrev[6] = {};  // Previous frame for bounce ping-pong

    // Separate opacity texture (R8, mipmapped)
    GLuint opacity = 0;

    // Atomic accumulation textures (R32UI, temporary during voxelization).
    // Albedo uses TRUE averaging: 2 textures pack (R<<16)|G and (B<<16)|count.
    // Each channel has 16 bits → up to 256 fragments × 255 = 65280 before overflow.
    // imageAtomicAdd on each gives a race-free sum; resolve divides by count.
    GLuint accumAlbedoRG = 0;  // Packed: (R_sum<<16) | G_sum
    GLuint accumAlbedoBC = 0;  // Packed: (B_sum<<16) | count
    // Normal and Emissive stay on atomicMax (the bias is acceptable here:
    // normals within a voxel are similar, emissive is typically binary).
    GLuint accumNormal = 0;    // Packed: count(8) | B(8) | G(8) | R(8)
    GLuint accumEmissive = 0;  // Same packing for emissive

    // Resolved emissive (RGBA8 — added to radiance during light injection)
    GLuint emissive = 0;
};

class VoxelGI {
public:
    static const int MAX_CASCADES = 2;

    void Init(int resolution = 128);
    void Cleanup();

    // Step 1: Clear voxel textures for a specific cascade (or all)
    void Clear(int cascade = -1);

    // Step 2: Get voxelize shader and grid params for scene rendering
    Shader* GetVoxelizeShader() { return mVoxelizeShader; }

    // Step 3: Inject ALL direct lights into anisotropic radiance (6 faces)
    // Injects into all active cascades
    void InjectLightAniso(const glm::vec3& lightDir, const glm::vec3& lightColor,
                          float lightIntensity, const glm::vec3& ambientColor,
                          GLuint shadowMap0, GLuint shadowMap1, GLuint shadowMap2,
                          const glm::mat4 lightSpaceMatrices[3],
                          const float cascadeSplits[3],
                          const glm::mat4& viewMatrix,
                          const std::vector<VoxelPointLight>& pointLights,
                          const std::vector<VoxelSpotLight>& spotLights,
                          GLuint globalSDF = 0);

    // Step 3b: Swap radiance buffers (current → prev) before bounce
    void SwapRadianceBuffers();

    // Step 3c: Compute voxel-space multi-bounce GI (optionally SDF-accelerated).
    // bounceIndex feeds the shader's path regularization (Ch 17): 0 = first bounce,
    // subsequent bounces inflate cone apertures to dampen fireflies.
    void ComputeMultiBounce(GLuint globalSDF = 0, int bounceIndex = 0);

    // Step 4: Generate anisotropic mipmaps (custom compute, direction-weighted)
    void GenerateAnisotropicMipmaps();

    // Bind anisotropic radiance textures for cone tracing in lighting pass
    // Near cascade: 6 radiance + 1 opacity starting at baseUnit
    // Far cascade (if clipmap): 6 radiance + 1 opacity starting at baseUnit+7
    void BindRadianceAniso(int baseUnit);

    // Get a single radiance face for auxiliary systems (e.g. volumetric fog)
    // Returns +Y face as best approximation for omnidirectional radiance
    GLuint GetRadianceTexture() const { return mCascades[0].radiance[2]; }

    // Accessors for primary (near) cascade
    glm::vec3 GetGridMin() const { return mCascades[0].gridMin; }
    glm::vec3 GetGridMax() const { return mCascades[0].gridMax; }
    int GetResolution() const { return mCascades[0].resolution; }

    // Accessors for far cascade
    glm::vec3 GetFarGridMin() const { return mCascades[1].gridMin; }
    glm::vec3 GetFarGridMax() const { return mCascades[1].gridMax; }
    int GetFarResolution() const { return mCascades[1].resolution; }

    void SetGridBounds(const glm::vec3& min, const glm::vec3& max) {
        mCascades[0].gridMin = min;
        mCascades[0].gridMax = max;
    }

    // Bind image textures for voxelization fragment shader (per cascade)
    void BindForVoxelization(int cascade = 0);

    // Resolve atomic accumulators → RGBA8 (call after voxelization, before light injection)
    void ResolveVoxelization(int cascade);

    // Camera-following: update grid centers to track camera position.
    // Returns bitmask of cascades that moved (bit 0 = near, bit 1 = far).
    int UpdateCenter(const glm::vec3& cameraPos);

    bool IsEnabled() const { return mEnabled; }
    void SetEnabled(bool enabled) { mEnabled = enabled; }

    bool IsClipmapEnabled() const { return mClipmapEnabled; }
    void SetClipmapEnabled(bool enabled) { mClipmapEnabled = enabled; }

    int GetNumActiveCascades() const { return mClipmapEnabled ? 2 : 1; }

    int GetBounceIterations() const { return mBounceIterations; }
    void SetBounceIterations(int n) { mBounceIterations = n; }

    const VoxelCascade& GetCascade(int i) const { return mCascades[i]; }

private:
    bool mEnabled = false;
    bool mClipmapEnabled = false;  // false = single cascade (legacy), true = 2 cascades
    int mBounceIterations = 1;

    VoxelCascade mCascades[MAX_CASCADES];

    // Near cascade config
    float mNearHalfExtent = 15.0f;
    int mNearResolution = 128;

    // Far cascade config
    float mFarHalfExtent = 60.0f;
    int mFarResolution = 64;

    // Camera tracking: last center used for each cascade (for hysteresis)
    glm::vec3 mLastCenter[MAX_CASCADES] = {glm::vec3(0.0f), glm::vec3(0.0f)};

    // Shaders
    Shader* mVoxelizeShader = nullptr;
    Shader* mLightInjectAnisoShader = nullptr;
    Shader* mAnisoMipmapShader = nullptr;
    Shader* mBounceShader = nullptr;

    // Internal: create/destroy textures for a cascade
    void InitCascade(VoxelCascade& c, int resolution, float halfExtent, const glm::vec3& center);
    void CleanupCascade(VoxelCascade& c);
    void ClearCascade(VoxelCascade& c);

    Shader* mVoxelResolveShader = nullptr;

    // Internal: resolve atomic accumulators → RGBA8 albedo/normal
    void ResolveVoxelizationCascade(VoxelCascade& c);

    // Internal: inject/bounce/mipmap for a single cascade
    void InjectLightAnisoCascade(VoxelCascade& c,
                                  const glm::vec3& lightDir, const glm::vec3& lightColor,
                                  float lightIntensity, const glm::vec3& ambientColor,
                                  GLuint shadowMap0, GLuint shadowMap1, GLuint shadowMap2,
                                  const glm::mat4 lightSpaceMatrices[3],
                                  const float cascadeSplits[3],
                                  const glm::mat4& viewMatrix,
                                  const std::vector<VoxelPointLight>& pointLights,
                                  const std::vector<VoxelSpotLight>& spotLights,
                                  GLuint globalSDF);
    void ComputeMultiBounceCascade(VoxelCascade& c, GLuint globalSDF, int bounceIndex);
    void GenerateAnisotropicMipmapsCascade(VoxelCascade& c);
    void SwapRadianceBuffersCascade(VoxelCascade& c);
};
