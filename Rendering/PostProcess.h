#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>
#include <random>

class Shader;

class PostProcess {
public:
    PostProcess() = default;
    ~PostProcess();

    void Init(int width, int height);
    void Resize(int width, int height);

    // Volumetric Fog & God Rays
    void RenderVolumetricFog(unsigned int depthTexture, const glm::mat4& invViewProj,
                              const glm::vec3& camPos, const glm::vec3& lightDir,
                              const glm::vec3& lightColor, float fogDensity = 0.02f,
                              unsigned int voxelRadiance = 0,
                              const glm::vec3& voxelGridMin = glm::vec3(0.0f),
                              const glm::vec3& voxelGridMax = glm::vec3(0.0f),
                              float giFogIntensity = 0.5f,
                              unsigned int shadowMap = 0,
                              const glm::mat4& lightSpaceMatrix = glm::mat4(1.0f),
                              float fogNoiseScale = 0.15f,
                              float fogNoiseStrength = 0.4f,
                              float currentTime = 0.0f);
    unsigned int GetVolumetricTexture() const { return mVolumetricTexture; }

    // Bloom
    void RenderBloom(unsigned int hdrTexture, float threshold = 1.0f, int iterations = 5);
    unsigned int GetBloomTexture() const { return mBloomPongTexture; }

    // Depth of Field
    void RenderDoF(unsigned int sceneTexture, unsigned int depthTexture,
                   float focusDistance, float focusRange, float maxBlurRadius,
                   float nearPlane, float farPlane);
    unsigned int GetDoFTexture() const { return mDoFTexture; }

    // TAA (Temporal Anti-Aliasing)
    void RenderTAA(unsigned int currentColor, unsigned int motionTexture);
    unsigned int GetTAATexture() const { return mTAATextures[mTAACurrent]; }
    void SwapTAAHistory() { mTAACurrent = 1 - mTAACurrent; }
    void InvalidateTAAHistory() { mTAAHistoryValid = false; }

    // Motion Blur (multi-sample along per-pixel motion vector)
    void RenderMotionBlur(unsigned int sceneTexture, unsigned int motionTexture,
                          float blurScale, int numSamples);
    unsigned int GetMotionBlurTexture() const { return mMotionBlurTexture; }

    unsigned int GetQuadVAO() const { return mQuadVAO; }

private:
    int mWidth = 0, mHeight = 0;

    // Volumetric Fog
    unsigned int mVolumetricFBO = 0, mVolumetricTexture = 0;
    Shader* mVolumetricShader = nullptr;
    float mGodRayIntensity = 0.8f;
    float mScatterAnisotropy = 0.7f;

public:
    float GetGodRayIntensity() const { return mGodRayIntensity; }
    void SetGodRayIntensity(float v) { mGodRayIntensity = v; }
    float GetScatterAnisotropy() const { return mScatterAnisotropy; }
    void SetScatterAnisotropy(float v) { mScatterAnisotropy = v; }
private:

    // Bloom
    unsigned int mBloomBrightFBO = 0, mBloomBrightTexture = 0;
    unsigned int mBloomPingFBO = 0, mBloomPingTexture = 0;
    unsigned int mBloomPongFBO = 0, mBloomPongTexture = 0;
    Shader* mBloomBrightShader = nullptr;
    Shader* mBloomBlurShader = nullptr;

    // Depth of Field
    unsigned int mDoFFBO = 0, mDoFTexture = 0;
    Shader* mDoFShader = nullptr;

    // TAA (ping-pong: 0 = current output, 1 = history)
    unsigned int mTAAFBOs[2] = {0, 0};
    unsigned int mTAATextures[2] = {0, 0};
    int mTAACurrent = 0;
    bool mTAAHistoryValid = false;
    Shader* mTAAShader = nullptr;
    float mTAASharpenStrength = 0.0f;

    // Motion Blur
    unsigned int mMotionBlurFBO = 0, mMotionBlurTexture = 0;
    Shader* mMotionBlurShader = nullptr;

public:
    void SetTAASharpenStrength(float s) { mTAASharpenStrength = s; }
private:

    // Fullscreen quad
    unsigned int mQuadVAO = 0, mQuadVBO = 0;

    void SetupQuad();
    void CreateVolumetricBuffers();
    void CreateBloomBuffers();
    void CreateDoFBuffers();
    void CreateTAABuffers();
    void CreateMotionBlurBuffers();
    void RenderQuad();
    void Cleanup();
};
