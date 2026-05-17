#include "DebugUI.h"
#include "../Core/Debug/DebugConsole.h"
#include "../Core/Debug/DebugDraw.h"
#include "../Core/Scene/Scene.h"
#include "../Core/ECS/Registry.h"
#include "../Core/ECS/CommonComponents.h"
#include "../Rendering/Renderer.h"
#include "../Core/Camera.h"
#include <FluentGUI.h>
#include <SDL3/SDL_scancode.h>

void DebugUI::Draw(scene::Scene* scene, Renderer& renderer, Camera& camera,
                   float deltaTime, int viewportWidth, int windowWidth, int windowHeight,
                   bool suppressConsoleOverlay) {
    using namespace FluentUI;
    auto* ctx = GetContext();
    if (!ctx) return;

    if (ctx->input.IsKeyPressed(SDL_SCANCODE_GRAVE)) {
        DebugConsole::Instance().Toggle();
    }

    // Queue debug gizmos
    auto& dd = DebugDraw::Instance();
    if (dd.IsEnabled() && scene) {
        if (mShowGrid) {
            dd.Grid(1.0f, 15, glm::vec3(0.25f));
        }

        auto& reg = scene->GetRegistry();

        if (mShowLightGizmos) {
            for (auto [entity, transform, pl] : reg.GetView<ecs::TransformComponent, ecs::PointLightComponent>()) {
                glm::vec3 pos = transform.GetWorldPosition();
                dd.Cross(pos, 0.3f, pl.color);
                dd.Sphere(pos, 0.15f, pl.color, 8);
            }
        }

        if (mShowAABBs) {
            for (auto [entity, transform, render] : reg.GetView<ecs::TransformComponent, ecs::RenderComponent>()) {
                if (!render.visible) continue;
                glm::vec3 halfSize = transform.scale * 0.5f;
                glm::vec3 pos = transform.GetWorldPosition();
                dd.AABB(pos - halfSize, pos + halfSize, glm::vec3(0.0f, 1.0f, 0.0f));
            }
        }
    }

    if (!suppressConsoleOverlay && DebugConsole::Instance().IsOpen()) {
        DrawConsole(viewportWidth, windowHeight);
    } else if (!DebugConsole::Instance().IsOpen()) {
        DrawErrorBadge();
    }

    DrawToasts(deltaTime);
    if (!suppressConsoleOverlay) {
        DrawStatsOverlay(camera, renderer, deltaTime, viewportWidth);
    }
}

void DebugUI::DrawConsoleContent(float width, float height) {
    using namespace FluentUI;
    auto& console = DebugConsole::Instance();
    auto& log = console.GetLog();

    if (BeginScrollView("ConsoleScroll", Vec2(width - 16.0f, height - 60.0f))) {
        for (size_t i = 0; i < log.size(); i++) {
            switch (log[i].level) {
            case DebugConsole::LogLevel::Warning:
                PushTextColor(Color(1.0f, 0.85f, 0.0f, 1.0f));
                Label(log[i].message, std::nullopt, TypographyStyle::Caption);
                PopTextColor();
                break;
            case DebugConsole::LogLevel::Error:
                PushTextColor(Color(1.0f, 0.3f, 0.3f, 1.0f));
                Label(log[i].message, std::nullopt, TypographyStyle::Caption);
                PopTextColor();
                break;
            default:
                Label(log[i].message, std::nullopt, TypographyStyle::Caption);
                break;
            }
        }
        EndScrollView();
    }

    Spacing(4.0f);

    auto& inputBuf = console.GetInputBuffer();
    TextInput("##cmd", &inputBuf, width - 80.0f, false, std::nullopt, "Type command...");

    SameLine();
    if (Button("Run", Vec2(50.0f, 28.0f))) {
        if (!inputBuf.empty()) {
            console.Execute(inputBuf);
            inputBuf.clear();
        }
    }
}

void DebugUI::DrawConsole(int viewportWidth, int windowHeight) {
    using namespace FluentUI;

    float consoleWidth = static_cast<float>(viewportWidth);
    float consoleHeight = 300.0f;
    float consoleY = static_cast<float>(windowHeight) - consoleHeight;

    if (BeginPanel("ConsoleOverlay", Vec2(consoleWidth, consoleHeight), false,
                   true, 0.85f, Vec2(0.0f, consoleY), consoleHeight)) {
        DrawConsoleContent(consoleWidth, consoleHeight);
    }
    EndPanel();
}

void DebugUI::DrawStatsOverlay(Camera& camera, Renderer& renderer, float deltaTime, int viewportWidth) {
    using namespace FluentUI;

    if (DebugConsole::Instance().IsOpen()) return;

    // Smooth FPS display (update every 0.5s)
    mFpsAccum += deltaTime;
    mFpsFrames++;
    mFpsTimer += deltaTime;
    if (mFpsTimer >= 0.5f) {
        mFpsDisplay = static_cast<float>(mFpsFrames) / mFpsAccum;
        mMsDisplay = (mFpsAccum / mFpsFrames) * 1000.0f;
        mFpsAccum = 0.0f;
        mFpsFrames = 0;
        mFpsTimer = 0.0f;
    }

    // Compact stats line (top-left, no panel)
    char statsBuf[256];
    snprintf(statsBuf, sizeof(statsBuf),
             "%.0f FPS (%.1fms) | Pos: (%.1f, %.1f, %.1f)",
             mFpsDisplay, mMsDisplay,
             camera.Position.x, camera.Position.y, camera.Position.z);

    auto* ctx = FluentUI::GetContext();
    if (ctx) {
        ctx->renderer.DrawText(
            Vec2(10.0f, 52.0f), statsBuf,
            Color(0.8f, 0.8f, 0.8f, 0.5f), 12.0f);
    }
}

void DebugUI::DrawErrorBadge() {
    auto& log = DebugConsole::Instance().GetLog();
    int errors = 0;
    for (const auto& entry : log) {
        if (entry.level == DebugConsole::LogLevel::Error) errors++;
    }
    if (errors > 0) {
        auto* ctx = FluentUI::GetContext();
        if (ctx) {
            char badge[32];
            snprintf(badge, sizeof(badge), "%d error%s", errors, errors > 1 ? "s" : "");
            ctx->renderer.DrawRectFilled(
                FluentUI::Vec2(6.0f, 28.0f), FluentUI::Vec2(80.0f, 18.0f),
                FluentUI::Color(0.8f, 0.1f, 0.1f, 0.7f), 4.0f);
            ctx->renderer.DrawText(
                FluentUI::Vec2(10.0f, 30.0f), badge,
                FluentUI::Color(1.0f, 1.0f, 1.0f, 0.9f), 11.0f);
        }
    }
}

void DebugUI::ShowToast(const std::string& msg, float duration) {
    mToasts.push_back({msg, duration});
}

void DebugUI::DrawToasts(float deltaTime) {
    auto* ctx = FluentUI::GetContext();
    if (!ctx || mToasts.empty()) return;

    float y = 70.0f;
    for (int i = static_cast<int>(mToasts.size()) - 1; i >= 0; --i) {
        auto& t = mToasts[i];
        t.timeRemaining -= deltaTime;
        if (t.timeRemaining <= 0) {
            mToasts.erase(mToasts.begin() + i);
            continue;
        }
        float alpha = std::min(1.0f, t.timeRemaining / 0.4f);
        ctx->renderer.DrawText(
            FluentUI::Vec2(10.0f, y), t.message,
            FluentUI::Color(0.4f, 1.0f, 0.4f, alpha * 0.9f), 12.0f);
        y += 18.0f;
    }
}
