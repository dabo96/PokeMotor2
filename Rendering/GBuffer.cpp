#include "GBuffer.h"
#include <iostream>

GBuffer::~GBuffer() {
    Cleanup();
}

void GBuffer::Init(int width, int height) {
    mWidth = width;
    mHeight = height;
    CreateBuffers();
}

void GBuffer::Resize(int width, int height) {
    if (width == mWidth && height == mHeight) return;
    mWidth = width;
    mHeight = height;
    Cleanup();
    CreateBuffers();
}

// Helper: create a DSA 2D texture with immutable storage
static GLuint CreateTex2D(GLenum internalFormat, int width, int height,
                           GLenum minFilter = GL_NEAREST, GLenum magFilter = GL_NEAREST) {
    GLuint tex;
    glCreateTextures(GL_TEXTURE_2D, 1, &tex);
    glTextureStorage2D(tex, 1, internalFormat, width, height);
    glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, minFilter);
    glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, magFilter);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

void GBuffer::CreateBuffers() {
    glCreateFramebuffers(1, &mFBO);

    // Position + Metallic (RGBA16F)
    mPosition = CreateTex2D(GL_RGBA16F, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_COLOR_ATTACHMENT0, mPosition, 0);

    // Normal + Roughness (RGBA16F)
    mNormal = CreateTex2D(GL_RGBA16F, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_COLOR_ATTACHMENT1, mNormal, 0);

    // Albedo + AO (RGBA8)
    mAlbedo = CreateTex2D(GL_RGBA8, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_COLOR_ATTACHMENT2, mAlbedo, 0);

    // Emissive (RGBA16F)
    mEmissive = CreateTex2D(GL_RGBA16F, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_COLOR_ATTACHMENT3, mEmissive, 0);

    // Motion Vectors (RG16F)
    mMotion = CreateTex2D(GL_RG16F, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_COLOR_ATTACHMENT4, mMotion, 0);

    // Draw buffers
    GLenum attachments[5] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                              GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3,
                              GL_COLOR_ATTACHMENT4 };
    glNamedFramebufferDrawBuffers(mFBO, 5, attachments);

    // Depth + Stencil
    mDepth = CreateTex2D(GL_DEPTH24_STENCIL8, mWidth, mHeight);
    glNamedFramebufferTexture(mFBO, GL_DEPTH_STENCIL_ATTACHMENT, mDepth, 0);

    if (glCheckNamedFramebufferStatus(mFBO, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "GBuffer: Framebuffer not complete!" << std::endl;
}

void GBuffer::Bind() {
    glBindFramebuffer(GL_FRAMEBUFFER, mFBO);
    glViewport(0, 0, mWidth, mHeight);
}

void GBuffer::Unbind() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GBuffer::Cleanup() {
    if (mFBO) {
        glDeleteFramebuffers(1, &mFBO);
        GLuint texs[] = { mPosition, mNormal, mAlbedo, mEmissive, mMotion, mDepth };
        glDeleteTextures(6, texs);
        mFBO = mPosition = mNormal = mAlbedo = mEmissive = mMotion = mDepth = 0;
    }
}
