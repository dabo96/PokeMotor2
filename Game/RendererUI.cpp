#include "RendererUI.h"
#include "../Rendering/Renderer.h"
#include "../Core/Camera.h"
#include "../Core/Debug/DebugDraw.h"
#include <FluentGUI.h>

void RendererUI::Draw(::Renderer& renderer, Camera& camera, float deltaTime, int viewportWidth, int panelTopY) {
    using namespace FluentUI;
    auto* ctx = GetContext();
    if (!ctx) return;

    if (ctx->input.IsKeyPressed(SDL_SCANCODE_TAB)) {
        mShowUI = !mShowUI;
    }

    if (!mShowUI) return;

    // Sync state from renderer on first frame
    static bool firstFrame = true;
    if (firstFrame) {
        mDayNight = renderer.GetDayNightCycle().IsEnabled();
        mTimeOfDay = renderer.GetDayNightCycle().GetTimeOfDay();
        mTimeScale = renderer.GetDayNightCycle().GetTimeScale();
        firstFrame = false;
    }

    if (mDayNight) {
        mTimeOfDay = renderer.GetDayNightCycle().GetTimeOfDay();
    }

    // Settings panel docked to the upper half of the right sidebar
    float panelX = static_cast<float>(viewportWidth);
    float sidebarWidth = ctx->renderer.GetViewportSize().x - panelX;
    float availableHeight = ctx->renderer.GetViewportSize().y - static_cast<float>(panelTopY);
    float panelHeight = availableHeight * 0.5f;
    if (BeginPanel("Renderer Settings", Vec2(sidebarWidth, panelHeight), false,
                   false, 1.0f, Vec2(panelX, static_cast<float>(panelTopY)), panelHeight)) {

        std::vector<std::string> tabs = {"Lighting", "Post Process", "Stylized", "General"};
        float tabWidth = sidebarWidth - 16.0f;
        float tabHeight = panelHeight - 60.0f;

        if (BeginTabView("RendererTabs", &mActiveTab, tabs, Vec2(tabWidth, tabHeight))) {
            switch (mActiveTab) {
                case 0: DrawLightingTab(renderer); break;
                case 1: DrawPostProcessTab(renderer); break;
                case 2: DrawStylizedTab(renderer); break;
                case 3: DrawGeneralTab(renderer, camera, deltaTime); break;
            }
            EndTabView();
        }
    }
    EndPanel();
}

void RendererUI::DrawLightingTab(::Renderer& renderer) {
    using namespace FluentUI;

    Label("Global Illumination", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);

    if (Checkbox("VXGI", &mVXGI)) renderer.SetVXGIEnabled(mVXGI);
    Tooltip("Voxel-based Global Illumination - diffuse and specular indirect lighting");
    if (Checkbox("SDF Shadows", &mSDFShadows)) renderer.SetSDFShadowsEnabled(mSDFShadows);
    Tooltip("Signed Distance Field soft shadows for meshes with SDF volumes");

    Separator();
    Label("Screen-Space Tracing", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Hybrid Tracer", &mHybridTracer)) renderer.SetHybridTracerEnabled(mHybridTracer);
    Tooltip("Screen-space tracing for contact shadows and reflections");
    if (mHybridTracer) {
        if (Checkbox("Contact Shadows", &mContactShadows))
            renderer.GetHybridTracer().SetContactShadowEnabled(mContactShadows);
        Tooltip("Ray-marched pixel-precise shadows for small details");
        if (Checkbox("SSR", &mSSR))
            renderer.GetHybridTracer().SetSSREnabled(mSSR);
        Tooltip("Screen-Space Reflections with Hi-Z tracing");
        if (Checkbox("Ray Sorting", &mRaySorting))
            renderer.GetHybridTracer().SetRaySortingEnabled(mRaySorting);
        Tooltip("Sort rays by direction for better cache coherence");
        if (DragFloat("CS Length", &mContactShadowLength, 0.1f, 0.1f, 5.0f, "%.1f"))
            renderer.GetHybridTracer().SetContactShadowLength(mContactShadowLength);
        if (DragFloat("SSR Distance", &mSSRMaxDistance, 0.5f, 1.0f, 30.0f, "%.1f"))
            renderer.GetHybridTracer().SetSSRMaxDistance(mSSRMaxDistance);
    }

    Spacing(4.0f);
    if (SliderFloat("GI Diffuse", &mGIDiffuseIntensity, 0.0f, 4.0f, 200.0f, "%.2f"))
        renderer.SetGIDiffuseIntensity(mGIDiffuseIntensity);
    if (SliderFloat("GI Specular", &mGISpecularIntensity, 0.0f, 2.0f, 200.0f, "%.2f"))
        renderer.SetGISpecularIntensity(mGISpecularIntensity);
    if (SliderInt("Bounce Iters", &mBounceIterations, 0, 3, 200.0f))
        renderer.SetBounceIterations(mBounceIterations);

    Separator();

    Label("Exposure", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (SliderFloat("Exposure", &mExposure, 0.1f, 5.0f, 200.0f, "%.2f"))
        renderer.SetExposure(mExposure);

    Separator();

    Label("Shadows", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("CSM Shadows", &mShadows)) renderer.SetShadowsEnabled(mShadows);
    if (mShadows) {
        if (Checkbox("Cascade Fade", &mCSMFade)) renderer.SetCSMFadeEnabled(mCSMFade);
        Tooltip("Smooth transitions at cascade boundaries and far edge");
        if (Checkbox("Normal Offset", &mNormalOffset)) renderer.SetNormalOffsetEnabled(mNormalOffset);
        Tooltip("World-space normal offset to reduce shadow acne at grazing angles");
        if (mNormalOffset) {
            if (SliderFloat("Offset Scale", &mNormalOffsetScale, 0.1f, 4.0f, 200.0f, "%.1f"))
                renderer.SetNormalOffsetScale(mNormalOffsetScale);
        }
    }
    if (Checkbox("Local Lights (Point/Spot)", &mLocalLights)) renderer.SetLocalLightsEnabled(mLocalLights);

    Separator();

    Label("Day/Night Cycle", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);

    if (Checkbox("Enabled##daynight", &mDayNight)) {
        renderer.GetDayNightCycle().SetEnabled(mDayNight);
    }
    if (mDayNight) {
        int hours = static_cast<int>(mTimeOfDay);
        int minutes = static_cast<int>((mTimeOfDay - hours) * 60.0f);
        char timeBuf[32];
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", hours % 24, minutes);
        Label(std::string("Time: ") + timeBuf);

        if (SliderFloat("Time of Day", &mTimeOfDay, 0.0f, 24.0f, 200.0f, "%.1fh")) {
            renderer.GetDayNightCycle().SetTimeOfDay(mTimeOfDay);
        }
        if (SliderFloat("Speed", &mTimeScale, 0.0f, 10.0f, 200.0f, "%.1fx")) {
            renderer.GetDayNightCycle().SetTimeScale(mTimeScale);
        }
        if (SliderFloat("Night Intensity", &mNightIntensity, 0.1f, 2.0f, 200.0f, "%.2f")) {
            renderer.GetDayNightCycle().SetNightIntensityScale(mNightIntensity);
        }
        Tooltip("Multiplier for nighttime ambient and light values");
    }
}

void RendererUI::DrawPostProcessTab(::Renderer& renderer) {
    using namespace FluentUI;

    Label("Anti-Aliasing", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("TAA", &mTAA)) renderer.SetTAAEnabled(mTAA);
    Tooltip("Temporal Anti-Aliasing - smooths edges and reduces noise over time");
    if (mTAA) {
        if (SliderFloat("Sharpen", &mTAASharpen, 0.0f, 1.0f, 200.0f, "%.2f"))
            renderer.SetTAASharpenStrength(mTAASharpen);
        Tooltip("Contrast Adaptive Sharpening to counteract TAA blur");
    }

    Separator();

    Label("Motion Blur", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##motionBlur", &mMotionBlur))
        renderer.SetMotionBlurEnabled(mMotionBlur);
    Tooltip("Per-pixel velocity blur. Reads g-buffer motion vectors and samples N times along the streak.");
    if (mMotionBlur) {
        if (SliderFloat("Scale", &mMotionBlurScale, 0.0f, 4.0f, 200.0f, "%.2f"))
            renderer.SetMotionBlurScale(mMotionBlurScale);
        if (SliderInt("Samples", &mMotionBlurSamples, 4, 16, 200.0f))
            renderer.SetMotionBlurSamples(mMotionBlurSamples);
    }

    Separator();

    Label("Bloom", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##bloom", &mBloom)) renderer.SetBloomEnabled(mBloom);
    if (mBloom) {
        if (SliderInt("Iterations", &mBloomIterations, 1, 8, 200.0f))
            renderer.SetBloomIterations(mBloomIterations);
    }

    Separator();

    Label("Volumetric Fog", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##fog", &mVolumetricFog)) renderer.SetVolumetricFogEnabled(mVolumetricFog);
    if (mVolumetricFog) {
        if (SliderFloat("Density", &mFogDensity, 0.0f, 0.5f, 200.0f, "%.3f"))
            renderer.SetFogDensity(mFogDensity);
    }

    Separator();

    Label("Depth of Field", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##dof", &mDoF)) renderer.SetDoFEnabled(mDoF);
    if (mDoF) {
        bool dofChanged = false;
        dofChanged |= SliderFloat("Focus Dist", &mDoFFocusDist, 0.1f, 50.0f, 200.0f, "%.1f");
        dofChanged |= SliderFloat("Focus Range", &mDoFFocusRange, 0.1f, 20.0f, 200.0f, "%.1f");
        dofChanged |= SliderFloat("Max Blur", &mDoFMaxBlur, 0.0f, 20.0f, 200.0f, "%.1f");
        if (dofChanged) {
            renderer.SetDoFParams(mDoFFocusDist, mDoFFocusRange, mDoFMaxBlur);
        }
    }

    Separator();

    Label("Color Grading", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##cg", &mColorGrading)) renderer.SetColorGradingEnabled(mColorGrading);
    if (mColorGrading) {
        if (SliderFloat("Temperature", &mCGTemperature, -1.0f, 1.0f, 200.0f, "%.2f"))
            renderer.SetColorGradingTemperature(mCGTemperature);
        if (SliderFloat("Tint", &mCGTint, -1.0f, 1.0f, 200.0f, "%.2f"))
            renderer.SetColorGradingTint(mCGTint);
        if (SliderFloat("Saturation", &mCGSaturation, 0.0f, 2.0f, 200.0f, "%.2f"))
            renderer.SetColorGradingSaturation(mCGSaturation);
        if (SliderFloat("Contrast", &mCGContrast, 0.5f, 2.0f, 200.0f, "%.2f"))
            renderer.SetColorGradingContrast(mCGContrast);
        if (SliderFloat("Brightness", &mCGBrightness, -1.0f, 1.0f, 200.0f, "%.2f"))
            renderer.SetColorGradingBrightness(mCGBrightness);
    }
}

void RendererUI::DrawStylizedTab(::Renderer& renderer) {
    using namespace FluentUI;

    Label("Cel-Shading", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);

    if (SliderInt("Bands", &mCelBands, 0, 8, 200.0f))
        renderer.SetCelShadingBands(mCelBands);
    if (SliderFloat("Outline", &mOutlineThickness, 0.0f, 4.0f, 200.0f, "%.1f"))
        renderer.SetOutlineThickness(mOutlineThickness);

    Separator();

    Label("Rim Lighting", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);

    if (Checkbox("Enabled##rim", &mRimLight)) renderer.SetRimLightEnabled(mRimLight);
    if (mRimLight) {
        if (SliderFloat("Power", &mRimPower, 0.5f, 10.0f, 200.0f, "%.1f"))
            renderer.SetRimLightPower(mRimPower);
        if (SliderFloat("Intensity##rim", &mRimIntensity, 0.0f, 2.0f, 200.0f, "%.2f"))
            renderer.SetRimLightIntensity(mRimIntensity);
    }
}

void RendererUI::DrawGeneralTab(::Renderer& renderer, Camera& camera, float deltaTime) {
    using namespace FluentUI;

    Label("Particles", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##particles", &mParticles)) renderer.SetParticlesEnabled(mParticles);

    Separator();

    Label("Sprites", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Enabled##sprites", &mSprites)) renderer.SetSpritesEnabled(mSprites);
    Tooltip("Billboard sprites with deferred lighting (GI, shadows, SSR)");

    Separator();

    Label("Debug", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (Checkbox("Debug Draw", &mDebugDraw))
        DebugDraw::Instance().SetEnabled(mDebugDraw);

    std::vector<std::string> debugViews = {
        "None", "Position", "Normals", "Albedo", "Roughness",
        "Metallic", "AO", "Emissive", "Motion Vectors", "Depth",
        "Cascade", "Voxel Albedo", "Voxel Normal", "GI Diffuse",
        "Lo", "Ambient", "Shadow", "Unshadowed", "Point Lights"
    };
    if (ComboBox("Debug View", &mDebugViewMode, debugViews, 200.0f))
        renderer.SetDebugView(mDebugViewMode);

    Separator();

    Label("Audio", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    if (SliderFloat("Master Volume", &mMasterVolume, 0.0f, 1.0f, 200.0f, "%.0f%%")) {
        audio::AudioManager::Instance().SetMasterVolume(mMasterVolume);
    }

    Separator();

    Label("Camera", std::nullopt, TypographyStyle::SubtitleStrong);
    Spacing(4.0f);
    char posBuf[128];
    snprintf(posBuf, sizeof(posBuf), "Pos: (%.1f, %.1f, %.1f)",
             camera.Position.x, camera.Position.y, camera.Position.z);
    Label(posBuf);

    char fpsBuf[64];
    snprintf(fpsBuf, sizeof(fpsBuf), "FPS: %.0f (%.1fms)", 1.0f / deltaTime, deltaTime * 1000.0f);
    Label(fpsBuf);
}

nlohmann::json RendererUI::CaptureSettings() const {
    using json = nlohmann::json;
    return json{
        {"shadows", mShadows}, {"localLights", mLocalLights},
        {"vxgi", mVXGI}, {"sdfShadows", mSDFShadows},
        {"hybridTracer", mHybridTracer}, {"contactShadows", mContactShadows},
        {"ssr", mSSR}, {"raySorting", mRaySorting},
        {"contactShadowLength", mContactShadowLength}, {"ssrMaxDistance", mSSRMaxDistance},
        {"dayNight", mDayNight}, {"timeOfDay", mTimeOfDay}, {"timeScale", mTimeScale}, {"nightIntensity", mNightIntensity},
        {"taaSharpen", mTAASharpen}, {"csmFade", mCSMFade}, {"normalOffset", mNormalOffset}, {"normalOffsetScale", mNormalOffsetScale},
        {"volumetricFog", mVolumetricFog}, {"fogDensity", mFogDensity},
        {"bloom", mBloom}, {"bloomIterations", mBloomIterations},
        {"dof", mDoF}, {"dofFocusDist", mDoFFocusDist},
        {"dofFocusRange", mDoFFocusRange}, {"dofMaxBlur", mDoFMaxBlur},
        {"taa", mTAA}, {"motionBlur", mMotionBlur},
        {"motionBlurScale", mMotionBlurScale}, {"motionBlurSamples", mMotionBlurSamples},
        {"particles", mParticles}, {"sprites", mSprites},
        {"rimLight", mRimLight}, {"rimPower", mRimPower}, {"rimIntensity", mRimIntensity},
        {"colorGrading", mColorGrading},
        {"cgTemperature", mCGTemperature}, {"cgTint", mCGTint},
        {"cgSaturation", mCGSaturation}, {"cgContrast", mCGContrast},
        {"cgBrightness", mCGBrightness},
        {"exposure", mExposure},
        {"giDiffuseIntensity", mGIDiffuseIntensity}, {"giSpecularIntensity", mGISpecularIntensity},
        {"bounceIterations", mBounceIterations},
        {"celBands", mCelBands}, {"outlineThickness", mOutlineThickness}
    };
}

void RendererUI::ApplySettings(const nlohmann::json& s, ::Renderer& renderer) {
    // Restore UI state
    mShadows = s.value("shadows", mShadows);
    mLocalLights = s.value("localLights", mLocalLights);
    mVXGI = s.value("vxgi", mVXGI);
    mSDFShadows = s.value("sdfShadows", mSDFShadows);
    mHybridTracer = s.value("hybridTracer", mHybridTracer);
    mContactShadows = s.value("contactShadows", mContactShadows);
    mSSR = s.value("ssr", mSSR);
    mRaySorting = s.value("raySorting", mRaySorting);
    mContactShadowLength = s.value("contactShadowLength", mContactShadowLength);
    mSSRMaxDistance = s.value("ssrMaxDistance", mSSRMaxDistance);
    mDayNight = s.value("dayNight", mDayNight);
    mTimeOfDay = s.value("timeOfDay", mTimeOfDay);
    mTimeScale = s.value("timeScale", mTimeScale);
    mNightIntensity = s.value("nightIntensity", mNightIntensity);
    mTAASharpen = s.value("taaSharpen", mTAASharpen);
    mCSMFade = s.value("csmFade", mCSMFade);
    mNormalOffset = s.value("normalOffset", mNormalOffset);
    mNormalOffsetScale = s.value("normalOffsetScale", mNormalOffsetScale);
    mVolumetricFog = s.value("volumetricFog", mVolumetricFog);
    mFogDensity = s.value("fogDensity", mFogDensity);
    mBloom = s.value("bloom", mBloom);
    mBloomIterations = s.value("bloomIterations", mBloomIterations);
    mDoF = s.value("dof", mDoF);
    mDoFFocusDist = s.value("dofFocusDist", mDoFFocusDist);
    mDoFFocusRange = s.value("dofFocusRange", mDoFFocusRange);
    mDoFMaxBlur = s.value("dofMaxBlur", mDoFMaxBlur);
    mTAA = s.value("taa", mTAA);
    mMotionBlur = s.value("motionBlur", mMotionBlur);
    mMotionBlurScale = s.value("motionBlurScale", mMotionBlurScale);
    mMotionBlurSamples = s.value("motionBlurSamples", mMotionBlurSamples);
    mParticles = s.value("particles", mParticles);
    mSprites = s.value("sprites", mSprites);
    mRimLight = s.value("rimLight", mRimLight);
    mRimPower = s.value("rimPower", mRimPower);
    mRimIntensity = s.value("rimIntensity", mRimIntensity);
    mColorGrading = s.value("colorGrading", mColorGrading);
    mCGTemperature = s.value("cgTemperature", mCGTemperature);
    mCGTint = s.value("cgTint", mCGTint);
    mCGSaturation = s.value("cgSaturation", mCGSaturation);
    mCGContrast = s.value("cgContrast", mCGContrast);
    mCGBrightness = s.value("cgBrightness", mCGBrightness);
    mExposure = s.value("exposure", mExposure);
    mGIDiffuseIntensity = s.value("giDiffuseIntensity", mGIDiffuseIntensity);
    mGISpecularIntensity = s.value("giSpecularIntensity", mGISpecularIntensity);
    mBounceIterations = s.value("bounceIterations", mBounceIterations);
    mCelBands = s.value("celBands", mCelBands);
    mOutlineThickness = s.value("outlineThickness", mOutlineThickness);

    // Push all to renderer
    renderer.SetShadowsEnabled(mShadows);
    renderer.SetLocalLightsEnabled(mLocalLights);
    renderer.SetVXGIEnabled(mVXGI);
    renderer.SetSDFShadowsEnabled(mSDFShadows);
    renderer.SetHybridTracerEnabled(mHybridTracer);
    renderer.GetHybridTracer().SetContactShadowEnabled(mContactShadows);
    renderer.GetHybridTracer().SetSSREnabled(mSSR);
    renderer.GetHybridTracer().SetRaySortingEnabled(mRaySorting);
    renderer.GetHybridTracer().SetContactShadowLength(mContactShadowLength);
    renderer.GetHybridTracer().SetSSRMaxDistance(mSSRMaxDistance);
    renderer.GetDayNightCycle().SetEnabled(mDayNight);
    renderer.GetDayNightCycle().SetTimeOfDay(mTimeOfDay);
    renderer.GetDayNightCycle().SetTimeScale(mTimeScale);
    renderer.GetDayNightCycle().SetNightIntensityScale(mNightIntensity);
    renderer.SetTAASharpenStrength(mTAASharpen);
    renderer.SetCSMFadeEnabled(mCSMFade);
    renderer.SetNormalOffsetEnabled(mNormalOffset);
    renderer.SetNormalOffsetScale(mNormalOffsetScale);
    renderer.SetVolumetricFogEnabled(mVolumetricFog);
    renderer.SetFogDensity(mFogDensity);
    renderer.SetBloomEnabled(mBloom);
    renderer.SetBloomIterations(mBloomIterations);
    renderer.SetDoFEnabled(mDoF);
    renderer.SetDoFParams(mDoFFocusDist, mDoFFocusRange, mDoFMaxBlur);
    renderer.SetTAAEnabled(mTAA);
    renderer.SetMotionBlurEnabled(mMotionBlur);
    renderer.SetMotionBlurScale(mMotionBlurScale);
    renderer.SetMotionBlurSamples(mMotionBlurSamples);
    renderer.SetParticlesEnabled(mParticles);
    renderer.SetSpritesEnabled(mSprites);
    renderer.SetRimLightEnabled(mRimLight);
    renderer.SetRimLightPower(mRimPower);
    renderer.SetRimLightIntensity(mRimIntensity);
    renderer.SetColorGradingEnabled(mColorGrading);
    renderer.SetColorGradingTemperature(mCGTemperature);
    renderer.SetColorGradingTint(mCGTint);
    renderer.SetColorGradingSaturation(mCGSaturation);
    renderer.SetColorGradingContrast(mCGContrast);
    renderer.SetColorGradingBrightness(mCGBrightness);
    renderer.SetExposure(mExposure);
    renderer.SetGIDiffuseIntensity(mGIDiffuseIntensity);
    renderer.SetGISpecularIntensity(mGISpecularIntensity);
    renderer.SetBounceIterations(mBounceIterations);
    renderer.SetCelShadingBands(mCelBands);
    renderer.SetOutlineThickness(mOutlineThickness);
}
