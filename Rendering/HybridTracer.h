#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <vector>

class Shader;

class HybridTracer {
public:
    void Init(int width, int height);
    void Resize(int width, int height);
    void Cleanup();

    // Step 1: Generate Hi-Z mip chain from GBuffer depth
    void GenerateHiZ(unsigned int depthTexture);

    // Step 2: Screen-space tracing (contact shadows + SSR fallback)
    void TraceScreenSpace(unsigned int gPosition, unsigned int gNormal, unsigned int gAlbedo,
                          unsigned int prevFrame,
                          const glm::mat4& view, const glm::mat4& projection,
                          const glm::vec3& cameraPos, const glm::vec3& lightDir);

    // Step 2b: Sorted ray SSR (classify → prefix sum → scatter → packet trace)
    void TraceSSRSorted(unsigned int gPosition, unsigned int gNormal, unsigned int gAlbedo,
                        unsigned int prevFrame,
                        const glm::mat4& view, const glm::mat4& projection,
                        const glm::vec3& cameraPos);

    // Step 3: SVGF denoising of SSR (temporal accumulation + spatial filter)
    void ResolveSSRSVGF(unsigned int gMotion, unsigned int gNormal, unsigned int gPosition);

    // Accessors
    unsigned int GetHiZTexture() const { return mHiZTexture; }
    int GetHiZMipLevels() const { return mHiZMipLevels; }
    unsigned int GetContactShadowTexture() const { return mContactShadowTexture; }
    unsigned int GetSSRTexture() const { return mSSRFinalTexture; }

    bool IsEnabled() const { return mEnabled; }
    void SetEnabled(bool enabled) { mEnabled = enabled; }

    bool IsContactShadowEnabled() const { return mContactShadowEnabled; }
    void SetContactShadowEnabled(bool e) { mContactShadowEnabled = e; }

    bool IsSSREnabled() const { return mSSREnabled; }
    void SetSSREnabled(bool e) { mSSREnabled = e; }

    bool IsRaySortingEnabled() const { return mRaySortingEnabled; }
    void SetRaySortingEnabled(bool e) { mRaySortingEnabled = e; }

    float GetContactShadowLength() const { return mContactShadowLength; }
    void SetContactShadowLength(float l) { mContactShadowLength = l; }

    float GetSSRMaxDistance() const { return mSSRMaxDistance; }
    void SetSSRMaxDistance(float d) { mSSRMaxDistance = d; }

    int GetSVGFSpatialIterations() const { return mSVGFSpatialIterations; }
    void SetSVGFSpatialIterations(int n) { mSVGFSpatialIterations = n; }

    // When HDR denoiser handles spatial filtering, SSR can skip its own spatial pass
    bool IsExternalDenoiserActive() const { return mExternalDenoiserActive; }
    void SetExternalDenoiserActive(bool v) { mExternalDenoiserActive = v; }

private:
    bool mEnabled = false;
    bool mContactShadowEnabled = false;
    bool mSSREnabled = false;
    bool mRaySortingEnabled = false;
    bool mExternalDenoiserActive = false;
    int mWidth = 0, mHeight = 0;

    float mContactShadowLength = 1.5f;
    float mSSRMaxDistance = 10.0f;
    float mSSRThickness = 0.15f;

    // Hi-Z pyramid
    GLuint mHiZTexture = 0;
    int mHiZMipLevels = 0;

    // Screen-space trace outputs
    GLuint mContactShadowTexture = 0;
    GLuint mSSRTexture = 0;          // RGBA16F: raw noisy SSR (or sorted trace output)

    // ---- Ray sorting SSBOs ----
    static constexpr int NUM_BINS = 64;
    GLuint mRayCountBuffer = 0;          // 1 uint: total valid rays
    GLuint mBinCounterBuffer = 0;        // 64 uints: per-bin ray count
    GLuint mBinOffsetBuffer = 0;         // 64 uints: exclusive prefix sum
    GLuint mScatterCounterBuffer = 0;    // 64 uints: atomic scatter indices
    GLuint mSortedRayBuffer = 0;         // uint[]: sorted pixel coords
    GLuint mIndirectDispatchBuffer = 0;  // uvec3: dispatch args for packet trace

    // ---- SVGF temporal (ping-pong) ----
    GLuint mSVGFColorTextures[2] = {0, 0};
    GLuint mSVGFMomentsTextures[2] = {0, 0};
    int mSVGFTemporalCurrent = 0;
    bool mSVGFHistoryValid = false;

    // SVGF spatial filter (ping-pong)
    GLuint mSVGFSpatialTextures[2] = {0, 0};
    int mSVGFSpatialIterations = 2;

    // Final output
    GLuint mSSRFinalTexture = 0;

    // SVGF tuning
    float mSVGFSigmaLuminance = 4.0f;
    float mSVGFSigmaNormal = 0.1f;
    float mSVGFSigmaDepth = 0.5f;

    // Frame counter used to rotate the SSR jitter (GGX VNDF random samples).
    // Increments once per TraceScreenSpace call; both SS-trace and packet-trace
    // read the same value within a frame to keep their sampling consistent.
    uint32_t mFrameId = 0;

    // Shaders
    Shader* mHiZShader = nullptr;
    Shader* mSSTraceShader = nullptr;
    Shader* mSVGFTemporalShader = nullptr;
    Shader* mSVGFSpatialShader = nullptr;
    Shader* mRaySortShader = nullptr;
    Shader* mRayPrefixShader = nullptr;
    Shader* mPacketTraceShader = nullptr;

    void CreateHiZTextures();
    void CreateTraceTextures();
    void CreateSVGFTextures();
    void CreateRaySortBuffers();
    void DeleteHiZTextures();
    void DeleteTraceTextures();
    void DeleteSVGFTextures();
    void DeleteRaySortBuffers();
};
