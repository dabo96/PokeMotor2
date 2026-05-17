#include "ShadowMap.h"
#include "Shader.h"
#include "../Core/Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <algorithm>

ShadowMap::~ShadowMap() {
    Cleanup();
}

void ShadowMap::Init() {
    mDepthShader = new Shader("Shaders/shadow_depth.vert", "Shaders/shadow_depth.frag");

    for (int i = 0; i < NUM_CASCADES; i++) {
        glGenFramebuffers(1, &mFBOs[i]);
        glGenTextures(1, &mDepthTextures[i]);

        glBindTexture(GL_TEXTURE_2D, mDepthTextures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, SHADOW_RES, SHADOW_RES,
                     0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        float borderColor[] = { 1.0f, 1.0f, 1.0f, 1.0f };
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);
        // Hardware PCF: GPU does automatic 2x2 depth comparison + bilinear filtering
        // when sampled with sampler2DShadow + texture(). This produces smooth shadow
        // edges from the hardware, making each Poisson disk sample already anti-aliased.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

        glBindFramebuffer(GL_FRAMEBUFFER, mFBOs[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, mDepthTextures[i], 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "ShadowMap: Cascade " << i << " framebuffer not complete!" << std::endl;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    std::cout << "ShadowMap: " << NUM_CASCADES << " cascades initialized at " << SHADOW_RES << "x" << SHADOW_RES << std::endl;
}

void ShadowMap::CalculateCascades(Camera& camera, const glm::vec3& lightDir,
                                   float nearPlane, float farPlane) {
    // Practical split scheme (blend between logarithmic and uniform)
    // Higher lambda = more logarithmic = more resolution near camera
    float lambda = 0.85f;
    float ratio = farPlane / nearPlane;

    // Calculate split distances
    float splits[NUM_CASCADES + 1];
    splits[0] = nearPlane;
    for (int i = 1; i <= NUM_CASCADES; i++) {
        float p = float(i) / float(NUM_CASCADES);
        float logSplit = nearPlane * powf(ratio, p);
        float uniformSplit = nearPlane + (farPlane - nearPlane) * p;
        splits[i] = lambda * logSplit + (1.0f - lambda) * uniformSplit;
    }

    for (int i = 0; i < NUM_CASCADES; i++) {
        mCascadeSplits[i] = splits[i + 1];
    }

    glm::vec3 lightDirN = glm::normalize(lightDir);

    // For each cascade, compute a tight ortho projection
    for (int c = 0; c < NUM_CASCADES; c++) {
        float cascadeNear = splits[c];
        float cascadeFar = splits[c + 1];

        // Get the 8 frustum corners in world space
        float aspect = 1.0f; // Will be overridden by actual aspect
        glm::mat4 proj = glm::perspective(glm::radians(camera.Zoom), 16.0f / 9.0f, cascadeNear, cascadeFar);
        glm::mat4 view = camera.GetViewMatrix();
        glm::mat4 invVP = glm::inverse(proj * view);

        glm::vec3 frustumCorners[8] = {
            glm::vec3(-1,  1, -1), glm::vec3( 1,  1, -1),
            glm::vec3( 1, -1, -1), glm::vec3(-1, -1, -1),
            glm::vec3(-1,  1,  1), glm::vec3( 1,  1,  1),
            glm::vec3( 1, -1,  1), glm::vec3(-1, -1,  1),
        };

        glm::vec3 center(0.0f);
        for (int i = 0; i < 8; i++) {
            glm::vec4 pt = invVP * glm::vec4(frustumCorners[i], 1.0f);
            frustumCorners[i] = glm::vec3(pt) / pt.w;
            center += frustumCorners[i];
        }
        center /= 8.0f;

        // Use a bounding SPHERE instead of a tight AABB.
        // The sphere radius is constant regardless of camera rotation,
        // which prevents the projection size from changing → no shimmer.
        float radius = 0.0f;
        for (int i = 0; i < 8; i++) {
            radius = std::max(radius, glm::length(frustumCorners[i] - center));
        }
        // Round up to avoid sub-texel drift
        radius = std::ceil(radius * 16.0f) / 16.0f;

        glm::mat4 lightView = glm::lookAt(center - lightDirN * (radius + 20.0f), center, glm::vec3(0, 1, 0));

        // Fixed-size ortho projection from sphere radius (rotation-invariant)
        float minX = -radius, maxX = radius;
        float minY = -radius, maxY = radius;

        // Z range: find actual depth extent in light space + margin
        float minZ = std::numeric_limits<float>::max();
        float maxZ = std::numeric_limits<float>::lowest();
        for (int i = 0; i < 8; i++) {
            glm::vec4 p = lightView * glm::vec4(frustumCorners[i], 1.0f);
            minZ = std::min(minZ, p.z);
            maxZ = std::max(maxZ, p.z);
        }
        float zMargin = 20.0f;
        minZ -= zMargin;
        maxZ += zMargin;

        // Texel snapping: snap the light-space CENTER to texel grid.
        // Since the projection size is fixed (2*radius), only the center moves.
        // Quantizing the center to texel steps prevents sub-texel drift.
        float texelSize = (2.0f * radius) / static_cast<float>(SHADOW_RES);
        glm::vec4 centerLS = lightView * glm::vec4(center, 1.0f);
        centerLS.x = std::floor(centerLS.x / texelSize) * texelSize;
        centerLS.y = std::floor(centerLS.y / texelSize) * texelSize;

        // Rebuild ortho around snapped center
        minX = centerLS.x - radius;
        maxX = centerLS.x + radius;
        minY = centerLS.y - radius;
        maxY = centerLS.y + radius;

        glm::mat4 lightProj = glm::ortho(minX, maxX, minY, maxY, -maxZ, -minZ);
        mLightSpaceMatrices[c] = lightProj * lightView;
    }
}

void ShadowMap::BindCascade(int cascade) {
    glBindFramebuffer(GL_FRAMEBUFFER, mFBOs[cascade]);
    glViewport(0, 0, SHADOW_RES, SHADOW_RES);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    // Disable face culling for thin geometry (planes, single-sided meshes)
    glDisable(GL_CULL_FACE);
    // Reduce shadow acne
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
}

void ShadowMap::Unbind(int viewportW, int viewportH) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, viewportW, viewportH);
}

void ShadowMap::Cleanup() {
    for (int i = 0; i < NUM_CASCADES; i++) {
        if (mFBOs[i]) glDeleteFramebuffers(1, &mFBOs[i]);
        if (mDepthTextures[i]) glDeleteTextures(1, &mDepthTextures[i]);
        mFBOs[i] = 0;
        mDepthTextures[i] = 0;
    }
    delete mDepthShader;
    mDepthShader = nullptr;
}
