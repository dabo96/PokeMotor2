#include "VoxelGI.h"
#include "Shader.h"
#include <iostream>
#include <cmath>

// ---- Per-cascade texture management ----

void VoxelGI::InitCascade(VoxelCascade& c, int resolution, float halfExtent, const glm::vec3& center) {
    c.resolution = resolution;
    c.halfExtent = halfExtent;
    c.gridMin = center - glm::vec3(halfExtent);
    c.gridMax = center + glm::vec3(halfExtent);
    c.mipLevels = static_cast<int>(std::floor(std::log2(static_cast<float>(resolution)))) + 1;

    // Albedo: RGBA8, no mipmaps (written by voxelization)
    glCreateTextures(GL_TEXTURE_3D, 1, &c.albedo);
    glTextureStorage3D(c.albedo, 1, GL_RGBA8, resolution, resolution, resolution);
    glTextureParameteri(c.albedo, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.albedo, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.albedo, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.albedo, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(c.albedo, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Normal: RGBA8, no mipmaps
    glCreateTextures(GL_TEXTURE_3D, 1, &c.normal);
    glTextureStorage3D(c.normal, 1, GL_RGBA8, resolution, resolution, resolution);
    glTextureParameteri(c.normal, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.normal, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.normal, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.normal, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(c.normal, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Opacity: R8, mipmapped
    glCreateTextures(GL_TEXTURE_3D, 1, &c.opacity);
    glTextureStorage3D(c.opacity, c.mipLevels, GL_R8, resolution, resolution, resolution);
    glTextureParameteri(c.opacity, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.opacity, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.opacity, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.opacity, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(c.opacity, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Albedo accumulators (R32UI): RG-packed sums + BC-packed (B sum + count)
    glCreateTextures(GL_TEXTURE_3D, 1, &c.accumAlbedoRG);
    glTextureStorage3D(c.accumAlbedoRG, 1, GL_R32UI, resolution, resolution, resolution);
    glTextureParameteri(c.accumAlbedoRG, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoRG, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoRG, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoRG, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(c.accumAlbedoRG, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glCreateTextures(GL_TEXTURE_3D, 1, &c.accumAlbedoBC);
    glTextureStorage3D(c.accumAlbedoBC, 1, GL_R32UI, resolution, resolution, resolution);
    glTextureParameteri(c.accumAlbedoBC, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoBC, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoBC, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumAlbedoBC, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(c.accumAlbedoBC, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glCreateTextures(GL_TEXTURE_3D, 1, &c.accumNormal);
    glTextureStorage3D(c.accumNormal, 1, GL_R32UI, resolution, resolution, resolution);
    glTextureParameteri(c.accumNormal, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumNormal, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumNormal, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumNormal, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(c.accumNormal, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glCreateTextures(GL_TEXTURE_3D, 1, &c.accumEmissive);
    glTextureStorage3D(c.accumEmissive, 1, GL_R32UI, resolution, resolution, resolution);
    glTextureParameteri(c.accumEmissive, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumEmissive, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumEmissive, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.accumEmissive, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(c.accumEmissive, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    // Resolved emissive (RGBA8)
    glCreateTextures(GL_TEXTURE_3D, 1, &c.emissive);
    glTextureStorage3D(c.emissive, 1, GL_RGBA8, resolution, resolution, resolution);
    glTextureParameteri(c.emissive, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.emissive, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.emissive, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(c.emissive, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(c.emissive, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Anisotropic radiance: 6 faces × 2 sets (current + prev) = 12 textures
    for (int i = 0; i < 6; i++) {
        glCreateTextures(GL_TEXTURE_3D, 1, &c.radiance[i]);
        glTextureStorage3D(c.radiance[i], c.mipLevels, GL_R11F_G11F_B10F, resolution, resolution, resolution);
        glTextureParameteri(c.radiance[i], GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiance[i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiance[i], GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiance[i], GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(c.radiance[i], GL_TEXTURE_MAG_FILTER, GL_LINEAR);

        glCreateTextures(GL_TEXTURE_3D, 1, &c.radiancePrev[i]);
        glTextureStorage3D(c.radiancePrev[i], c.mipLevels, GL_R11F_G11F_B10F, resolution, resolution, resolution);
        glTextureParameteri(c.radiancePrev[i], GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiancePrev[i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiancePrev[i], GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glTextureParameteri(c.radiancePrev[i], GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(c.radiancePrev[i], GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
}

void VoxelGI::CleanupCascade(VoxelCascade& c) {
    glDeleteTextures(1, &c.albedo);
    glDeleteTextures(1, &c.normal);
    glDeleteTextures(1, &c.opacity);
    glDeleteTextures(1, &c.accumAlbedoRG);
    glDeleteTextures(1, &c.accumAlbedoBC);
    glDeleteTextures(1, &c.accumNormal);
    glDeleteTextures(1, &c.accumEmissive);
    glDeleteTextures(1, &c.emissive);
    c.albedo = c.normal = c.opacity = c.accumAlbedoRG = c.accumAlbedoBC = c.accumNormal = c.accumEmissive = c.emissive = 0;
    for (int i = 0; i < 6; i++) {
        glDeleteTextures(1, &c.radiance[i]);
        glDeleteTextures(1, &c.radiancePrev[i]);
        c.radiance[i] = c.radiancePrev[i] = 0;
    }
}

void VoxelGI::ClearCascade(VoxelCascade& c) {
    GLubyte zeroU8[4] = {0, 0, 0, 0};
    GLubyte zeroR8 = 0;
    float zeroRGB[3] = {0.0f, 0.0f, 0.0f};
    GLuint zeroUI = 0;

    glClearTexImage(c.albedo, 0, GL_RGBA, GL_UNSIGNED_BYTE, zeroU8);
    glClearTexImage(c.normal, 0, GL_RGBA, GL_UNSIGNED_BYTE, zeroU8);
    glClearTexImage(c.opacity, 0, GL_RED, GL_UNSIGNED_BYTE, &zeroR8);

    // Clear atomic accumulators
    glClearTexImage(c.accumAlbedoRG, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroUI);
    glClearTexImage(c.accumAlbedoBC, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroUI);
    glClearTexImage(c.accumNormal, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroUI);
    glClearTexImage(c.accumEmissive, 0, GL_RED_INTEGER, GL_UNSIGNED_INT, &zeroUI);
    glClearTexImage(c.emissive, 0, GL_RGBA, GL_UNSIGNED_BYTE, zeroU8);

    for (int i = 0; i < 6; i++) {
        for (int mip = 0; mip < c.mipLevels; mip++) {
            glClearTexImage(c.radiance[i], mip, GL_RGB, GL_FLOAT, zeroRGB);
        }
    }
}

// ---- Public interface ----

void VoxelGI::Init(int resolution) {
    mNearResolution = resolution;

    // Near cascade: primary high-res grid
    InitCascade(mCascades[0], mNearResolution, mNearHalfExtent, glm::vec3(0.0f));

    // Far cascade: lower-res grid covering 4× the area (created always, used only when clipmap enabled)
    InitCascade(mCascades[1], mFarResolution, mFarHalfExtent, glm::vec3(0.0f));

    // Load shaders
    mVoxelizeShader = new Shader("Shaders/voxelize.vert", "Shaders/voxelize.frag", "Shaders/voxelize.geom");
    mLightInjectAnisoShader = new Shader("Shaders/voxel_light_inject_aniso.comp");
    mAnisoMipmapShader = new Shader("Shaders/voxel_aniso_mipmap.comp");
    mBounceShader = new Shader("Shaders/voxel_bounce.comp");
    mVoxelResolveShader = new Shader("Shaders/voxel_resolve.comp");

    std::cout << "VoxelGI: Initialized near cascade (" << mNearResolution << "^3, +-"
              << mNearHalfExtent << " units)" << std::endl;
    std::cout << "VoxelGI: Initialized far cascade (" << mFarResolution << "^3, +-"
              << mFarHalfExtent << " units)" << std::endl;
}

void VoxelGI::Clear(int cascade) {
    if (cascade < 0) {
        // Clear all active cascades
        ClearCascade(mCascades[0]);
        if (mClipmapEnabled) ClearCascade(mCascades[1]);
    } else if (cascade < MAX_CASCADES) {
        ClearCascade(mCascades[cascade]);
    }
}

void VoxelGI::BindForVoxelization(int cascade) {
    VoxelCascade& c = mCascades[cascade];

    // Bind R32UI accumulation textures for atomic voxelization.
    // Albedo uses 2 packed textures (RG sums + BC sums) for race-free averaging.
    glBindImageTexture(0, c.accumAlbedoRG, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R32UI);
    glBindImageTexture(1, c.accumAlbedoBC, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R32UI);
    glBindImageTexture(2, c.accumNormal,   0, GL_TRUE, 0, GL_READ_WRITE, GL_R32UI);
    glBindImageTexture(3, c.accumEmissive, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R32UI);

    mVoxelizeShader->SetVec3("uVoxelGridMin", c.gridMin);
    mVoxelizeShader->SetVec3("uVoxelGridMax", c.gridMax);
    mVoxelizeShader->SetInt("uVoxelResolution", c.resolution);
}

void VoxelGI::ResolveVoxelization(int cascade) {
    if (cascade >= 0 && cascade < MAX_CASCADES) {
        ResolveVoxelizationCascade(mCascades[cascade]);
    }
}

void VoxelGI::ResolveVoxelizationCascade(VoxelCascade& c) {
    mVoxelResolveShader->Use();

    glBindImageTexture(0, c.accumAlbedoRG, 0, GL_TRUE, 0, GL_READ_ONLY,  GL_R32UI);
    glBindImageTexture(1, c.accumAlbedoBC, 0, GL_TRUE, 0, GL_READ_ONLY,  GL_R32UI);
    glBindImageTexture(2, c.accumNormal,   0, GL_TRUE, 0, GL_READ_ONLY,  GL_R32UI);
    glBindImageTexture(3, c.accumEmissive, 0, GL_TRUE, 0, GL_READ_ONLY,  GL_R32UI);
    glBindImageTexture(4, c.albedo,        0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA8);
    glBindImageTexture(5, c.normal,        0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA8);
    glBindImageTexture(6, c.emissive,      0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA8);

    mVoxelResolveShader->SetInt("uResolution", c.resolution);

    int groups = (c.resolution + 3) / 4;
    glDispatchCompute(groups, groups, groups);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

int VoxelGI::UpdateCenter(const glm::vec3& cameraPos) {
    int movedMask = 0;

    // Near cascade: snap to voxel boundaries, move when camera drifts > 1 voxel
    {
        VoxelCascade& c = mCascades[0];
        float voxelSize = (2.0f * mNearHalfExtent) / float(mNearResolution);
        glm::vec3 delta = cameraPos - mLastCenter[0];

        // Hysteresis: only re-center if moved more than 2 voxels
        if (std::abs(delta.x) > voxelSize * 2.0f ||
            std::abs(delta.y) > voxelSize * 2.0f ||
            std::abs(delta.z) > voxelSize * 2.0f) {
            // Snap to voxel grid
            glm::vec3 snapped;
            snapped.x = std::floor(cameraPos.x / voxelSize) * voxelSize;
            snapped.y = std::floor(cameraPos.y / voxelSize) * voxelSize;
            snapped.z = std::floor(cameraPos.z / voxelSize) * voxelSize;

            c.gridMin = snapped - glm::vec3(mNearHalfExtent);
            c.gridMax = snapped + glm::vec3(mNearHalfExtent);
            mLastCenter[0] = snapped;
            movedMask |= 1;
        }
    }

    // Far cascade
    if (mClipmapEnabled) {
        VoxelCascade& c = mCascades[1];
        float voxelSize = (2.0f * mFarHalfExtent) / float(mFarResolution);
        glm::vec3 delta = cameraPos - mLastCenter[1];

        // Larger hysteresis for far cascade (less frequent updates)
        if (std::abs(delta.x) > voxelSize * 4.0f ||
            std::abs(delta.y) > voxelSize * 4.0f ||
            std::abs(delta.z) > voxelSize * 4.0f) {
            glm::vec3 snapped;
            snapped.x = std::floor(cameraPos.x / voxelSize) * voxelSize;
            snapped.y = std::floor(cameraPos.y / voxelSize) * voxelSize;
            snapped.z = std::floor(cameraPos.z / voxelSize) * voxelSize;

            c.gridMin = snapped - glm::vec3(mFarHalfExtent);
            c.gridMax = snapped + glm::vec3(mFarHalfExtent);
            mLastCenter[1] = snapped;
            movedMask |= 2;
        }
    }

    return movedMask;
}

// ---- Light injection (per cascade) ----

void VoxelGI::InjectLightAnisoCascade(VoxelCascade& c,
                                       const glm::vec3& lightDir, const glm::vec3& lightColor,
                                       float lightIntensity, const glm::vec3& ambientColor,
                                       GLuint shadowMap0, GLuint shadowMap1, GLuint shadowMap2,
                                       const glm::mat4 lightSpaceMatrices[3],
                                       const float cascadeSplits[3],
                                       const glm::mat4& viewMatrix,
                                       const std::vector<VoxelPointLight>& pointLights,
                                       const std::vector<VoxelSpotLight>& spotLights,
                                       GLuint globalSDF) {
    mLightInjectAnisoShader->Use();

    // Bind voxelization inputs as samplers (readonly — saves image units)
    glBindTextureUnit(4, c.albedo);
    glBindTextureUnit(5, c.normal);
    glBindTextureUnit(6, c.emissive);
    mLightInjectAnisoShader->SetInt("uVoxelAlbedo", 4);
    mLightInjectAnisoShader->SetInt("uVoxelNormal", 5);
    mLightInjectAnisoShader->SetInt("uVoxelEmissive", 6);
    mLightInjectAnisoShader->SetFloat("uEmissiveIntensity", 5.0f);

    // Bind 6 radiance faces as writable images (units 0-5)
    for (int i = 0; i < 6; i++) {
        glBindImageTexture(i, c.radiance[i], 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_R11F_G11F_B10F);
    }

    // Opacity output (image unit 6)
    glBindImageTexture(6, c.opacity, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_R8);

    // Shadow maps as samplers
    glBindTextureUnit(0, shadowMap0);
    glBindTextureUnit(1, shadowMap1);
    glBindTextureUnit(2, shadowMap2);
    mLightInjectAnisoShader->SetInt("uShadowMap0", 0);
    mLightInjectAnisoShader->SetInt("uShadowMap1", 1);
    mLightInjectAnisoShader->SetInt("uShadowMap2", 2);

    // Directional light
    mLightInjectAnisoShader->SetVec3("uLightDir", glm::normalize(-lightDir));
    mLightInjectAnisoShader->SetVec3("uLightColor", lightColor);
    mLightInjectAnisoShader->SetFloat("uLightIntensity", lightIntensity);
    mLightInjectAnisoShader->SetVec3("uAmbientColor", ambientColor);
    mLightInjectAnisoShader->SetInt("uResolution", c.resolution);
    mLightInjectAnisoShader->SetVec3("uGridMin", c.gridMin);
    mLightInjectAnisoShader->SetVec3("uGridMax", c.gridMax);

    for (int i = 0; i < 3; i++) {
        mLightInjectAnisoShader->SetMat4("uLightSpaceMatrices[" + std::to_string(i) + "]", lightSpaceMatrices[i]);
        mLightInjectAnisoShader->SetFloat("uCascadeSplits[" + std::to_string(i) + "]", cascadeSplits[i]);
    }
    mLightInjectAnisoShader->SetMat4("uViewMatrix", viewMatrix);

    // Point lights
    int numPL = std::min(static_cast<int>(pointLights.size()), 32);
    mLightInjectAnisoShader->SetInt("uNumPointLights", numPL);
    for (int i = 0; i < numPL; i++) {
        std::string prefix = "uPointLights[" + std::to_string(i) + "].";
        mLightInjectAnisoShader->SetVec3(prefix + "position", pointLights[i].position);
        mLightInjectAnisoShader->SetVec3(prefix + "color", pointLights[i].color);
        mLightInjectAnisoShader->SetFloat(prefix + "intensity", pointLights[i].intensity);
    }

    // Spot lights
    int numSL = std::min(static_cast<int>(spotLights.size()), 16);
    mLightInjectAnisoShader->SetInt("uNumSpotLights", numSL);
    for (int i = 0; i < numSL; i++) {
        std::string prefix = "uSpotLights[" + std::to_string(i) + "].";
        mLightInjectAnisoShader->SetVec3(prefix + "position", spotLights[i].position);
        mLightInjectAnisoShader->SetVec3(prefix + "direction", spotLights[i].direction);
        mLightInjectAnisoShader->SetVec3(prefix + "color", spotLights[i].color);
        mLightInjectAnisoShader->SetFloat(prefix + "intensity", spotLights[i].intensity);
        mLightInjectAnisoShader->SetFloat(prefix + "cutOff", spotLights[i].cutOff);
        mLightInjectAnisoShader->SetFloat(prefix + "outerCutOff", spotLights[i].outerCutOff);
    }

    // Global SDF for point/spot light shadow tracing
    bool sdfAvailable = (globalSDF != 0);
    mLightInjectAnisoShader->SetBool("uSDFShadowEnabled", sdfAvailable);
    if (sdfAvailable) {
        glBindTextureUnit(3, globalSDF);
        mLightInjectAnisoShader->SetInt("uGlobalSDF", 3);
    }

    int groups = (c.resolution + 3) / 4;
    glDispatchCompute(groups, groups, groups);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

void VoxelGI::InjectLightAniso(const glm::vec3& lightDir, const glm::vec3& lightColor,
                                float lightIntensity, const glm::vec3& ambientColor,
                                GLuint shadowMap0, GLuint shadowMap1, GLuint shadowMap2,
                                const glm::mat4 lightSpaceMatrices[3],
                                const float cascadeSplits[3],
                                const glm::mat4& viewMatrix,
                                const std::vector<VoxelPointLight>& pointLights,
                                const std::vector<VoxelSpotLight>& spotLights,
                                GLuint globalSDF) {
    // Inject into near cascade
    InjectLightAnisoCascade(mCascades[0], lightDir, lightColor, lightIntensity, ambientColor,
                            shadowMap0, shadowMap1, shadowMap2, lightSpaceMatrices, cascadeSplits,
                            viewMatrix, pointLights, spotLights, globalSDF);

    // Inject into far cascade (if clipmap enabled)
    if (mClipmapEnabled) {
        InjectLightAnisoCascade(mCascades[1], lightDir, lightColor, lightIntensity, ambientColor,
                                shadowMap0, shadowMap1, shadowMap2, lightSpaceMatrices, cascadeSplits,
                                viewMatrix, pointLights, spotLights, globalSDF);
    }
}

// ---- Swap / Bounce / Mipmaps (per cascade) ----

void VoxelGI::SwapRadianceBuffersCascade(VoxelCascade& c) {
    for (int i = 0; i < 6; i++) {
        std::swap(c.radiance[i], c.radiancePrev[i]);
    }
}

void VoxelGI::SwapRadianceBuffers() {
    SwapRadianceBuffersCascade(mCascades[0]);
    if (mClipmapEnabled) SwapRadianceBuffersCascade(mCascades[1]);
}

void VoxelGI::ComputeMultiBounceCascade(VoxelCascade& c, GLuint globalSDF, int bounceIndex) {
    mBounceShader->Use();

    // Bind prev-frame radiance as samplers (read) — units 0-5
    for (int i = 0; i < 6; i++) {
        glBindTextureUnit(i, c.radiancePrev[i]);
        mBounceShader->SetInt("uRadiancePrev[" + std::to_string(i) + "]", i);
    }

    // Opacity as sampler (unit 6)
    glBindTextureUnit(6, c.opacity);
    mBounceShader->SetInt("uOpacity", 6);

    // Global SDF for acceleration (unit 7)
    bool sdfAvailable = (globalSDF != 0);
    mBounceShader->SetBool("uSDFEnabled", sdfAvailable);
    if (sdfAvailable) {
        glBindTextureUnit(7, globalSDF);
        mBounceShader->SetInt("uGlobalSDF", 7);
    }

    // Voxel surface normal as sampler (unit 8) — Round 3 D2:
    // defines the hemisphere for indirect bounce so the 14 cones don't
    // integrate "light from below the surface".
    glBindTextureUnit(8, c.normal);
    mBounceShader->SetInt("uVoxelNormal", 8);

    // Albedo as image (for modulation)
    glBindImageTexture(0, c.albedo, 0, GL_TRUE, 0, GL_READ_ONLY, GL_RGBA8);

    // Current-frame radiance as writable images (units 1-6)
    for (int i = 0; i < 6; i++) {
        glBindImageTexture(1 + i, c.radiance[i], 0, GL_TRUE, 0, GL_READ_WRITE, GL_R11F_G11F_B10F);
    }

    mBounceShader->SetInt("uResolution", c.resolution);
    mBounceShader->SetVec3("uGridMin", c.gridMin);
    mBounceShader->SetVec3("uGridMax", c.gridMax);
    mBounceShader->SetInt("uBounceIndex", bounceIndex);

    int groups = (c.resolution + 3) / 4;
    glDispatchCompute(groups, groups, groups);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

void VoxelGI::ComputeMultiBounce(GLuint globalSDF, int bounceIndex) {
    ComputeMultiBounceCascade(mCascades[0], globalSDF, bounceIndex);
    if (mClipmapEnabled) ComputeMultiBounceCascade(mCascades[1], globalSDF, bounceIndex);
}

void VoxelGI::GenerateAnisotropicMipmapsCascade(VoxelCascade& c) {
    mAnisoMipmapShader->Use();

    // Generate opacity mipmaps first (simple average)
    glGenerateTextureMipmap(c.opacity);

    // Custom anisotropic mipmap for each face
    for (int mip = 1; mip < c.mipLevels; mip++) {
        int dstSize = c.resolution >> mip;
        if (dstSize < 1) break;

        mAnisoMipmapShader->SetInt("uSrcMip", mip - 1);
        mAnisoMipmapShader->SetInt("uDstSize", dstSize);

        // Round 4 C1: opacity needed for front-to-back composition.
        // Same opacity texture for all 6 faces (HW-mipmapped above).
        glBindTextureUnit(1, c.opacity);
        mAnisoMipmapShader->SetInt("uOpacitySrc", 1);

        for (int face = 0; face < 6; face++) {
            glBindTextureUnit(0, c.radiance[face]);
            mAnisoMipmapShader->SetInt("uSrcTexture", 0);
            mAnisoMipmapShader->SetInt("uFaceIndex", face);

            glBindImageTexture(0, c.radiance[face], mip, GL_TRUE, 0, GL_WRITE_ONLY, GL_R11F_G11F_B10F);

            int groups = (dstSize + 3) / 4;
            glDispatchCompute(groups, groups, groups);

            // Barrier between dispatches of the same texture: the next mip level
            // of this face reads from the mip we just wrote. Without a barrier,
            // the sampler read could see stale data from the texture cache.
            glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT);
        }

        // Full barrier between mip levels to ensure all face writes are visible
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }
}

void VoxelGI::GenerateAnisotropicMipmaps() {
    GenerateAnisotropicMipmapsCascade(mCascades[0]);
    if (mClipmapEnabled) GenerateAnisotropicMipmapsCascade(mCascades[1]);
}

void VoxelGI::BindRadianceAniso(int baseUnit) {
    // Near cascade: units baseUnit..baseUnit+6
    for (int i = 0; i < 6; i++) {
        glBindTextureUnit(baseUnit + i, mCascades[0].radiance[i]);
    }
    glBindTextureUnit(baseUnit + 6, mCascades[0].opacity);

    // Far cascade: units baseUnit+7..baseUnit+13
    // ALWAYS bind valid 3D textures even when clipmap is disabled,
    // to prevent sampler3D/texture2D type mismatch that silently kills
    // the entire shader on NVIDIA drivers.
    for (int i = 0; i < 6; i++) {
        GLuint tex = mClipmapEnabled ? mCascades[1].radiance[i] : mCascades[0].radiance[i];
        glBindTextureUnit(baseUnit + 7 + i, tex);
    }
    GLuint opTex = mClipmapEnabled ? mCascades[1].opacity : mCascades[0].opacity;
    glBindTextureUnit(baseUnit + 13, opTex);
}

void VoxelGI::Cleanup() {
    CleanupCascade(mCascades[0]);
    CleanupCascade(mCascades[1]);

    delete mVoxelizeShader;
    delete mLightInjectAnisoShader;
    delete mAnisoMipmapShader;
    delete mBounceShader;
    delete mVoxelResolveShader;
    mVoxelizeShader = nullptr;
    mLightInjectAnisoShader = nullptr;
    mAnisoMipmapShader = nullptr;
    mBounceShader = nullptr;
    mVoxelResolveShader = nullptr;
}
