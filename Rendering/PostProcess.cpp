#include "PostProcess.h"
#include "Shader.h"
#include <iostream>

PostProcess::~PostProcess() {
    Cleanup();
}

void PostProcess::Init(int width, int height) {
    mWidth = width;
    mHeight = height;
    SetupQuad();
    CreateVolumetricBuffers();

    mVolumetricShader = new Shader("Shaders/screen_quad.vert", "Shaders/volumetric_fog.frag");
    mBloomBrightShader = new Shader("Shaders/screen_quad.vert", "Shaders/bloom_bright.frag");
    mBloomBlurShader = new Shader("Shaders/screen_quad.vert", "Shaders/bloom_blur.frag");
    mDoFShader = new Shader("Shaders/screen_quad.vert", "Shaders/dof.frag");
    mTAAShader = new Shader("Shaders/screen_quad.vert", "Shaders/taa.frag");
    mMotionBlurShader = new Shader("Shaders/screen_quad.vert", "Shaders/motion_blur.frag");
    CreateBloomBuffers();
    CreateDoFBuffers();
    CreateTAABuffers();
    CreateMotionBlurBuffers();
}

void PostProcess::Resize(int width, int height) {
    if (width == mWidth && height == mHeight) return;

    int oldW = mWidth, oldH = mHeight;
    mWidth = width;
    mHeight = height;

    // Recreate FBOs (non-TAA)
    if (mVolumetricFBO) { glDeleteFramebuffers(1, &mVolumetricFBO); glDeleteTextures(1, &mVolumetricTexture); }
    if (mBloomBrightFBO) { glDeleteFramebuffers(1, &mBloomBrightFBO); glDeleteTextures(1, &mBloomBrightTexture); }
    if (mBloomPingFBO) { glDeleteFramebuffers(1, &mBloomPingFBO); glDeleteTextures(1, &mBloomPingTexture); }
    if (mBloomPongFBO) { glDeleteFramebuffers(1, &mBloomPongFBO); glDeleteTextures(1, &mBloomPongTexture); }
    if (mDoFFBO) { glDeleteFramebuffers(1, &mDoFFBO); glDeleteTextures(1, &mDoFTexture); }
    if (mMotionBlurFBO) { glDeleteFramebuffers(1, &mMotionBlurFBO); glDeleteTextures(1, &mMotionBlurTexture); }

    // Preserve TAA history: save old FBOs before creating new ones
    unsigned int oldTAAFBOs[2] = { mTAAFBOs[0], mTAAFBOs[1] };
    unsigned int oldTAATextures[2] = { mTAATextures[0], mTAATextures[1] };
    bool hadHistory = mTAAHistoryValid;
    mTAAFBOs[0] = mTAAFBOs[1] = 0;
    mTAATextures[0] = mTAATextures[1] = 0;

    CreateVolumetricBuffers();
    CreateBloomBuffers();
    CreateDoFBuffers();
    CreateTAABuffers();
    CreateMotionBlurBuffers();

    // Blit old TAA history into new buffers (scaled) to preserve temporal stability
    if (hadHistory && oldTAAFBOs[0] && oldTAAFBOs[1] && oldW > 0 && oldH > 0) {
        for (int i = 0; i < 2; i++) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, oldTAAFBOs[i]);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, mTAAFBOs[i]);
            glBlitFramebuffer(0, 0, oldW, oldH,
                              0, 0, mWidth, mHeight,
                              GL_COLOR_BUFFER_BIT, GL_LINEAR);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        mTAAHistoryValid = true;
    }

    // Clean up old TAA buffers
    for (int i = 0; i < 2; i++) {
        if (oldTAAFBOs[i]) { glDeleteFramebuffers(1, &oldTAAFBOs[i]); glDeleteTextures(1, &oldTAATextures[i]); }
    }
}

void PostProcess::SetupQuad() {
    float quadVertices[] = {
        -1.0f,  1.0f, 0.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
    };
    glGenVertexArrays(1, &mQuadVAO);
    glGenBuffers(1, &mQuadVBO);
    glBindVertexArray(mQuadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, mQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glBindVertexArray(0);
}

// Helper: DSA FBO + texture creation
static void CreateDSAFBOTex(GLuint& fbo, GLuint& tex, GLenum format, int w, int h,
                             GLenum filter = GL_LINEAR) {
    glCreateTextures(GL_TEXTURE_2D, 1, &tex);
    glTextureStorage2D(tex, 1, format, w, h);
    glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, filter);
    glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, filter);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glCreateFramebuffers(1, &fbo);
    glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, tex, 0);
}

void PostProcess::CreateVolumetricBuffers() {
    CreateDSAFBOTex(mVolumetricFBO, mVolumetricTexture, GL_RGBA16F, mWidth / 2, mHeight / 2);
}

void PostProcess::RenderQuad() {
    glBindVertexArray(mQuadVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
}

void PostProcess::RenderVolumetricFog(unsigned int depthTexture, const glm::mat4& invViewProj,
                                       const glm::vec3& camPos, const glm::vec3& lightDir,
                                       const glm::vec3& lightColor, float fogDensity,
                                       unsigned int voxelRadiance,
                                       const glm::vec3& voxelGridMin,
                                       const glm::vec3& voxelGridMax,
                                       float giFogIntensity,
                                       unsigned int shadowMap,
                                       const glm::mat4& lightSpaceMatrix,
                                       float fogNoiseScale,
                                       float fogNoiseStrength,
                                       float currentTime) {
    glBindFramebuffer(GL_FRAMEBUFFER, mVolumetricFBO);
    glViewport(0, 0, mWidth / 2, mHeight / 2);
    glClear(GL_COLOR_BUFFER_BIT);

    mVolumetricShader->Use();
    mVolumetricShader->SetInt("depthTexture", 0);
    mVolumetricShader->SetMat4("invViewProj", invViewProj);
    mVolumetricShader->SetVec3("cameraPos", camPos);
    mVolumetricShader->SetVec3("lightDir", glm::normalize(lightDir));
    mVolumetricShader->SetVec3("lightColor", lightColor);
    mVolumetricShader->SetFloat("fogDensity", fogDensity);
    mVolumetricShader->SetFloat("fogHeight", 20.0f);
    mVolumetricShader->SetFloat("godRayIntensity", mGodRayIntensity);
    mVolumetricShader->SetFloat("scatterAnisotropy", mScatterAnisotropy);
    mVolumetricShader->SetInt("numSteps", 32);

    bool giActive = (voxelRadiance != 0);
    mVolumetricShader->SetBool("giEnabled", giActive);
    if (giActive) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, voxelRadiance);
        mVolumetricShader->SetInt("voxelRadiance", 1);
        mVolumetricShader->SetVec3("voxelGridMin", voxelGridMin);
        mVolumetricShader->SetVec3("voxelGridMax", voxelGridMax);
        mVolumetricShader->SetFloat("giFogIntensity", giFogIntensity);
    }

    // Shadow attenuation (cascade-0). The shader gates god ray contribution
    // by shadowmap visibility per step so fog only scatters sunlight where
    // sunlight actually reaches.
    bool shadowsActive = (shadowMap != 0);
    mVolumetricShader->SetBool("shadowsEnabled", shadowsActive);
    if (shadowsActive) {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, shadowMap);
        mVolumetricShader->SetInt("shadowMap", 2);
        mVolumetricShader->SetMat4("lightSpaceMatrix", lightSpaceMatrix);
    }

    // Perlin density modulation parameters.
    mVolumetricShader->SetFloat("fogNoiseScale", fogNoiseScale);
    mVolumetricShader->SetFloat("fogNoiseStrength", fogNoiseStrength);
    mVolumetricShader->SetFloat("uTime", currentTime);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    RenderQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcess::CreateBloomBuffers() {
    int halfW = mWidth / 2, halfH = mHeight / 2;
    CreateDSAFBOTex(mBloomBrightFBO, mBloomBrightTexture, GL_RGBA16F, halfW, halfH);
    CreateDSAFBOTex(mBloomPingFBO, mBloomPingTexture, GL_RGBA16F, halfW, halfH);
    CreateDSAFBOTex(mBloomPongFBO, mBloomPongTexture, GL_RGBA16F, halfW, halfH);
}

void PostProcess::RenderBloom(unsigned int hdrTexture, float threshold, int iterations) {
    int halfW = mWidth / 2, halfH = mHeight / 2;

    // 1. Brightness extraction (downsample + threshold)
    glBindFramebuffer(GL_FRAMEBUFFER, mBloomBrightFBO);
    glViewport(0, 0, halfW, halfH);
    glClear(GL_COLOR_BUFFER_BIT);
    mBloomBrightShader->Use();
    mBloomBrightShader->SetInt("hdrScene", 0);
    mBloomBrightShader->SetFloat("threshold", threshold);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTexture);
    RenderQuad();

    // 2. Ping-pong Gaussian blur
    mBloomBlurShader->Use();
    mBloomBlurShader->SetInt("image", 0);

    bool firstIteration = true;
    for (int i = 0; i < iterations; i++) {
        // Horizontal pass -> write to ping
        glBindFramebuffer(GL_FRAMEBUFFER, mBloomPingFBO);
        glClear(GL_COLOR_BUFFER_BIT);
        mBloomBlurShader->SetBool("horizontal", true);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, firstIteration ? mBloomBrightTexture : mBloomPongTexture);
        RenderQuad();

        // Vertical pass -> write to pong
        glBindFramebuffer(GL_FRAMEBUFFER, mBloomPongFBO);
        glClear(GL_COLOR_BUFFER_BIT);
        mBloomBlurShader->SetBool("horizontal", false);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, mBloomPingTexture);
        RenderQuad();

        firstIteration = false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, mWidth, mHeight);
}

void PostProcess::CreateDoFBuffers() {
    CreateDSAFBOTex(mDoFFBO, mDoFTexture, GL_RGBA16F, mWidth, mHeight);
}

void PostProcess::RenderDoF(unsigned int sceneTexture, unsigned int depthTexture,
                             float focusDistance, float focusRange, float maxBlurRadius,
                             float nearPlane, float farPlane) {
    glBindFramebuffer(GL_FRAMEBUFFER, mDoFFBO);
    glViewport(0, 0, mWidth, mHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    mDoFShader->Use();
    mDoFShader->SetInt("sceneTexture", 0);
    mDoFShader->SetInt("depthTexture", 1);
    mDoFShader->SetFloat("focusDistance", focusDistance);
    mDoFShader->SetFloat("focusRange", focusRange);
    mDoFShader->SetFloat("maxBlurRadius", maxBlurRadius);
    mDoFShader->SetFloat("nearPlane", nearPlane);
    mDoFShader->SetFloat("farPlane", farPlane);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    RenderQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcess::CreateTAABuffers() {
    for (int i = 0; i < 2; i++) {
        CreateDSAFBOTex(mTAAFBOs[i], mTAATextures[i], GL_RGBA16F, mWidth, mHeight);
    }
}

void PostProcess::RenderTAA(unsigned int currentColor, unsigned int motionTexture) {
    // Write to current TAA buffer
    glBindFramebuffer(GL_FRAMEBUFFER, mTAAFBOs[mTAACurrent]);
    glViewport(0, 0, mWidth, mHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    mTAAShader->Use();
    mTAAShader->SetInt("currentColor", 0);
    mTAAShader->SetInt("historyColor", 1);
    mTAAShader->SetInt("motionTexture", 2);
    mTAAShader->SetVec2("texelSize", glm::vec2(1.0f / mWidth, 1.0f / mHeight));
    mTAAShader->SetBool("historyValid", mTAAHistoryValid);
    mTAAShader->SetFloat("sharpenStrength", mTAASharpenStrength);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, currentColor);
    glActiveTexture(GL_TEXTURE1);
    // History is the OTHER buffer (ping-pong)
    glBindTexture(GL_TEXTURE_2D, mTAATextures[1 - mTAACurrent]);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, motionTexture);
    RenderQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    mTAAHistoryValid = true;
}

void PostProcess::CreateMotionBlurBuffers() {
    CreateDSAFBOTex(mMotionBlurFBO, mMotionBlurTexture, GL_RGBA16F, mWidth, mHeight);
}

void PostProcess::RenderMotionBlur(unsigned int sceneTexture, unsigned int motionTexture,
                                    float blurScale, int numSamples) {
    glBindFramebuffer(GL_FRAMEBUFFER, mMotionBlurFBO);
    glViewport(0, 0, mWidth, mHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    mMotionBlurShader->Use();
    mMotionBlurShader->SetInt("sceneTexture", 0);
    mMotionBlurShader->SetInt("motionTexture", 1);
    mMotionBlurShader->SetFloat("blurScale", blurScale);
    mMotionBlurShader->SetInt("numSamples", numSamples);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, sceneTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, motionTexture);
    RenderQuad();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void PostProcess::Cleanup() {
    if (mVolumetricFBO) { glDeleteFramebuffers(1, &mVolumetricFBO); glDeleteTextures(1, &mVolumetricTexture); }
    if (mBloomBrightFBO) { glDeleteFramebuffers(1, &mBloomBrightFBO); glDeleteTextures(1, &mBloomBrightTexture); }
    if (mBloomPingFBO) { glDeleteFramebuffers(1, &mBloomPingFBO); glDeleteTextures(1, &mBloomPingTexture); }
    if (mBloomPongFBO) { glDeleteFramebuffers(1, &mBloomPongFBO); glDeleteTextures(1, &mBloomPongTexture); }
    if (mDoFFBO) { glDeleteFramebuffers(1, &mDoFFBO); glDeleteTextures(1, &mDoFTexture); }
    if (mMotionBlurFBO) { glDeleteFramebuffers(1, &mMotionBlurFBO); glDeleteTextures(1, &mMotionBlurTexture); }
    for (int i = 0; i < 2; i++) {
        if (mTAAFBOs[i]) { glDeleteFramebuffers(1, &mTAAFBOs[i]); glDeleteTextures(1, &mTAATextures[i]); }
    }
    if (mQuadVAO) { glDeleteVertexArrays(1, &mQuadVAO); glDeleteBuffers(1, &mQuadVBO); }
    delete mVolumetricShader;
    delete mBloomBrightShader;
    delete mBloomBlurShader;
    delete mDoFShader;
    delete mTAAShader;
    delete mMotionBlurShader;
}
