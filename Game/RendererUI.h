#pragma once
#include "../Core/Audio/AudioManager.h"
#include <json.hpp>

class Renderer;
class Camera;

class RendererUI {
public:
    void Draw(::Renderer& renderer, Camera& camera, float deltaTime, int viewportWidth, int panelTopY = 0);
    bool IsVisible() const { return mShowUI; }

    // Capture current UI state as JSON (for scene serialization)
    nlohmann::json CaptureSettings() const;
    // Apply saved settings and push them to the renderer
    void ApplySettings(const nlohmann::json& settings, ::Renderer& renderer);

private:
    void DrawLightingTab(::Renderer& renderer);
    void DrawPostProcessTab(::Renderer& renderer);
    void DrawStylizedTab(::Renderer& renderer);
    void DrawGeneralTab(::Renderer& renderer, Camera& camera, float deltaTime);

    bool mShowUI = true;

    // Cached state for UI controls
    // Core pipeline (enabled by default)
    bool mShadows = true;
    bool mLocalLights = true;
    bool mVXGI = false;
    bool mSDFShadows = false;
    bool mHybridTracer = false;
    bool mContactShadows = false;
    bool mSSR = false;
    bool mRaySorting = false;
    float mContactShadowLength = 1.5f;
    float mSSRMaxDistance = 10.0f;
    bool mDayNight = true;

    // Optional effects (disabled by default)
    bool mVolumetricFog = false;
    bool mBloom = false;
    bool mDoF = false;
    bool mTAA = false;
    bool mMotionBlur = false;
    float mMotionBlurScale = 1.0f;
    int mMotionBlurSamples = 8;
    bool mParticles = false;
    bool mSprites = false;
    bool mRimLight = false;
    bool mColorGrading = false;

    float mExposure = 1.0f;
    float mGIDiffuseIntensity = 1.0f;
    float mGISpecularIntensity = 0.5f;
    int mBounceIterations = 1;

    int mCelBands = 0;
    float mOutlineThickness = 0.0f;
    float mFogDensity = 0.02f;
    int mBloomIterations = 5;

    int mActiveTab = 0;

    float mDoFFocusDist = 5.0f;
    float mDoFFocusRange = 4.0f;
    float mDoFMaxBlur = 6.0f;

    float mRimPower = 3.0f;
    float mRimIntensity = 0.6f;

    float mCGTemperature = 0.15f;
    float mCGTint = 0.0f;
    float mCGSaturation = 1.15f;
    float mCGContrast = 1.05f;
    float mCGBrightness = 0.0f;

    float mTimeOfDay = 10.0f;
    float mTimeScale = 1.0f;
    float mNightIntensity = 1.0f;

    // C4 Rendering QoL
    float mTAASharpen = 0.0f;
    bool mCSMFade = false;
    bool mNormalOffset = false;
    float mNormalOffsetScale = 1.0f;

    float mMasterVolume = 1.0f;

    bool mDebugDraw = true;
    int mDebugViewMode = 0;
};
