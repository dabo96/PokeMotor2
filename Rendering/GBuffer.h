#pragma once
#include <glad/glad.h>

class GBuffer {
public:
    GBuffer() = default;
    ~GBuffer();

    void Init(int width, int height);
    void Resize(int width, int height);
    void Bind();
    void Unbind();

    unsigned int GetPositionTexture() const { return mPosition; }
    unsigned int GetNormalTexture() const { return mNormal; }
    unsigned int GetAlbedoTexture() const { return mAlbedo; }
    unsigned int GetEmissiveTexture() const { return mEmissive; }
    unsigned int GetMotionTexture() const { return mMotion; }
    unsigned int GetDepthTexture() const { return mDepth; }

    unsigned int GetFBO() const { return mFBO; }
    int GetWidth() const { return mWidth; }
    int GetHeight() const { return mHeight; }

private:
    unsigned int mFBO = 0;
    unsigned int mPosition = 0; // RGB: world position, A: metallic
    unsigned int mNormal = 0;   // RGB: world normal, A: roughness
    unsigned int mAlbedo = 0;   // RGB: albedo, A: ambient occlusion
    unsigned int mEmissive = 0; // RGB: emissive color (HDR)
    unsigned int mMotion = 0;   // RG: screen-space velocity
    unsigned int mDepth = 0;    // Depth + stencil
    int mWidth = 0, mHeight = 0;

    void CreateBuffers();
    void Cleanup();
};
