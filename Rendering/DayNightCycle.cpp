#include "DayNightCycle.h"
#include <glm/gtc/constants.hpp>
#include <cmath>
#include <algorithm>

// Keyframes defining the look at each time of day
static const int NUM_KEYS = 5;

struct KeyFrame {
    float hour;
    glm::vec3 lightColor;
    float lightIntensity;
    glm::vec3 skyTint;
    glm::vec3 ambientColor;
    float sunPitch; // degrees above horizon
};

// Dawn -> Morning -> Noon -> Dusk -> Night
static const KeyFrame kKeyframes[NUM_KEYS] = {
    //  hour   lightColor                  intensity  skyTint                    ambientColor            pitch
    {  5.0f,  {1.0f, 0.45f, 0.2f},        0.8f,     {1.0f, 0.6f, 0.4f},      {0.08f, 0.06f, 0.1f},   5.0f  },  // Dawn
    {  8.0f,  {1.0f, 0.85f, 0.7f},        1.8f,     {1.0f, 0.9f, 0.85f},     {0.12f, 0.11f, 0.13f},  30.0f },  // Morning
    { 12.0f,  {1.0f, 0.98f, 0.95f},       2.5f,     {1.0f, 1.0f, 1.0f},      {0.15f, 0.15f, 0.15f},  80.0f },  // Noon
    { 18.0f,  {1.0f, 0.5f, 0.25f},        1.2f,     {1.0f, 0.55f, 0.35f},    {0.1f, 0.07f, 0.12f},   10.0f },  // Dusk
    { 22.0f,  {0.2f, 0.25f, 0.5f},        0.15f,    {0.05f, 0.05f, 0.12f},   {0.015f, 0.015f, 0.035f}, 45.0f },  // Night (moonlight)
};

static float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

static glm::vec3 LerpVec3(const glm::vec3& a, const glm::vec3& b, float t) {
    return a + (b - a) * t;
}

// Find the two keyframes surrounding the current hour and the interpolation factor
static void FindKeyframes(float hour, int& idxA, int& idxB, float& t) {
    // Wrap hour to [0, 24)
    while (hour < 0.0f) hour += 24.0f;
    while (hour >= 24.0f) hour -= 24.0f;

    // Find surrounding keyframes
    idxA = NUM_KEYS - 1;
    idxB = 0;

    for (int i = 0; i < NUM_KEYS; i++) {
        if (hour < kKeyframes[i].hour) {
            idxB = i;
            idxA = (i == 0) ? NUM_KEYS - 1 : i - 1;
            break;
        }
        if (i == NUM_KEYS - 1) {
            idxA = i;
            idxB = 0;
        }
    }

    float hourA = kKeyframes[idxA].hour;
    float hourB = kKeyframes[idxB].hour;

    // Handle wrap-around (e.g. 22:00 -> 5:00)
    float range = hourB - hourA;
    float pos = hour - hourA;
    if (range <= 0.0f) {
        range += 24.0f;
    }
    if (pos < 0.0f) {
        pos += 24.0f;
    }

    t = (range > 0.001f) ? pos / range : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
}

void DayNightCycle::Update(float deltaTime) {
    if (!mEnabled) return;

    // Advance time
    mTimeOfDay += mTimeScale * deltaTime;
    while (mTimeOfDay >= 24.0f) mTimeOfDay -= 24.0f;
    while (mTimeOfDay < 0.0f) mTimeOfDay += 24.0f;

    InterpolateKeyframes();
    CalculateSunDirection();
}

void DayNightCycle::InterpolateKeyframes() {
    int idxA, idxB;
    float t;
    FindKeyframes(mTimeOfDay, idxA, idxB, t);

    const auto& a = kKeyframes[idxA];
    const auto& b = kKeyframes[idxB];

    mLightColor = LerpVec3(a.lightColor, b.lightColor, t);
    mLightIntensity = Lerp(a.lightIntensity, b.lightIntensity, t);
    mSkyTint = LerpVec3(a.skyTint, b.skyTint, t);
    mAmbientColor = LerpVec3(a.ambientColor, b.ambientColor, t);

    // Night intensity scaling (C4): darken/brighten nighttime hours
    if (mNightIntensityScale != 1.0f) {
        float nightFactor = 0.0f;
        if (mTimeOfDay >= 21.0f || mTimeOfDay < 4.0f)
            nightFactor = 1.0f;
        else if (mTimeOfDay >= 19.0f)
            nightFactor = (mTimeOfDay - 19.0f) / 2.0f;
        else if (mTimeOfDay < 6.0f)
            nightFactor = 1.0f - (mTimeOfDay - 4.0f) / 2.0f;

        if (nightFactor > 0.0f) {
            float scale = glm::mix(1.0f, mNightIntensityScale, nightFactor);
            mLightIntensity *= scale;
            mAmbientColor *= scale;
            mSkyTint *= scale;
        }
    }

    // Store interpolated pitch for sun direction calculation
    float pitch = Lerp(a.sunPitch, b.sunPitch, t);
    // Store pitch temporarily for CalculateSunDirection
    mSunDirection.y = pitch; // will be overwritten
}

void DayNightCycle::CalculateSunDirection() {
    // Sun rotates around Y axis based on time of day
    // 6:00 = East (+X), 12:00 = South (-Z overhead), 18:00 = West (-X)
    float hourAngle = (mTimeOfDay - 6.0f) / 24.0f * glm::two_pi<float>();

    // Get interpolated pitch
    int idxA, idxB;
    float t;
    FindKeyframes(mTimeOfDay, idxA, idxB, t);
    float pitchDeg = Lerp(kKeyframes[idxA].sunPitch, kKeyframes[idxB].sunPitch, t);
    float pitchRad = glm::radians(pitchDeg);

    // Direction FROM the sun TO the scene (negated for light direction)
    float cosPitch = std::cos(pitchRad);
    mSunDirection = glm::vec3(
        -std::cos(hourAngle) * cosPitch,
        -std::sin(pitchRad),
        -std::sin(hourAngle) * cosPitch
    );
}
