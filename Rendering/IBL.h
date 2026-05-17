#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>

class Shader;

class IBL {
public:
    IBL() = default;
    ~IBL();

    // Load HDR environment map and generate IBL textures
    void Init(const std::string& hdrPath);

    // Generate IBL from an already loaded HDR equirectangular texture
    void GenerateFromEquirectangular(unsigned int hdrTexture);

    unsigned int GetEnvironmentMap() const { return mEnvCubemap; }
    unsigned int GetIrradianceMap() const { return mIrradianceMap; }
    unsigned int GetPrefilterMap() const { return mPrefilterMap; }
    unsigned int GetBRDFLUTTexture() const { return mBrdfLUT; }

    void DrawSkybox(const glm::mat4& view, const glm::mat4& projection, const glm::vec3& skyTint = glm::vec3(1.0f));

private:
    unsigned int mEnvCubemap = 0;
    unsigned int mIrradianceMap = 0;
    unsigned int mPrefilterMap = 0;
    unsigned int mBrdfLUT = 0;
    unsigned int mCaptureFBO = 0;
    unsigned int mCaptureRBO = 0;
    unsigned int mSkyboxVAO = 0;
    unsigned int mSkyboxVBO = 0;

    Shader* mEquirectToCubemapShader = nullptr;
    Shader* mIrradianceShader = nullptr;
    Shader* mPrefilterShader = nullptr;
    Shader* mBrdfShader = nullptr;
    Shader* mSkyboxShader = nullptr;

    void SetupCubeVAO();
    void Cleanup();
};
