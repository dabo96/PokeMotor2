#include "SDFRayTracer.h"
#include "Shader.h"
#include "../Core/ECS/CommonComponents.h"
#include "../Core/Scene/Scene.h"
#include <iostream>
#include <vector>
#include <glm/gtc/matrix_transform.hpp>

void SDFRayTracer::Init(int screenWidth, int screenHeight, int sdfResolution) {
    mScreenWidth = screenWidth;
    mScreenHeight = screenHeight;
    mSDFResolution = sdfResolution;

    // Create global SDF 3D texture (R16F)
    glCreateTextures(GL_TEXTURE_3D, 1, &mGlobalSDF);
    glTextureStorage3D(mGlobalSDF, 1, GL_R16F,
                       mSDFResolution, mSDFResolution, mSDFResolution);
    glTextureParameteri(mGlobalSDF, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(mGlobalSDF, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(mGlobalSDF, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(mGlobalSDF, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(mGlobalSDF, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    // Initialize SDF to large positive distance ("no geometry anywhere").
    // Default 0.0 would be interpreted as "surface everywhere", producing
    // shadow=0 and AO=0 for all pixels, making the scene completely black.
    float maxDist = mGridMax.x - mGridMin.x;
    glClearTexImage(mGlobalSDF, 0, GL_RED, GL_FLOAT, &maxDist);

    // Create screen-space output texture
    CreateOutputTexture();

    // Load shaders
    mComposeShader = new Shader("Shaders/sdf_compose_global.comp");
    mRayTraceShader = new Shader("Shaders/sdf_raytrace.comp");

    std::cout << "SDFRayTracer: Initialized (" << mSDFResolution << "^3 global SDF, "
              << mScreenWidth << "x" << mScreenHeight << " output)" << std::endl;
}

void SDFRayTracer::CreateOutputTexture() {
    if (mOutputTexture) glDeleteTextures(1, &mOutputTexture);

    glCreateTextures(GL_TEXTURE_2D, 1, &mOutputTexture);
    glTextureStorage2D(mOutputTexture, 1, GL_RG16F,
                       mScreenWidth, mScreenHeight);
    glTextureParameteri(mOutputTexture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(mOutputTexture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(mOutputTexture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(mOutputTexture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void SDFRayTracer::Resize(int screenWidth, int screenHeight) {
    if (screenWidth == mScreenWidth && screenHeight == mScreenHeight) return;
    mScreenWidth = screenWidth;
    mScreenHeight = screenHeight;
    CreateOutputTexture();
}

void SDFRayTracer::ComposeGlobalSDF(scene::Scene& scene,
                                     const glm::vec3& gridMin,
                                     const glm::vec3& gridMax) {
    mGridMin = gridMin;
    mGridMax = gridMax;

    // Clear SDF to large positive distance before composing.
    // Without this, if no entities have SDFComponent the SDF stays at 0
    // (surface everywhere), causing shadow=0 and AO=0 for all pixels.
    float maxDist = mGridMax.x - mGridMin.x;
    glClearTexImage(mGlobalSDF, 0, GL_RED, GL_FLOAT, &maxDist);

    mComposeShader->Use();

    // Bind global SDF as image for read/write
    glBindImageTexture(0, mGlobalSDF, 0, GL_TRUE, 0, GL_READ_WRITE, GL_R16F);

    mComposeShader->SetVec3("uGridMin", mGridMin);
    mComposeShader->SetVec3("uGridMax", mGridMax);
    mComposeShader->SetInt("uResolution", mSDFResolution);

    int groups = (mSDFResolution + 3) / 4;
    int passIndex = 0;

    auto& registry = scene.GetRegistry();
    for (auto [entity, transform, render, sdf] :
         registry.GetView<ecs::TransformComponent, ecs::RenderComponent, ecs::SDFComponent>()) {

        if (!sdf.generated || sdf.sdfTexture == 0) continue;

        // Compute world-to-local transform (inverse of model matrix)
        glm::mat4 modelMatrix = transform.GetMatrix();
        glm::mat4 worldToLocal = glm::inverse(modelMatrix);

        // Bind mesh SDF texture
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_3D, sdf.sdfTexture);
        mComposeShader->SetInt("uMeshSDF", 0);

        mComposeShader->SetVec3("uMeshAABBMin", sdf.aabbMin);
        mComposeShader->SetVec3("uMeshAABBMax", sdf.aabbMax);
        mComposeShader->SetMat4("uWorldToLocal", worldToLocal);
        mComposeShader->SetInt("uPassIndex", passIndex);

        glDispatchCompute(groups, groups, groups);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        passIndex++;
    }

    mHasSDFData = (passIndex > 0);
}

void SDFRayTracer::Trace(unsigned int gPosition, unsigned int gNormal,
                          const glm::vec3& lightDir, int screenWidth, int screenHeight) {
    mRayTraceShader->Use();

    // Bind output image
    glBindImageTexture(0, mOutputTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

    // Bind GBuffer inputs
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gPosition);
    mRayTraceShader->SetInt("gPosition", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gNormal);
    mRayTraceShader->SetInt("gNormal", 1);

    // Bind global SDF
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_3D, mGlobalSDF);
    mRayTraceShader->SetInt("uGlobalSDF", 2);

    mRayTraceShader->SetVec3("uGridMin", mGridMin);
    mRayTraceShader->SetVec3("uGridMax", mGridMax);
    mRayTraceShader->SetInt("uSDFResolution", mSDFResolution);
    mRayTraceShader->SetVec3("uLightDir", glm::normalize(-lightDir)); // direction TO light
    mRayTraceShader->SetInt("uWidth", screenWidth);
    mRayTraceShader->SetInt("uHeight", screenHeight);

    int groupsX = (screenWidth + 15) / 16;
    int groupsY = (screenHeight + 15) / 16;
    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

void SDFRayTracer::Cleanup() {
    if (mGlobalSDF) glDeleteTextures(1, &mGlobalSDF);
    if (mOutputTexture) glDeleteTextures(1, &mOutputTexture);
    mGlobalSDF = mOutputTexture = 0;

    delete mComposeShader;
    delete mRayTraceShader;
    mComposeShader = mRayTraceShader = nullptr;
}
