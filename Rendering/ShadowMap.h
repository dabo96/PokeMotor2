#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

class Shader;
class Camera;

class ShadowMap {
public:
    static constexpr int NUM_CASCADES = 3;
    static constexpr int SHADOW_RES = 2048;

    ShadowMap() = default;
    ~ShadowMap();

    void Init();
    void CalculateCascades(Camera& camera, const glm::vec3& lightDir,
                           float nearPlane, float farPlane);

    void BindCascade(int cascade);
    void Unbind(int viewportW, int viewportH);

    unsigned int GetShadowMap(int cascade) const { return mDepthTextures[cascade]; }
    const glm::mat4& GetLightSpaceMatrix(int cascade) const { return mLightSpaceMatrices[cascade]; }
    float GetCascadeSplit(int cascade) const { return mCascadeSplits[cascade]; }
    Shader* GetShader() const { return mDepthShader; }

private:
    unsigned int mFBOs[NUM_CASCADES] = {};
    unsigned int mDepthTextures[NUM_CASCADES] = {};
    glm::mat4 mLightSpaceMatrices[NUM_CASCADES] = {};
    float mCascadeSplits[NUM_CASCADES] = {};

    Shader* mDepthShader = nullptr;

    void Cleanup();
};
