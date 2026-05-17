#pragma once

#include <string>
#include <vector>

namespace scene { class Scene; }
class Renderer;
class Camera;

class DebugUI {
public:
    void Draw(scene::Scene* scene, Renderer& renderer, Camera& camera,
              float deltaTime, int viewportWidth, int windowWidth, int windowHeight,
              bool suppressConsoleOverlay = false);

    // Toast notifications (C3)
    void ShowToast(const std::string& msg, float duration = 2.0f);

    // Console content without panel chrome (for embedding in bottom panel)
    void DrawConsoleContent(float width, float height);

private:
    void DrawConsole(int viewportWidth, int windowHeight);
    void DrawStatsOverlay(Camera& camera, Renderer& renderer, float deltaTime, int viewportWidth);
    void DrawErrorBadge();
    void DrawToasts(float deltaTime);

    bool mShowGrid = false;
    bool mShowAABBs = false;
    bool mShowLightGizmos = true;

    // FPS tracking (smoothed)
    float mFpsAccum = 0.0f;
    int mFpsFrames = 0;
    float mFpsDisplay = 60.0f;
    float mMsDisplay = 16.0f;
    float mFpsTimer = 0.0f;

    // Toast notifications (C3)
    struct ToastNotification {
        std::string message;
        float timeRemaining;
    };
    std::vector<ToastNotification> mToasts;
};
