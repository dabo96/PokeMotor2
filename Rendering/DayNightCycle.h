#pragma once
#include <glm/glm.hpp>

class DayNightCycle {
public:
    DayNightCycle() = default;

    void Update(float deltaTime);

    // Time control (0-24 hours)
    void SetTimeOfDay(float hours) { mTimeOfDay = hours; }
    float GetTimeOfDay() const { return mTimeOfDay; }
    void SetTimeScale(float scale) { mTimeScale = scale; }
    float GetTimeScale() const { return mTimeScale; }

    // Results (updated each frame by Update)
    glm::vec3 GetSunDirection() const { return mSunDirection; }
    glm::vec3 GetLightColor() const { return mLightColor; }
    float GetLightIntensity() const { return mLightIntensity; }
    glm::vec3 GetSkyTint() const { return mSkyTint; }
    glm::vec3 GetAmbientColor() const { return mAmbientColor; }

    bool IsEnabled() const { return mEnabled; }
    void SetEnabled(bool enabled) { mEnabled = enabled; }

    // Night intensity scale (C4)
    void SetNightIntensityScale(float s) { mNightIntensityScale = s; }
    float GetNightIntensityScale() const { return mNightIntensityScale; }

private:
    bool mEnabled = false;
    float mTimeOfDay = 10.0f;    // start at 10 AM
    float mTimeScale = 1.0f;     // 1.0 = 1 game hour per real second
    float mNightIntensityScale = 1.0f;  // multiplier for nighttime values

    // Computed each frame
    glm::vec3 mSunDirection{-0.5f, -1.0f, -0.3f};
    glm::vec3 mLightColor{1.0f};
    float mLightIntensity = 2.0f;
    glm::vec3 mSkyTint{1.0f};
    glm::vec3 mAmbientColor{0.15f};

    // Interpolation helpers
    struct TimeKey {
        float hour;
        glm::vec3 lightColor;
        float lightIntensity;
        glm::vec3 skyTint;
        glm::vec3 ambientColor;
        float sunPitch; // angle above horizon in degrees
    };

    void CalculateSunDirection();
    void InterpolateKeyframes();
};
