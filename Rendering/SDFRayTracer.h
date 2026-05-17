#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

namespace scene { class Scene; }
class Shader;

class SDFRayTracer {
public:
    void Init(int screenWidth, int screenHeight, int sdfResolution = 128);
    void Resize(int screenWidth, int screenHeight);
    void Cleanup();

    // Build global SDF from per-mesh SDFs in the scene
    void ComposeGlobalSDF(scene::Scene& scene, const glm::vec3& gridMin, const glm::vec3& gridMax);

    // Ray trace soft shadow + AO into screen-space texture (R = shadow, G = AO).
    // Directional shadow reactivated in Ronda 5 M5 after 6-axis sign vote made
    // the SDF robust enough for shadow tracing.
    void Trace(unsigned int gPosition, unsigned int gNormal,
               const glm::vec3& lightDir, int screenWidth, int screenHeight);

    // Result texture (RG16F: R = shadow, G = AO)
    unsigned int GetOutputTexture() const { return mOutputTexture; }
    unsigned int GetGlobalSDF() const { return mGlobalSDF; }

    bool IsEnabled() const { return mEnabled; }
    void SetEnabled(bool enabled) { mEnabled = enabled; }

    // Returns true only if SDF data has been composed (at least one entity with SDFComponent)
    bool HasSDFData() const { return mHasSDFData; }

private:
    bool mEnabled = false;
    bool mHasSDFData = false;  // Set by ComposeGlobalSDF when entities are found
    int mSDFResolution = 128;
    int mScreenWidth = 0, mScreenHeight = 0;

    // Global SDF (world-space, union of all mesh SDFs)
    GLuint mGlobalSDF = 0;
    glm::vec3 mGridMin{-15.0f};
    glm::vec3 mGridMax{15.0f};

    // Screen-space output
    GLuint mOutputTexture = 0;

    Shader* mComposeShader = nullptr;
    Shader* mRayTraceShader = nullptr;

    void CreateOutputTexture();
};
