#include "HybridTracer.h"
#include "Shader.h"
#include <iostream>
#include <cmath>
#include <algorithm>

void HybridTracer::Init(int width, int height) {
    mWidth = width;
    mHeight = height;

    CreateHiZTextures();
    CreateTraceTextures();
    CreateSVGFTextures();
    CreateRaySortBuffers();

    mHiZShader = new Shader("Shaders/hiz_generate.comp");
    mSSTraceShader = new Shader("Shaders/ss_trace.comp");
    mSVGFTemporalShader = new Shader("Shaders/ssr_svgf_temporal.comp");
    mSVGFSpatialShader = new Shader("Shaders/ssr_svgf_spatial.comp");
    mRaySortShader = new Shader("Shaders/ssr_ray_sort.comp");
    mRayPrefixShader = new Shader("Shaders/ssr_ray_prefix.comp");
    mPacketTraceShader = new Shader("Shaders/ssr_packet_trace.comp");

    std::cout << "HybridTracer: Initialized (" << mWidth << "x" << mHeight
              << ", " << mHiZMipLevels << " Hi-Z mips, SVGF + Ray Sorting enabled)" << std::endl;
}

// ---- Texture/Buffer Creation ----

void HybridTracer::CreateHiZTextures() {
    int maxDim = std::max(mWidth, mHeight);
    mHiZMipLevels = static_cast<int>(std::floor(std::log2(static_cast<float>(maxDim)))) + 1;

    glCreateTextures(GL_TEXTURE_2D, 1, &mHiZTexture);
    glTextureStorage2D(mHiZTexture, mHiZMipLevels, GL_R32F, mWidth, mHeight);
    glTextureParameteri(mHiZTexture, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    glTextureParameteri(mHiZTexture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(mHiZTexture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(mHiZTexture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static GLuint CreateDSATex2D(GLenum format, int w, int h, GLenum filter = GL_LINEAR) {
    GLuint tex;
    glCreateTextures(GL_TEXTURE_2D, 1, &tex);
    glTextureStorage2D(tex, 1, format, w, h);
    glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, filter);
    glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, filter);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

void HybridTracer::CreateTraceTextures() {
    mContactShadowTexture = CreateDSATex2D(GL_RG16F, mWidth, mHeight);
    mSSRTexture = CreateDSATex2D(GL_RGBA16F, mWidth, mHeight);
}

void HybridTracer::CreateSVGFTextures() {
    for (int i = 0; i < 2; i++) {
        mSVGFColorTextures[i] = CreateDSATex2D(GL_RGBA16F, mWidth, mHeight);
        mSVGFMomentsTextures[i] = CreateDSATex2D(GL_RGBA16F, mWidth, mHeight);
        mSVGFSpatialTextures[i] = CreateDSATex2D(GL_RGBA16F, mWidth, mHeight);
    }

    mSSRFinalTexture = mSVGFColorTextures[0];
    mSVGFHistoryValid = false;
}

void HybridTracer::CreateRaySortBuffers() {
    GLsizeiptr maxRays = static_cast<GLsizeiptr>(mWidth) * mHeight;
    GLbitfield flags = GL_DYNAMIC_STORAGE_BIT; // allows glClearNamedBufferData

    auto createBuf = [&](GLuint& buf, GLsizeiptr size) {
        glCreateBuffers(1, &buf);
        glNamedBufferStorage(buf, size, nullptr, flags);
    };

    createBuf(mRayCountBuffer, sizeof(GLuint));
    createBuf(mBinCounterBuffer, NUM_BINS * sizeof(GLuint));
    createBuf(mBinOffsetBuffer, NUM_BINS * sizeof(GLuint));
    createBuf(mScatterCounterBuffer, NUM_BINS * sizeof(GLuint));
    createBuf(mSortedRayBuffer, maxRays * sizeof(GLuint));
    createBuf(mIndirectDispatchBuffer, 3 * sizeof(GLuint));
}

// ---- Deletion ----

void HybridTracer::DeleteHiZTextures() {
    if (mHiZTexture) { glDeleteTextures(1, &mHiZTexture); mHiZTexture = 0; }
    mHiZMipLevels = 0;
}

void HybridTracer::DeleteTraceTextures() {
    if (mContactShadowTexture) { glDeleteTextures(1, &mContactShadowTexture); mContactShadowTexture = 0; }
    if (mSSRTexture) { glDeleteTextures(1, &mSSRTexture); mSSRTexture = 0; }
}

void HybridTracer::DeleteSVGFTextures() {
    glDeleteTextures(2, mSVGFColorTextures);
    glDeleteTextures(2, mSVGFMomentsTextures);
    glDeleteTextures(2, mSVGFSpatialTextures);
    mSVGFColorTextures[0] = mSVGFColorTextures[1] = 0;
    mSVGFMomentsTextures[0] = mSVGFMomentsTextures[1] = 0;
    mSVGFSpatialTextures[0] = mSVGFSpatialTextures[1] = 0;
    mSSRFinalTexture = 0;
    mSVGFHistoryValid = false;
}

void HybridTracer::DeleteRaySortBuffers() {
    GLuint bufs[] = { mRayCountBuffer, mBinCounterBuffer, mBinOffsetBuffer,
                      mScatterCounterBuffer, mSortedRayBuffer, mIndirectDispatchBuffer };
    glDeleteBuffers(6, bufs);
    mRayCountBuffer = mBinCounterBuffer = mBinOffsetBuffer = 0;
    mScatterCounterBuffer = mSortedRayBuffer = mIndirectDispatchBuffer = 0;
}

void HybridTracer::Resize(int width, int height) {
    if (width == mWidth && height == mHeight) return;
    mWidth = width;
    mHeight = height;
    DeleteHiZTextures();
    DeleteTraceTextures();
    DeleteSVGFTextures();
    DeleteRaySortBuffers();
    CreateHiZTextures();
    CreateTraceTextures();
    CreateSVGFTextures();
    CreateRaySortBuffers();
}

// ---- Hi-Z Generation ----

void HybridTracer::GenerateHiZ(unsigned int depthTexture) {
    mHiZShader->Use();

    // Mip 0: copy depth buffer 1:1
    {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, depthTexture);
        mHiZShader->SetInt("uInputDepth", 0);
        mHiZShader->SetBool("uFirstPass", true);

        glBindImageTexture(0, mHiZTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
        mHiZShader->SetInt("uOutputWidth", mWidth);
        mHiZShader->SetInt("uOutputHeight", mHeight);

        int groupsX = (mWidth + 15) / 16;
        int groupsY = (mHeight + 15) / 16;
        glDispatchCompute(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    // Mip 1+: downsample with min from previous level
    mHiZShader->SetBool("uFirstPass", false);

    // Only generate mips 1-5 (SSR shader uses mip 0-2, extra levels add only driver overhead)
    int maxUsefulMip = std::min(mHiZMipLevels, 6);
    for (int mip = 1; mip < maxUsefulMip; mip++) {
        int mipW = std::max(1, mWidth >> mip);
        int mipH = std::max(1, mHeight >> mip);

        // DSA: set mip range without binding
        glTextureParameteri(mHiZTexture, GL_TEXTURE_BASE_LEVEL, mip - 1);
        glTextureParameteri(mHiZTexture, GL_TEXTURE_MAX_LEVEL, mip - 1);
        glBindTextureUnit(0, mHiZTexture);
        mHiZShader->SetInt("uInputDepth", 0);

        glBindImageTexture(0, mHiZTexture, mip, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
        mHiZShader->SetInt("uOutputWidth", mipW);
        mHiZShader->SetInt("uOutputHeight", mipH);

        int groupsX = (mipW + 15) / 16;
        int groupsY = (mipH + 15) / 16;
        glDispatchCompute(groupsX, groupsY, 1);
        glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    // Restore mip range (DSA)
    glTextureParameteri(mHiZTexture, GL_TEXTURE_BASE_LEVEL, 0);
    glTextureParameteri(mHiZTexture, GL_TEXTURE_MAX_LEVEL, mHiZMipLevels - 1);
}

// ---- Contact Shadows + SSR (original path) ----

void HybridTracer::TraceScreenSpace(unsigned int gPosition, unsigned int gNormal,
                                     unsigned int gAlbedo, unsigned int prevFrame,
                                     const glm::mat4& view, const glm::mat4& projection,
                                     const glm::vec3& cameraPos, const glm::vec3& lightDir) {
    // Advance the per-frame random seed used by both SS-trace and packet-trace.
    ++mFrameId;

    mSSTraceShader->Use();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gPosition);
    mSSTraceShader->SetInt("gPosition", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gNormal);
    mSSTraceShader->SetInt("gNormal", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, gAlbedo);
    mSSTraceShader->SetInt("gAlbedo", 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, mHiZTexture);
    mSSTraceShader->SetInt("uHiZ", 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, prevFrame);
    mSSTraceShader->SetInt("uPrevFrame", 4);

    mSSTraceShader->SetMat4("uView", view);
    mSSTraceShader->SetMat4("uProjection", projection);
    mSSTraceShader->SetVec3("uCameraPos", cameraPos);
    mSSTraceShader->SetVec3("uLightDir", glm::normalize(lightDir));

    mSSTraceShader->SetInt("uWidth", mWidth);
    mSSTraceShader->SetInt("uHeight", mHeight);
    mSSTraceShader->SetInt("uHiZMipLevels", mHiZMipLevels);
    mSSTraceShader->SetFloat("uContactShadowLength", mContactShadowLength);
    mSSTraceShader->SetFloat("uSSRMaxDistance", mSSRMaxDistance);
    mSSTraceShader->SetFloat("uSSRThickness", mSSRThickness);
    mSSTraceShader->SetInt("uFrameId", static_cast<int>(mFrameId));

    // Skip SSR in this shader when sorted ray pipeline handles it
    mSSTraceShader->SetBool("uSkipSSR", mRaySortingEnabled && mSSREnabled);

    glBindImageTexture(0, mContactShadowTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);
    glBindImageTexture(1, mSSRTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    int groupsX = (mWidth + 15) / 16;
    int groupsY = (mHeight + 15) / 16;
    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

// ---- Sorted Ray SSR (Ray Sorting + Packet Tracing) ----

void HybridTracer::TraceSSRSorted(unsigned int gPosition, unsigned int gNormal,
                                   unsigned int gAlbedo, unsigned int prevFrame,
                                   const glm::mat4& view, const glm::mat4& projection,
                                   const glm::vec3& cameraPos) {
    int groupsX = (mWidth + 15) / 16;
    int groupsY = (mHeight + 15) / 16;

    // ---- Clear atomic buffers (DSA) ----
    GLuint zero = 0;
    glClearNamedBufferData(mRayCountBuffer, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
    glClearNamedBufferData(mBinCounterBuffer, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
    glClearNamedBufferData(mScatterCounterBuffer, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);

    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);

    // ---- Pass 1: Classify rays into direction bins (count mode) ----
    mRaySortShader->Use();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gPosition);
    mRaySortShader->SetInt("gPosition", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gNormal);
    mRaySortShader->SetInt("gNormal", 1);

    mRaySortShader->SetVec3("uCameraPos", cameraPos);
    mRaySortShader->SetInt("uWidth", mWidth);
    mRaySortShader->SetInt("uHeight", mHeight);
    mRaySortShader->SetInt("uMode", 0); // count only

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mRayCountBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, mBinCounterBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, mBinOffsetBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, mScatterCounterBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, mSortedRayBuffer);

    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // ---- Pass 2: Prefix sum on bin counters ----
    mRayPrefixShader->Use();

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mBinCounterBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, mBinOffsetBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, mRayCountBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, mIndirectDispatchBuffer);

    glDispatchCompute(1, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT);

    // ---- Pass 3: Scatter pixel indices to sorted positions ----
    mRaySortShader->Use();

    // Textures are still bound from pass 1
    mRaySortShader->SetInt("uMode", 1); // scatter mode

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mRayCountBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, mBinCounterBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, mBinOffsetBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, mScatterCounterBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, mSortedRayBuffer);

    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);

    // ---- Pass 4: Packet trace sorted rays (indirect dispatch) ----
    mPacketTraceShader->Use();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, gPosition);
    mPacketTraceShader->SetInt("gPosition", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, gNormal);
    mPacketTraceShader->SetInt("gNormal", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, mHiZTexture);
    mPacketTraceShader->SetInt("uHiZ", 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, prevFrame);
    mPacketTraceShader->SetInt("uPrevFrame", 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, gAlbedo);
    mPacketTraceShader->SetInt("gAlbedo", 4);

    mPacketTraceShader->SetMat4("uView", view);
    mPacketTraceShader->SetMat4("uProjection", projection);
    mPacketTraceShader->SetVec3("uCameraPos", cameraPos);
    mPacketTraceShader->SetInt("uWidth", mWidth);
    mPacketTraceShader->SetInt("uHeight", mHeight);
    mPacketTraceShader->SetInt("uHiZMipLevels", mHiZMipLevels);
    mPacketTraceShader->SetFloat("uSSRMaxDistance", mSSRMaxDistance);
    mPacketTraceShader->SetFloat("uSSRThickness", mSSRThickness);
    mPacketTraceShader->SetInt("uFrameId", static_cast<int>(mFrameId));

    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, mSortedRayBuffer);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, mRayCountBuffer);

    glBindImageTexture(0, mSSRTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    glBindBuffer(GL_DISPATCH_INDIRECT_BUFFER, mIndirectDispatchBuffer);
    glDispatchComputeIndirect(0);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
}

// ---- SVGF Denoising ----

void HybridTracer::ResolveSSRSVGF(unsigned int gMotion, unsigned int gNormal, unsigned int gPosition) {
    int groupsX = (mWidth + 15) / 16;
    int groupsY = (mHeight + 15) / 16;

    int outputIdx = mSVGFTemporalCurrent;
    int historyIdx = 1 - mSVGFTemporalCurrent;

    // ==========================================
    // Pass 1: SVGF Temporal Accumulation
    // ==========================================
    mSVGFTemporalShader->Use();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mSSRTexture);
    mSVGFTemporalShader->SetInt("uCurrentSSR", 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, mSVGFColorTextures[historyIdx]);
    mSVGFTemporalShader->SetInt("uHistoryColor", 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, mSVGFMomentsTextures[historyIdx]);
    mSVGFTemporalShader->SetInt("uHistoryMoments", 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, gNormal);
    mSVGFTemporalShader->SetInt("gNormal", 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, gPosition);
    mSVGFTemporalShader->SetInt("gPosition", 4);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, gMotion);
    mSVGFTemporalShader->SetInt("gMotion", 5);

    glBindImageTexture(0, mSVGFColorTextures[outputIdx], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    glBindImageTexture(1, mSVGFMomentsTextures[outputIdx], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    mSVGFTemporalShader->SetInt("uWidth", mWidth);
    mSVGFTemporalShader->SetInt("uHeight", mHeight);
    mSVGFTemporalShader->SetBool("uHistoryValid", mSVGFHistoryValid);

    glDispatchCompute(groupsX, groupsY, 1);
    glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

    // Skip SSR spatial filter when the HDR denoiser already handles spatial denoising.
    // This avoids redundant full-resolution compute passes.
    GLuint inputTex = mSVGFColorTextures[outputIdx];

    if (!mExternalDenoiserActive && mSVGFSpatialIterations > 0) {
        mSVGFSpatialShader->Use();

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, gNormal);
        mSVGFSpatialShader->SetInt("gNormal", 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, gPosition);
        mSVGFSpatialShader->SetInt("gPosition", 2);

        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, mSVGFMomentsTextures[outputIdx]);
        mSVGFSpatialShader->SetInt("uMoments", 3);

        mSVGFSpatialShader->SetInt("uWidth", mWidth);
        mSVGFSpatialShader->SetInt("uHeight", mHeight);
        mSVGFSpatialShader->SetFloat("uSigmaLuminance", mSVGFSigmaLuminance);
        mSVGFSpatialShader->SetFloat("uSigmaNormal", mSVGFSigmaNormal);
        mSVGFSpatialShader->SetFloat("uSigmaDepth", mSVGFSigmaDepth);

        int spatialOut = 0;

        for (int iter = 0; iter < mSVGFSpatialIterations; iter++) {
            int stepSize = 1 << iter;

            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, inputTex);
            mSVGFSpatialShader->SetInt("uInputColor", 0);
            mSVGFSpatialShader->SetInt("uStepSize", stepSize);

            glBindImageTexture(0, mSVGFSpatialTextures[spatialOut], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

            glDispatchCompute(groupsX, groupsY, 1);
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

            inputTex = mSVGFSpatialTextures[spatialOut];
            spatialOut = 1 - spatialOut;
        }
    }

    mSSRFinalTexture = inputTex;
    mSVGFTemporalCurrent = 1 - mSVGFTemporalCurrent;
    mSVGFHistoryValid = true;
}

// ---- Cleanup ----

void HybridTracer::Cleanup() {
    DeleteHiZTextures();
    DeleteTraceTextures();
    DeleteSVGFTextures();
    DeleteRaySortBuffers();
    delete mHiZShader;
    delete mSSTraceShader;
    delete mSVGFTemporalShader;
    delete mSVGFSpatialShader;
    delete mRaySortShader;
    delete mRayPrefixShader;
    delete mPacketTraceShader;
    mHiZShader = mSSTraceShader = mSVGFTemporalShader = mSVGFSpatialShader = nullptr;
    mRaySortShader = mRayPrefixShader = mPacketTraceShader = nullptr;
}
