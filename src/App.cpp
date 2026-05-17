#include "App.h"
#include "../Game/EditorIcons.h"
#include "../Game/TestScene.h"
#include "../Game/Route1Scene.h"
#include "../Game/Route2Scene.h"
#include "../Game/RayTraceTestScene.h"
#include "../Rendering/Primitives.h"
// NOTE: TestScene/Route1Scene/Route2Scene includes kept for backward compatibility.
// Once JSON scenes in Assets/Scenes/ are verified, these can be removed along with
// the fallback registration below.
#include "../Rendering/Model.h"
#include "../Core/ECS/CommonComponents.h"
#include "../Core/Physics/Shapes.h"
#include "../Core/Scripting/ScriptEngine.h"
#include "../Core/Input/InputSystem.h"
#include "../Core/Pokemon/PokemonDB.h"
#include "../Core/Pokemon/PlayerTeam.h"
#include "../Core/GameUI/GameUI.h"
#include "../Core/Persistence/FileSystemManager.h"
#include "../Core/Persistence/ConfigManager.h"
#include <FluentGUI.h>
#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <ctime>
#include <algorithm>

App::App(const char* title, int width, int height)
    : mWindow(title, width, height)
    , mCamera(glm::vec3(0.0f, 2.0f, 5.0f))
    , mWidth(width)
    , mHeight(height)
{
    // Get actual window size (may differ from requested if maximized)
    mWidth = mWindow.getWidth();
    mHeight = mWindow.getHeight();

    mLayout.Recalculate(mWidth, mHeight);
    mRenderer.Init(mLayout.viewportW, mLayout.viewportH);
    mRenderer.SetViewportOffset(mLayout.viewportX, mHeight - mLayout.viewportY - mLayout.viewportH);
    mEditorUI.SetRendererUI(&mRendererUI);

    // Register scenes: C++ fallbacks first, then JSON overrides
    auto& sm = scene::SceneManager::Instance();

    // Fallback C++ scene classes (remove once all scenes are exported to JSON)
    sm.RegisterScene("TestScene", []() { return std::make_shared<TestScene>(); });
    sm.RegisterScene("Route1", []() { return std::make_shared<Route1Scene>(); });
    sm.RegisterScene("Route2", []() { return std::make_shared<Route2Scene>(); });
    sm.RegisterScene("RayTraceTest", []() { return std::make_shared<RayTraceTestScene>(); });

    // JSON scenes override C++ classes with the same name
    sm.ScanSceneDirectory("Assets/Scenes");

    sm.ChangeScene("RayTraceTest");
    // Apply the pending transition immediately
    sm.Update(0.0f);

    // Load environment HDR for IBL (after scene is active so we can read its path)
    auto* activeScene = sm.GetActiveScene();
    if (activeScene && !activeScene->hdrEnvironmentPath.empty()) {
        mRenderer.LoadEnvironment(activeScene->hdrEnvironmentPath);
    }

    // Apply any renderer settings the scene declared (e.g. test scenes that
    // pre-enable specific pipeline toggles).
    if (activeScene && !activeScene->rendererSettings.empty()) {
        mRendererUI.ApplySettings(activeScene->rendererSettings, mRenderer);
    }

    // Enable Day/Night Cycle (accelerated for demo: 1 real sec = 1 game hour)
    mRenderer.GetDayNightCycle().SetEnabled(true);
    mRenderer.GetDayNightCycle().SetTimeOfDay(10.0f); // start at 10 AM
    mRenderer.GetDayNightCycle().SetTimeScale(1.0f);  // 1 hour per second

    // Initialize FluentUI sharing the engine's existing GL context
    auto* ctx = FluentUI::CreateContext(mWindow.GetSDLWindow(), SDL_GL_GetCurrentContext());
    if (ctx) {
        ctx->style = FluentUI::GetEditorDarkStyle();
        ctx->renderer.SetViewport(mWidth, mHeight);
        // Load Lucide icon font for editor UI
        if (EditorIcons::Init(ctx->renderer)) {
            std::cout << "FluentUI initialized (with Lucide icons)." << std::endl;
        } else {
            std::cout << "FluentUI initialized (icon font failed to load)." << std::endl;
        }
    }

    // Initialize input system (sets up default WASD/action key bindings)
    InputSystem::Instance().Init();

    // Initialize persistence systems (before scripting, so Lua bindings work immediately)
    persistence::FileSystemManager::Instance().SetBasePath(".");
    persistence::ConfigManager::Instance().Init(".");

    // Initialize scripting engine
    auto& scriptEngine = scripting::ScriptEngine::Instance();
    scriptEngine.Init();
    scriptEngine.SetCamera(&mCamera);
    scriptEngine.SetCameraController(&mCameraController);
    if (activeScene) {
        scriptEngine.SetRegistry(&activeScene->GetRegistry());
        scriptEngine.SetCollisionSystem(&activeScene->GetCollisionSystem());
        mScriptSystem.Init(activeScene->GetRegistry());
    }

    // Initialize Lua BattleManager (Pokemon data + battle logic lives in Lua)
    {
        auto& lua = scriptEngine.GetLuaState();
        // Add Assets/Scripts to Lua package path
        std::string currentPath = lua["package"]["path"].get<std::string>();
        lua["package"]["path"] = "Assets/Scripts/?.lua;" + currentPath;

        auto result = lua.safe_script(R"(
            BattleManager = require('BattleManager')
            if BattleManager and BattleManager.Init then
                BattleManager.Init()
                print("[Lua] BattleManager initialized successfully")
            else
                print("[Lua] ERROR: BattleManager failed to load")
            end
            DialogueUI = require('DialogueUI')
            HUD = require('HUD')
        )", sol::script_pass_on_error);
        if (!result.valid()) {
            sol::error err = result;
            std::cerr << "[App] BattleManager init error: " << err.what() << std::endl;
        }
    }

    // Register "lua" command in debug console (execute arbitrary Lua code)
    DebugConsole::Instance().RegisterCommand("lua", "Execute Lua code: lua <code>",
        [](const std::vector<std::string>& args) -> std::string {
            if (args.empty()) return "Usage: lua <code>";
            // Join all args back into a single string
            std::string code;
            for (size_t i = 0; i < args.size(); i++) {
                if (i > 0) code += " ";
                code += args[i];
            }
            auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
            auto result = lua.safe_script(code, sol::script_pass_on_error);
            if (!result.valid()) {
                sol::error err = result;
                return std::string("[Lua Error] ") + err.what();
            }
            return "";
        });

    // Initialize audio system
    audio::AudioManager::Instance().Init();

    // Subscribe to trigger events (zone transitions + NPC interaction zones)
    mTriggerListenerID = events::EventBus::Instance().Subscribe<events::TriggerEvent>(
        [this](const events::TriggerEvent& evt) {
            // Ignore trigger events when not playing (prevents crashes during scene transitions)
            if (mEditorMode != EditorMode::Playing) return;

            auto* scene = scene::SceneManager::Instance().GetActiveScene();
            if (!scene) return;
            auto& reg = scene->GetRegistry();

            // Zone transitions (only during play, disabled during battle)
            if (evt.entered && mEditorMode == EditorMode::Playing &&
                mFadeState == FadeState::None && !mInBattle) {
                if (reg.HasComponent<ecs::ZoneTransitionComponent>(evt.trigger)) {
                    auto& zt = reg.GetComponent<ecs::ZoneTransitionComponent>(evt.trigger);
                    scene::TransitionConfig config;
                    config.type = static_cast<scene::TransitionType>(zt.transitionType);
                    config.duration = zt.transitionDuration;
                    if (!zt.targetSpawnId.empty()) {
                        StartTransition(zt.targetScene, zt.targetSpawnId, config);
                    } else {
                        StartTransition(zt.targetScene, zt.spawnPosition, config);
                    }
                }
            }

            // NPC interaction zones
            if (reg.HasComponent<ecs::DialogueComponent>(evt.trigger)) {
                mNearbyNPC = evt.entered ? evt.trigger : ecs::NULL_ENTITY;
            }

            // Tall grass zones → forward to Lua BattleManager
            if (reg.HasComponent<ecs::TagComponent>(evt.trigger)) {
                auto& tag = reg.GetComponent<ecs::TagComponent>(evt.trigger);
                if (tag.name.find("TallGrass") != std::string::npos) {
                    auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
                    sol::table bm = lua["BattleManager"];
                    if (bm.valid()) {
                        sol::protected_function fn = bm["SetInGrass"];
                        if (fn.valid()) fn(evt.entered);
                    }
                }
            }
        }
    );

    // Initialize debug draw
    DebugDraw::Instance().Init();

    // Start in editor mode (mouse free) — press F5 to play, ESC to stop
    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), false);
    mMouseCaptured = false;
    mEditorMode = EditorMode::Editor;

    //Start capturing keyboard for UI toggle (Tab) and debug console (backtick)
    SDL_StartTextInput(mWindow.GetSDLWindow());

    std::cout << "PokeMotor initialized successfully." << std::endl;
    std::cout << "OpenGL Version: " << glGetString(GL_VERSION) << std::endl;
    std::cout << "GPU: " << glGetString(GL_RENDERER) << std::endl;
}

App::~App() {
    if (mTriggerListenerID != 0)
        events::EventBus::Instance().Unsubscribe(mTriggerListenerID);
    DebugDraw::Instance().Shutdown();
    audio::AudioManager::Instance().Shutdown();
    FluentUI::DestroyContext();
    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), false);
}

void App::Run() {
    while (mRunning && mWindow.IsRunning()) {
        float currentTime = SDL_GetTicks() / 1000.0f;
        float deltaTime = currentTime - mLastFrameTime;
        mLastFrameTime = currentTime;

        // Cap delta time to prevent spiral of death
        if (deltaTime > 0.1f) deltaTime = 0.1f;
        mDeltaTime = deltaTime;

        ProcessEvents();
        Update(deltaTime);
        Render();
        RenderUI();

        SDL_GL_SwapWindow(mWindow.GetSDLWindow());
    }
}

void App::ProcessEvents() {
    // Update FluentUI input state
    auto* ctx = FluentUI::GetContext();
    if (ctx) {
        ctx->input.Update(mWindow.GetSDLWindow());
    }

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        // Forward events to FluentUI when not in play mode,
        // BUT skip forwarding when right-click dragging in viewport (camera control)
        if (ctx && mEditorMode != EditorMode::Playing && !mRightMouseDown) {
            ctx->input.ProcessEvent(event);
        }

        // Forward events to GameUI (text input, key editing, scroll)
        GameUI::Instance().ProcessEvent(event);

        switch (event.type) {
            case SDL_EVENT_QUIT:
                mRunning = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                // F5: Play/Stop toggle
                if (event.key.key == SDLK_F5 && !event.key.repeat) {
                    if (mEditorMode == EditorMode::Editor)
                        EnterPlayMode();
                    else
                        ExitPlayMode();
                }
                // F6: Pause/Resume toggle
                if (event.key.key == SDLK_F6 && !event.key.repeat) {
                    TogglePause();
                }
                // ESC: Stop if playing/paused
                if (event.key.key == SDLK_ESCAPE && !event.key.repeat) {
                    if (mEditorMode != EditorMode::Editor)
                        ExitPlayMode();
                }
                // Forward Tab key to FluentUI even when captured (for UI toggle)
                if (ctx && event.key.scancode == SDL_SCANCODE_TAB) {
                    ctx->input.ProcessEvent(event);
                }
                // Forward backtick for debug console toggle
                if (ctx && event.key.scancode == SDL_SCANCODE_GRAVE) {
                    ctx->input.ProcessEvent(event);
                }
                // Gizmo mode switching (only when not playing, not during camera drag)
                if (mEditorMode != EditorMode::Playing && !mRightMouseDown && !event.key.repeat) {
                    if (event.key.scancode == SDL_SCANCODE_W)
                        TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Translate);
                    if (event.key.scancode == SDL_SCANCODE_E)
                        TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Rotate);
                    if (event.key.scancode == SDL_SCANCODE_R)
                        TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Scale);
                }
                break;
            case SDL_EVENT_KEY_UP:
                // Forward key up for Tab and backtick to FluentUI
                if (ctx && (event.key.scancode == SDL_SCANCODE_TAB ||
                            event.key.scancode == SDL_SCANCODE_GRAVE)) {
                    ctx->input.ProcessEvent(event);
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (mEditorMode != EditorMode::Playing) {
                    float mx = event.button.x;
                    float my = event.button.y;
                    bool uiCapture = FluentUI::WantCaptureMouse();

                    if (event.button.button == SDL_BUTTON_RIGHT && IsMouseInViewport(mx, my)) {
                        mRightMouseDown = true;
                    }
                    if (event.button.button == SDL_BUTTON_LEFT && IsMouseInViewport(mx, my) && !uiCapture) {
                        auto& gizmo = TransformGizmo::Instance();
                        float vmx = mx - static_cast<float>(mLayout.viewportX);
                        float vmy = my - static_cast<float>(mLayout.viewportY);
                        bool gizmoHit = gizmo.OnMouseDown(vmx, vmy, mLayout.viewportW, mLayout.viewportH, mCamera);
                        if (gizmoHit) {
                            mLeftMouseDown = true;
                        } else {
                            PickEntity(vmx, vmy);
                        }
                    }
                }
                break;

            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_RIGHT) {
                    mRightMouseDown = false;
                }
                if (event.button.button == SDL_BUTTON_LEFT) {
                    if (mLeftMouseDown) {
                        TransformGizmo::Instance().OnMouseUp();
                        mLeftMouseDown = false;
                    }
                }
                break;

            case SDL_EVENT_MOUSE_MOTION:
                InputSystem::Instance().ProcessEvent(event);
                // Skip one stale mouse event after mode switch (relative→normal generates big delta)
                if (mSkipNextMouseMotion) { mSkipNextMouseMotion = false; break; }
                if (mEditorMode == EditorMode::Playing && mInBattle) break; // Lock camera during battle
                if (mEditorMode == EditorMode::Playing) {
                    float mx = event.motion.xrel;
                    float my = event.motion.yrel;
                    const float maxDelta = 150.0f;
                    if (std::abs(mx) < maxDelta && std::abs(my) < maxDelta) {
                        mThirdPersonCamera.ProcessMouseMovement(mx, my);
                    }
                } else if (mLeftMouseDown && TransformGizmo::Instance().IsDragging()) {
                    TransformGizmo::Instance().OnMouseDrag(
                        event.motion.x - static_cast<float>(mLayout.viewportX),
                        event.motion.y - static_cast<float>(mLayout.viewportY),
                        mLayout.viewportW, mLayout.viewportH, mCamera);
                } else if (mRightMouseDown) {
                    float mx = event.motion.xrel;
                    float my = event.motion.yrel;
                    const float maxDelta = 150.0f;
                    if (std::abs(mx) < maxDelta && std::abs(my) < maxDelta) {
                        mCamera.ProcessMouseMovement(mx, -my);
                    }
                }
                break;

            case SDL_EVENT_MOUSE_WHEEL: {
                InputSystem::Instance().ProcessEvent(event);
                float mx, my;
                SDL_GetMouseState(&mx, &my);
                if (mEditorMode == EditorMode::Playing) {
                    mThirdPersonCamera.ProcessMouseScroll(event.wheel.y);
                } else if (IsMouseInViewport(mx, my)) {
                    mCamera.ProcessMouseScroll(event.wheel.y);
                }
                break;
            }

            case SDL_EVENT_WINDOW_RESIZED: {
                int w = event.window.data1;
                int h = event.window.data2;
                if (w > 0 && h > 0) {
                    mWidth = w;
                    mHeight = h;
                    mLayout.Recalculate(w, h);
                    mRenderer.Resize(mLayout.viewportW, mLayout.viewportH);
                    mRenderer.SetViewportOffset(mLayout.viewportX, h - mLayout.viewportY - mLayout.viewportH);
                    if (ctx) {
                        ctx->renderer.SetViewport(w, h);
                    }
                }
                break;
            }

            // Gamepad events → InputSystem
            case SDL_EVENT_GAMEPAD_ADDED:
            case SDL_EVENT_GAMEPAD_REMOVED:
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                InputSystem::Instance().ProcessEvent(event);
                break;
        }
    }

    // Camera keyboard: only when not playing, while right-click dragging
    // In play mode, WASD goes to scripts via InputSystem
    if (mEditorMode != EditorMode::Playing && mRightMouseDown) {
        const bool* keyState = SDL_GetKeyboardState(nullptr);
        float deltaTime = 1.0f / 60.0f;
        if (keyState[SDL_SCANCODE_W]) mCamera.ProcessKeyboard(FORWARD, deltaTime);
        if (keyState[SDL_SCANCODE_S]) mCamera.ProcessKeyboard(BACKWARD, deltaTime);
        if (keyState[SDL_SCANCODE_A]) mCamera.ProcessKeyboard(LEFT, deltaTime);
        if (keyState[SDL_SCANCODE_D]) mCamera.ProcessKeyboard(RIGHT, deltaTime);
        if (keyState[SDL_SCANCODE_SPACE]) mCamera.ProcessKeyboard(UP, deltaTime);
        if (keyState[SDL_SCANCODE_LSHIFT]) mCamera.ProcessKeyboard(DOWN, deltaTime);
    }

    // Update InputSystem for Lua scripts
    InputSystem::Instance().Update();

    // Right stick → camera (play mode only, not during battle)
    if (mEditorMode == EditorMode::Playing && !mInBattle) {
        auto& input = InputSystem::Instance();
        if (input.IsGamepadConnected()) {
            glm::vec2 rs = input.GetRightStick();
            if (rs.x != 0.0f || rs.y != 0.0f) {
                const float sensitivity = 5.0f;
                mThirdPersonCamera.ProcessMouseMovement(rs.x * sensitivity, rs.y * sensitivity);
            }
        }
    }
}

bool App::IsMouseInViewport(float mx, float my) const {
    return mx >= static_cast<float>(mLayout.viewportX) &&
           mx <  static_cast<float>(mLayout.viewportX + mLayout.viewportW) &&
           my >= static_cast<float>(mLayout.viewportY) &&
           my <  static_cast<float>(mLayout.viewportY + mLayout.viewportH);
}

void App::PickEntity(float mouseX, float mouseY) {
    auto* activeScene = scene::SceneManager::Instance().GetActiveScene();
    if (!activeScene) return;

    auto& reg = activeScene->GetRegistry();

    // --- GPU picking: read world position from G-Buffer at click pixel ---
    // The G-Buffer position texture contains the world-space position of the
    // closest rendered surface at each pixel (from the previous frame's geometry pass).
    auto& gBuffer = mRenderer.GetGBuffer();
    int gbW = gBuffer.GetWidth();
    int gbH = gBuffer.GetHeight();
    int px = static_cast<int>(mouseX);
    int py = gbH - 1 - static_cast<int>(mouseY); // GL is bottom-up
    glm::vec3 clickWorldPos(0.0f);
    bool hitSurface = false;

    GLuint gPosTex = gBuffer.GetPositionTexture();
    if (gPosTex != 0 && px >= 0 && px < gbW && py >= 0 && py < gbH) {
        float pixel[4];
        glBindTexture(GL_TEXTURE_2D, gPosTex);
        // Read a single pixel using a temporary FBO for glReadPixels
        GLuint readFBO = 0;
        glGenFramebuffers(1, &readFBO);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, readFBO);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gPosTex, 0);
        glReadPixels(px, py, 1, 1, GL_RGBA, GL_FLOAT, pixel);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &readFBO);
        glBindTexture(GL_TEXTURE_2D, 0);

        clickWorldPos = glm::vec3(pixel[0], pixel[1], pixel[2]);
        // Position (0,0,0) with alpha 0 typically means sky/empty — check distance from origin
        hitSurface = (glm::length(clickWorldPos) > 0.01f || pixel[3] > 0.0f);
    }

    ecs::Entity closest = ecs::NULL_ENTITY;

    if (hitSurface) {
        // Find entity whose AABB contains the clicked world point, or nearest entity center
        float closestDist = 1e30f;

        for (auto [entity, transform] : reg.GetView<ecs::TransformComponent>()) {
            glm::vec3 worldPos = transform.GetWorldPosition();

            if (reg.HasComponent<ecs::RenderComponent>(entity)) {
                auto& render = reg.GetComponent<ecs::RenderComponent>(entity);
                if (render.model) {
                    // World-space AABB
                    glm::vec3 scaledMin = render.model->aabbMin * transform.scale;
                    glm::vec3 scaledMax = render.model->aabbMax * transform.scale;
                    glm::vec3 wMin = glm::min(scaledMin, scaledMax) + worldPos;
                    glm::vec3 wMax = glm::max(scaledMin, scaledMax) + worldPos;
                    // Expand slightly for tolerance
                    wMin -= 0.1f;
                    wMax += 0.1f;

                    // Check if click point is inside AABB
                    if (clickWorldPos.x >= wMin.x && clickWorldPos.x <= wMax.x &&
                        clickWorldPos.y >= wMin.y && clickWorldPos.y <= wMax.y &&
                        clickWorldPos.z >= wMin.z && clickWorldPos.z <= wMax.z) {
                        // Point is inside — use distance to AABB center for priority
                        glm::vec3 aabbCenter = (wMin + wMax) * 0.5f;
                        float dist = glm::distance(clickWorldPos, aabbCenter);
                        if (dist < closestDist) {
                            closestDist = dist;
                            closest = entity;
                        }
                    }
                } else {
                    float maxScale = std::max({transform.scale.x, transform.scale.y, transform.scale.z});
                    float radius = std::max(maxScale * 0.5f, 0.3f);
                    float dist = glm::distance(clickWorldPos, worldPos);
                    if (dist < radius && dist < closestDist) {
                        closestDist = dist;
                        closest = entity;
                    }
                }
            } else if (reg.HasComponent<ecs::SpriteComponent>(entity)) {
                auto& sprite = reg.GetComponent<ecs::SpriteComponent>(entity);
                glm::vec3 center = worldPos + glm::vec3(0.0f, sprite.size.y * 0.5f, 0.0f);
                float radius = std::max(glm::length(sprite.size) * 0.5f, 0.3f);
                float dist = glm::distance(clickWorldPos, center);
                if (dist < radius && dist < closestDist) {
                    closestDist = dist;
                    closest = entity;
                }
            } else {
                float dist = glm::distance(clickWorldPos, worldPos);
                if (dist < 0.5f && dist < closestDist) {
                    closestDist = dist;
                    closest = entity;
                }
            }
        }
    }

    mEditorUI.SetSelectedEntity(closest);
}

void App::Update(float deltaTime) {
    // Game time: only advances when Playing (not in Editor or Paused)
    float gameDt = (mEditorMode == EditorMode::Playing) ? deltaTime : 0.0f;

    if (mEditorMode == EditorMode::Playing)
        UpdateTransition(gameDt);

    auto& sm = scene::SceneManager::Instance();
    // Scene physics: only during Playing and not in battle
    float sceneDt = (mEditorMode == EditorMode::Playing && !mInBattle) ? gameDt : 0.0f;
    sm.Update(sceneDt);

    // Sync transform gizmo with selected entity (always, all modes)
    {
        auto& gizmo = TransformGizmo::Instance();
        ecs::Entity selected = mEditorUI.GetSelectedEntity();
        auto* gizmoScene = sm.GetActiveScene();
        if (selected != ecs::NULL_ENTITY && gizmoScene) {
            auto& reg = gizmoScene->GetRegistry();
            if (reg.IsAlive(selected) && reg.HasComponent<ecs::TransformComponent>(selected)) {
                auto& t = reg.GetComponent<ecs::TransformComponent>(selected);
                if (gizmo.IsDragging()) {
                    t.position = gizmo.GetPosition();
                    t.rotation = gizmo.GetRotation();
                    t.scale = gizmo.GetScale();
                    t.worldMatrix = t.GetMatrix();
                } else {
                    gizmo.SetTarget(selected, t.GetWorldPosition(), t.rotation, t.scale);
                }
            } else {
                gizmo.ClearTarget();
            }
        } else {
            gizmo.ClearTarget();
        }
    }

    // Game logic only runs during Playing mode
    if (mEditorMode == EditorMode::Playing) {
        // Lua BattleManager update (handles encounters, battle logic, fade)
        {
            auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
            sol::table bm = lua["BattleManager"];
            if (bm.valid()) {
                auto callBM = [&](const char* fnName, float arg) {
                    sol::protected_function fn = bm[fnName];
                    if (fn.valid()) {
                        auto res = fn(arg);
                        if (!res.valid()) {
                            sol::error err = res;
                            std::cerr << "[BattleManager." << fnName << "] " << err.what() << std::endl;
                        }
                    }
                };

                // Try encounter
                if (!mDialogueActive)
                    callBM("TryEncounter", gameDt);
                // Update battle state
                callBM("Update", gameDt);
                // Update post-battle fade in
                callBM("UpdateFadeIn", gameDt);
                // Get fade opacity and apply to renderer
                sol::protected_function getFade = bm["GetFadeOpacity"];
                if (getFade.valid()) {
                    auto result = getFade();
                    if (result.valid()) {
                        float fade = result.get<float>();
                        if (fade > 0.001f || mInBattle) mRenderer.SetFade(fade);
                    }
                }
                // Check if battle is active
                bool wasBattle = mInBattle;
                mInBattle = bm["active"].get_or(false);

                // Release/recapture mouse cursor on battle state change
                if (mInBattle && !wasBattle) {
                    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), false);
                    mMouseCaptured = false;
                    mSkipNextMouseMotion = true;
                } else if (!mInBattle && wasBattle) {
                    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), true);
                    mMouseCaptured = true;
                    mSkipNextMouseMotion = true;
                }
            }
        }

        // Skip overworld scripts during battle
        if (mInBattle) {
            audio::AudioManager::Instance().Update(deltaTime);
            return;
        }

        // Dialogue interaction
        UpdateDialogue();

        // Update scripts (skip during dialogue to freeze player)
        auto* activeScene = sm.GetActiveScene();
        if (activeScene) {
            auto& scriptEngine = scripting::ScriptEngine::Instance();
            scriptEngine.SetDeltaTime(gameDt);
            scriptEngine.SetRegistry(&activeScene->GetRegistry());
            scriptEngine.SetCollisionSystem(&activeScene->GetCollisionSystem());
            if (!mDialogueActive)
                mScriptSystem.Update(activeScene->GetRegistry(), gameDt);

            // Camera controller update (shake, tweens, paths)
            mCameraController.Update(deltaTime);

            // Apply distance tween to ThirdPersonCamera
            if (mCameraController.IsDistTweenActive())
                mThirdPersonCamera.mDistance = mCameraController.GetTweenedDistance();

            // Camera mode handling
            auto& reg = activeScene->GetRegistry();
            glm::vec3 playerPos{0.0f};
            for (auto [entity, cam, transform] :
                 reg.GetView<ecs::ThirdPersonCameraComponent, ecs::TransformComponent>()) {
                playerPos = transform.GetWorldPosition();

                switch (mCameraController.GetMode()) {
                    case CameraController::Mode::ThirdPerson: {
                        mThirdPersonCamera.mDistance = mCameraController.IsDistTweenActive()
                            ? mCameraController.GetTweenedDistance() : cam.distance;
                        mThirdPersonCamera.mMinDistance = cam.minDistance;
                        mThirdPersonCamera.mMaxDistance = cam.maxDistance;
                        mThirdPersonCamera.mHeightOffset = cam.heightOffset;
                        mThirdPersonCamera.mSmoothSpeed = cam.smoothSpeed;
                        mThirdPersonCamera.mMouseSensitivity = cam.mouseSensitivity;
                        mThirdPersonCamera.mScrollSensitivity = cam.scrollSensitivity;
                        mThirdPersonCamera.mMinPitch = cam.minPitch;
                        mThirdPersonCamera.mMaxPitch = cam.maxPitch;
                        mThirdPersonCamera.mFOV = cam.fov;
                        mThirdPersonCamera.mCollisionOffset = cam.collisionOffset;

                        mThirdPersonCamera.SetTarget(playerPos);
                        mThirdPersonCamera.Update(gameDt,
                            activeScene->GetCollisionSystem().GetTerrain(),
                            &activeScene->GetCollisionSystem(), &reg);

                        mCamera.Position = mThirdPersonCamera.GetPosition();
                        mCamera.Front = mThirdPersonCamera.GetFront();
                        break;
                    }
                    case CameraController::Mode::Fixed: {
                        mCamera.Position = mCameraController.GetFixedPosition();
                        glm::vec3 dir = glm::normalize(mCameraController.GetFixedLookAt() - mCamera.Position);
                        mCamera.Front = dir;
                        break;
                    }
                    case CameraController::Mode::Follow: {
                        mCamera.Position = playerPos + mCameraController.GetFollowOffset();
                        mCamera.Front = glm::normalize(playerPos - mCamera.Position);
                        break;
                    }
                    case CameraController::Mode::Cinematic: {
                        if (mCameraController.IsPathActive()) {
                            mCamera.Position = mCameraController.GetPathPosition();
                            glm::vec3 lookAt = mCameraController.GetPathLookAt();
                            mCamera.Front = glm::normalize(lookAt - mCamera.Position);
                        }
                        break;
                    }
                }
                break; // Only one camera entity
            }

            // Apply camera shake offset
            mCamera.Position += mCameraController.GetShakeOffset();

            // Apply FOV tween override
            float fovOverride = mCameraController.GetFOVOverride();
            mCamera.Zoom = (fovOverride > 0.0f) ? fovOverride : mThirdPersonCamera.GetFOV();

            // Recalculate derived vectors
            mCamera.Right = glm::normalize(glm::cross(mCamera.Front, mCamera.WorldUp));
            mCamera.Up = glm::normalize(glm::cross(mCamera.Right, mCamera.Front));
        }
    }

    // Update audio (always, for cleanup)
    audio::AudioManager::Instance().Update(deltaTime);

    // Update tweens
    TweenManager::Instance().Update(deltaTime);
}

void App::Render() {
    // Clear the entire window (sidebar area included)
    glViewport(0, 0, mWidth, mHeight);
    glClearColor(0.078f, 0.078f, 0.078f, 1.0f);  // #141414 — darkest, matches bg-0
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    auto* activeScene = scene::SceneManager::Instance().GetActiveScene();
    if (activeScene) {
        mRenderer.Render(*activeScene, mCamera, mDeltaTime);

        // Draw transform gizmo for selected entity
        TransformGizmo::Instance().Draw(mCamera);

        // Debug draw (lines, gizmos) rendered on top of the 3D scene
        glm::mat4 projection = glm::perspective(glm::radians(mCamera.Zoom),
            static_cast<float>(mLayout.viewportW) / mLayout.viewportH, 0.1f, 1000.0f);
        glm::mat4 view = mCamera.GetViewMatrix();
        DebugDraw::Instance().Render(view, projection);
    }
}

void App::DrawViewportOverlay() {
    using namespace FluentUI;
    auto* ctx = GetContext();
    auto& r = ctx->renderer;

    float vpX = static_cast<float>(mLayout.viewportX);
    float vpY = static_cast<float>(mLayout.viewportY);
    float vpW = static_cast<float>(mLayout.viewportW);
    float vpH = static_cast<float>(mLayout.viewportH);

    auto* activeScene = scene::SceneManager::Instance().GetActiveScene();
    size_t entityCount = activeScene ? activeScene->GetRegistry().EntityCount() : 0;

    Color overlayBg(0.078f, 0.086f, 0.102f, 0.78f);   // bg-2 @ 78%
    Color overlayBorder(0.239f, 0.262f, 0.314f, 1.0f); // border-2
    Color text1(0.886f, 0.901f, 0.929f, 1.0f);
    Color text2(0.627f, 0.658f, 0.721f, 1.0f);
    Color text3(0.353f, 0.384f, 0.451f, 1.0f);
    Color warn(1.0f, 0.788f, 0.4f, 1.0f);

    // ── Top-left corner info ─────────────────────────────────────────────
    {
        Vec2 panelPos(vpX + 10.0f, vpY + 10.0f);
        Vec2 panelSize(170.0f, 56.0f);
        r.DrawRectFilled(panelPos, panelSize, overlayBg, 3.0f);
        r.DrawRect(panelPos, panelSize, overlayBorder, 3.0f);

        const float fs = 11.0f;
        float ly = panelPos.y + 8.0f;
        r.DrawText(Vec2(panelPos.x + 8.0f, ly), "View:", text2, fs);
        r.DrawText(Vec2(panelPos.x + 50.0f, ly), "Perspective", text1, fs);
        ly += 16.0f;
        char camStr[64];
        snprintf(camStr, sizeof(camStr), "(%.1f, %.1f, %.1f)",
                 mCamera.Position.x, mCamera.Position.y, mCamera.Position.z);
        r.DrawText(Vec2(panelPos.x + 8.0f, ly), "Camera:", text2, fs);
        r.DrawText(Vec2(panelPos.x + 58.0f, ly), camStr, text1, fs);
        ly += 16.0f;
        r.DrawText(Vec2(panelPos.x + 8.0f, ly), "Pivot:", text2, fs);
        r.DrawText(Vec2(panelPos.x + 48.0f, ly), "(0.00, 0.00, 0.00)", text1, fs);
    }

    // ── Top-right stats panel ────────────────────────────────────────────
    {
        Vec2 panelSize(160.0f, 108.0f);
        Vec2 panelPos(vpX + vpW - panelSize.x - 10.0f, vpY + 10.0f);
        r.DrawRectFilled(panelPos, panelSize, overlayBg, 3.0f);
        r.DrawRect(panelPos, panelSize, overlayBorder, 3.0f);

        const float fs = 11.0f;
        float fps = (mDeltaTime > 0.0f) ? 1.0f / mDeltaTime : 0.0f;
        float frameMs = mDeltaTime * 1000.0f;

        struct Row { const char* k; std::string v; Color col; };
        char fpsS[32], frameS[32], entS[32];
        snprintf(fpsS, sizeof(fpsS), "%.1f", fps);
        snprintf(frameS, sizeof(frameS), "%.2f ms", frameMs);
        snprintf(entS, sizeof(entS), "%zu", entityCount);
        const char* modeStr = "Editor";
        if (mEditorMode == EditorMode::Playing) modeStr = "Playing";
        else if (mEditorMode == EditorMode::Paused) modeStr = "Paused";

        Row rows[] = {
            {"FPS",      fpsS,      text1},
            {"Frame",    frameS,    text1},
            {"Mode",     modeStr,   (mEditorMode == EditorMode::Playing) ? warn : text1},
            {"Entities", entS,      text1},
            {"Scene",    scene::SceneManager::Instance().GetActiveSceneName(), text1},
        };

        float ly = panelPos.y + 6.0f;
        for (auto& row : rows) {
            r.DrawText(Vec2(panelPos.x + 8.0f, ly), row.k, text2, fs);
            Vec2 vs = r.MeasureText(row.v, fs);
            r.DrawText(Vec2(panelPos.x + panelSize.x - vs.x - 8.0f, ly), row.v, row.col, fs);
            ly += 18.0f;
        }
    }

    // ── Bottom-right view gizmo (XYZ axes) ───────────────────────────────
    {
        Vec2 gPos(vpX + vpW - 90.0f, vpY + vpH - 90.0f);
        Vec2 gSize(80.0f, 80.0f);
        Vec2 cen(gPos.x + 40.0f, gPos.y + 40.0f);
        r.DrawRectFilled(gPos, gSize, Color(0, 0, 0, 0.3f), 40.0f);
        r.DrawRect(gPos, gSize, overlayBorder, 40.0f);
        Color xCol(1.0f, 0.356f, 0.415f, 1.0f);   // #ff5b6a
        Color yCol(0.427f, 0.862f, 0.427f, 1.0f); // #6ddc6d
        Color zCol(0.356f, 0.619f, 1.0f, 1.0f);   // #5b9eff
        // X axis (right)
        r.DrawLine(cen, Vec2(cen.x + 26.0f, cen.y), xCol, 2.0f);
        r.DrawCircle(Vec2(cen.x + 26.0f, cen.y), 6.0f, xCol, true);
        // Y axis (up)
        r.DrawLine(cen, Vec2(cen.x, cen.y - 26.0f), yCol, 2.0f);
        r.DrawCircle(Vec2(cen.x, cen.y - 26.0f), 6.0f, yCol, true);
        // Z axis (back-left)
        r.DrawLine(cen, Vec2(cen.x - 18.0f, cen.y + 18.0f), zCol, 2.0f);
        r.DrawCircle(Vec2(cen.x - 18.0f, cen.y + 18.0f), 6.0f, zCol, true);
        r.DrawCircle(cen, 2.5f, Color(1, 1, 1, 1), true);
        // Letters
        const float fs = 10.0f;
        r.DrawText(Vec2(cen.x + 26.0f - 3.0f, cen.y - 5.0f), "X", Color(1, 1, 1, 1), fs);
        r.DrawText(Vec2(cen.x - 3.0f, cen.y - 26.0f - 5.0f), "Y", Color(1, 1, 1, 1), fs);
        r.DrawText(Vec2(cen.x - 18.0f - 3.0f, cen.y + 18.0f - 5.0f), "Z", Color(1, 1, 1, 1), fs);
    }

    // ── Bottom-center floating play bar ──────────────────────────────────
    {
        Vec2 barSize(150.0f, 32.0f);
        Vec2 barPos(vpX + (vpW - barSize.x) * 0.5f, vpY + vpH - barSize.y - 16.0f);
        r.DrawRectFilled(barPos, barSize, Color(0.078f, 0.086f, 0.102f, 0.85f), 4.0f);
        r.DrawRect(barPos, barSize, overlayBorder, 4.0f);

        auto& input = ctx->input;
        const float btnW = 32.0f, btnH = 26.0f;
        const float mx = input.MouseX();
        const float my = input.MouseY();
        const bool mClick = input.IsMousePressed(0);
        auto drawBtn = [&](float x, EditorIcons::Type ico, bool active, bool danger) -> bool {
            Vec2 p(barPos.x + x, barPos.y + 3.0f);
            Vec2 s(btnW, btnH);
            bool hov = mx >= p.x && mx <= p.x + s.x && my >= p.y && my <= p.y + s.y;
            Color bg = active ? Color(0.427f, 0.862f, 0.427f, 1.0f)  // success green
                              : (hov ? Color(0.235f, 0.262f, 0.314f, 1.0f) : Color(0, 0, 0, 0));
            if (danger && hov) bg = Color(1.0f, 0.356f, 0.415f, 0.8f);
            r.DrawRectFilled(p, s, bg, 3.0f);
            Color icoCol = active ? Color(0, 0, 0, 1) : text1;
            EditorIcons::Draw(r, ico, Vec2(p.x + (s.x - 14.0f) * 0.5f, p.y + (s.y - 14.0f) * 0.5f), 14.0f, icoCol);
            return hov && mClick;
        };
        if (drawBtn(3.0f, EditorIcons::Type::Play,  mEditorMode == EditorMode::Editor, false)) {
            if (mEditorMode == EditorMode::Editor) EnterPlayMode();
        }
        if (drawBtn(3.0f + 33.0f, EditorIcons::Type::Pause, mEditorMode == EditorMode::Paused, false)) {
            if (mEditorMode != EditorMode::Editor) TogglePause();
        }
        if (drawBtn(3.0f + 66.0f, EditorIcons::Type::Stop, false, true)) {
            if (mEditorMode != EditorMode::Editor) ExitPlayMode();
        }
        // Mode hint (gizmo) as text on right
        const char* mh = "Move";
        auto mode = TransformGizmo::Instance().GetMode();
        if (mode == TransformGizmo::Mode::Rotate) mh = "Rotate";
        else if (mode == TransformGizmo::Mode::Scale) mh = "Scale";
        r.DrawText(Vec2(barPos.x + 105.0f, barPos.y + 10.0f), mh, text2, 11.0f);
    }

    // ── "3D Viewport" placeholder when no scene loaded ────────────────────
    if (!activeScene) {
        PushTextColor(Color(0.5f, 0.5f, 0.5f, 0.8f));
        Label("3D Viewport", Vec2(vpX + vpW * 0.5f - 40.0f, vpY + vpH * 0.5f - 10.0f),
              TypographyStyle::Subtitle);
        Label("Press Space to interact", Vec2(vpX + vpW * 0.5f - 65.0f, vpY + vpH * 0.5f + 12.0f),
              TypographyStyle::Caption);
        PopTextColor();
    }
}

void App::DrawStatusBar() {
    using namespace FluentUI;
    auto* ctx = GetContext();
    auto& r = ctx->renderer;

    // Background bar (manual paint so we can place colored segments).
    BeginStatusBar("");
    EndStatusBar();

    float barH = mLayout.statusBarHeight;
    float barY = static_cast<float>(mHeight) - barH;

    Color text1(0.886f, 0.901f, 0.929f, 1.0f);
    Color text2(0.627f, 0.658f, 0.721f, 1.0f);
    Color text3(0.353f, 0.384f, 0.451f, 1.0f);
    Color accent(0.290f, 0.619f, 1.0f, 1.0f);     // Vortex blue
    Color success(0.427f, 0.862f, 0.427f, 1.0f);
    Color warn(1.0f, 0.788f, 0.4f, 1.0f);

    const float fs = 11.0f;
    float lx = 10.0f;
    float ly = barY + (barH - 12.0f) * 0.5f;

    // ── Status indicator + label ─────────────────────────────────────────
    Color dotCol = success;
    const char* statusLbl = "Compiled";
    if (mEditorMode == EditorMode::Playing) { dotCol = warn;  statusLbl = "Playing"; }
    else if (mEditorMode == EditorMode::Paused) { dotCol = text2; statusLbl = "Paused"; }
    r.DrawCircle(Vec2(lx + 4.0f, ly + 6.0f), 4.0f, dotCol, true);
    r.DrawText(Vec2(lx + 14.0f, ly), statusLbl, text1, fs);
    lx += 14.0f + r.MeasureText(statusLbl, fs).x + 16.0f;

    // separator
    r.DrawLine(Vec2(lx, barY + 4.0f), Vec2(lx, barY + barH - 4.0f), text3, 1.0f);
    lx += 10.0f;

    // ── Scene file ───────────────────────────────────────────────────────
    const std::string& sceneName = scene::SceneManager::Instance().GetActiveSceneName();
    std::string sceneTxt = (sceneName.empty() ? "No Scene" : sceneName) + ".vortex";
    r.DrawText(Vec2(lx, ly), sceneTxt, text3, fs);
    lx += r.MeasureText(sceneTxt, fs).x + 16.0f;
    r.DrawLine(Vec2(lx, barY + 4.0f), Vec2(lx, barY + barH - 4.0f), text3, 1.0f);
    lx += 10.0f;

    // ── Graphics API + GPU ───────────────────────────────────────────────
    const char* gpuTxt = "OpenGL 4.6 \xE2\x80\x94 GPU";
    r.DrawText(Vec2(lx, ly), gpuTxt, text1, fs);
    lx += r.MeasureText(gpuTxt, fs).x + 16.0f;
    r.DrawLine(Vec2(lx, barY + 4.0f), Vec2(lx, barY + barH - 4.0f), text3, 1.0f);
    lx += 10.0f;

    // ── Build config ─────────────────────────────────────────────────────
    r.DrawText(Vec2(lx, ly), "Build:", text2, fs);
    lx += r.MeasureText("Build:", fs).x + 6.0f;
#ifdef NDEBUG
    const char* buildTxt = "Release-x64";
#else
    const char* buildTxt = "Debug-x64";
#endif
    r.DrawText(Vec2(lx, ly), buildTxt, accent, fs);
    lx += r.MeasureText(buildTxt, fs).x + 16.0f;
    r.DrawLine(Vec2(lx, barY + 4.0f), Vec2(lx, barY + barH - 4.0f), text3, 1.0f);
    lx += 10.0f;

    // ── Selection / entity count ─────────────────────────────────────────
    auto* activeScene = scene::SceneManager::Instance().GetActiveScene();
    size_t entityCount = activeScene ? activeScene->GetRegistry().EntityCount() : 0;
    int selCount = (mEditorUI.GetSelectedEntity() != ecs::NULL_ENTITY) ? 1 : 0;
    char selBuf[80];
    snprintf(selBuf, sizeof(selBuf), "%d selected \xC2\xB7 %zu entities", selCount, entityCount);
    r.DrawText(Vec2(lx, ly), selBuf, text2, fs);

    // ── Right-aligned: clock ─────────────────────────────────────────────
    time_t now = time(nullptr);
    struct tm tmInfo;
#ifdef _WIN32
    localtime_s(&tmInfo, &now);
#else
    localtime_r(&now, &tmInfo);
#endif
    char clockBuf[16];
    snprintf(clockBuf, sizeof(clockBuf), "%02d:%02d:%02d", tmInfo.tm_hour, tmInfo.tm_min, tmInfo.tm_sec);
    Vec2 cs = r.MeasureText(clockBuf, fs);
    r.DrawText(Vec2(static_cast<float>(mWidth) - cs.x - 12.0f, ly), clockBuf, text2, fs);
}

void App::DrawBottomPanel() {
    using namespace FluentUI;

    // Bottom panel spans from left panel edge to right panel edge.
    float panelX = mLayout.showLeftPanel ? mLayout.leftPanelWidth : 0.0f;
    float panelW = static_cast<float>(mWidth) - panelX -
                   (mLayout.showRightPanel ? mLayout.rightPanelWidth : 0.0f);
    float panelH = mLayout.bottomPanelHeight;
    float panelY = static_cast<float>(mLayout.viewportY + mLayout.viewportH);

    static int bottomTab = 0;
    if (BeginPanel("BottomPanel", Vec2(panelW, panelH), false,
                   false, 1.0f, Vec2(panelX, panelY), panelH)) {

        std::vector<std::pair<std::string, uint32_t>> tabs = {
            {"Assets",    Icons::Folder},
            {"Console",   Icons::FileCode},
            {"Timeline",  Icons::Layout},
            {"Animation", Icons::Sparkles},
        };
        if (BeginTabView("BottomTabs", &bottomTab, tabs, Vec2(panelW - 16.0f, panelH - 40.0f))) {
            switch (bottomTab) {
                case 0: mEditorUI.DrawAssetBrowserContent(); break;
                case 1: mDebugUI.DrawConsoleContent(panelW - 16.0f, panelH - 50.0f); break;
                case 2: Label("Timeline — not yet implemented", std::nullopt, TypographyStyle::Caption); break;
                case 3: Label("Animation — not yet implemented", std::nullopt, TypographyStyle::Caption); break;
            }
            EndTabView();
        }
    }
    EndPanel();
}

void App::DrawMenuBar() {
    using namespace FluentUI;
    if (BeginMenuBar()) {
        if (BeginMenu("File", Icons::File)) {
            MenuItem("New Scene",  Icons::New);
            MenuItem("Open Scene", Icons::Open);
            MenuItem("Save Scene", Icons::Save);
            MenuSeparator();
            if (MenuItem("Exit", Icons::Close)) { mRunning = false; }
            EndMenu();
        }
        if (BeginMenu("Edit", Icons::Pencil)) {
            MenuItem("Undo");
            MenuItem("Redo");
            MenuSeparator();
            if (MenuItem("Delete Entity", Icons::Trash)) {
                auto sel = mEditorUI.GetSelectedEntity();
                if (sel != ecs::NULL_ENTITY) {
                    auto* scene = scene::SceneManager::Instance().GetActiveScene();
                    if (scene) scene->GetRegistry().DestroyEntity(sel);
                    mEditorUI.SetSelectedEntity(ecs::NULL_ENTITY);
                }
            }
            EndMenu();
        }
        auto togglePanel = [&](bool* flag) {
            *flag = !*flag;
            mLayout.Recalculate(mWidth, mHeight);
            mRenderer.Resize(mLayout.viewportW, mLayout.viewportH);
            mRenderer.SetViewportOffset(mLayout.viewportX, mHeight - mLayout.viewportY - mLayout.viewportH);
        };
        if (BeginMenu("View", Icons::Eye)) {
            if (MenuItem("Hierarchy"))       togglePanel(&mLayout.showLeftPanel);
            if (MenuItem("Inspector"))       togglePanel(&mLayout.showRightPanel);
            if (MenuItem("Assets / Console")) togglePanel(&mLayout.showBottomPanel);
            if (MenuItem("Status Bar"))      togglePanel(&mLayout.showStatusBar);
            EndMenu();
        }
        if (BeginMenu("Scene", Icons::Box)) {
            MenuItem("New Entity", Icons::Plus);
            MenuItem("New Light",  Icons::Sun);
            MenuItem("New Camera", Icons::Camera);
            MenuSeparator();
            MenuItem("Bake Lighting", Icons::Sparkles);
            EndMenu();
        }
        if (BeginMenu("Build", Icons::Hammer)) {
            if (MenuItem("Play",  Icons::Play))   { if (mEditorMode == EditorMode::Editor) EnterPlayMode(); }
            if (MenuItem("Pause", Icons::Pause))  { if (mEditorMode != EditorMode::Editor) TogglePause(); }
            if (MenuItem("Stop",  Icons::Stop))   { if (mEditorMode != EditorMode::Editor) ExitPlayMode(); }
            MenuSeparator();
            MenuItem("Build & Run",       Icons::Play);
            MenuItem("Build Settings...", Icons::Settings);
            EndMenu();
        }
        if (BeginMenu("Window", Icons::Layout)) {
            MenuItem("Renderer Settings", Icons::Settings);
            MenuItem("Profiler",          Icons::Activity);
            MenuItem("Reset Layout",      Icons::Layout);
            EndMenu();
        }
        if (BeginMenu("Help", Icons::Help)) {
            MenuItem("About Vortex Engine");
            EndMenu();
        }
        EndMenuBar();
    }
}

void App::DrawToolbar() {
    using namespace FluentUI;
    auto* ctx = GetContext();
    BeginToolbar();

    // Accent-colored CTA button style for "Build & Run".
    auto accentStyle = [&]() {
        ButtonStyle s = ctx->style.button;
        s.background.normal = ctx->style.accentColor;
        s.background.hover = Color(
            std::min(1.0f, ctx->style.accentColor.r * 1.10f),
            std::min(1.0f, ctx->style.accentColor.g * 1.10f),
            std::min(1.0f, ctx->style.accentColor.b * 1.10f), 1.0f);
        s.foreground.normal = Color(1, 1, 1, 1);
        s.foreground.hover = Color(1, 1, 1, 1);
        return s;
    };

    // ── Transform tools as a SegmentedControl with icons ─────────────────
    auto gizmoMode = TransformGizmo::Instance().GetMode();
    int toolIdx = 0; // 0 = Select (no-op), 1 = Move, 2 = Rotate, 3 = Scale
    if (gizmoMode == TransformGizmo::Mode::Translate)   toolIdx = 1;
    else if (gizmoMode == TransformGizmo::Mode::Rotate) toolIdx = 2;
    else if (gizmoMode == TransformGizmo::Mode::Scale)  toolIdx = 3;

    std::vector<std::pair<std::string, uint32_t>> toolOpts = {
        {"", Icons::Pointer},
        {"", Icons::Move},
        {"", Icons::Rotate},
        {"", Icons::Scale},
    };
    if (SegmentedControl("xform-tools", toolOpts, &toolIdx)) {
        switch (toolIdx) {
            case 1: TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Translate); break;
            case 2: TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Rotate);    break;
            case 3: TransformGizmo::Instance().SetMode(TransformGizmo::Mode::Scale);     break;
            default: break;
        }
    }

    SameLine();
    Separator();
    SameLine();

    // ── Local / World segmented ──────────────────────────────────────────
    static int spaceMode = 0;
    Label("Space:", std::nullopt, TypographyStyle::Caption);
    SameLine();
    static const std::vector<std::string> spaceOpts = {"Local", "World"};
    SegmentedControl("xform-space", spaceOpts, &spaceMode);

    SameLine();
    Separator();
    SameLine();

    // ── Snap toggle + step ───────────────────────────────────────────────
    static bool snapOn = true;
    static float snapStep = 0.25f;
    {
        if (snapOn) PushButtonStyle(accentStyle());
        if (IconButton(Icons::GridN2XN2, 26.0f)) snapOn = !snapOn;
        if (snapOn) PopButtonStyle();
    }
    SameLine();
    DragFloat("##snapStep", &snapStep, 0.05f, 0.001f, 10.0f, "%.3f");

    SameLine();
    Separator();
    SameLine();

    // ── Layer combobox ──────────────────────────────────────────────────
    static int layerIdx = 0;
    static const std::vector<std::string> layers = {"Default", "UI", "FX", "Player", "Enemies"};
    Label("Layer:", std::nullopt, TypographyStyle::Caption);
    SameLine();
    ComboBoxNoLabel("layer", &layerIdx, layers, 110.0f);

    SameLine();
    Separator();
    SameLine();

    // ── Camera combobox ─────────────────────────────────────────────────
    static int camIdx = 0;
    static const std::vector<std::string> cams = {"Editor Persp", "Editor Ortho", "Main Camera"};
    Label("Camera:", std::nullopt, TypographyStyle::Caption);
    SameLine();
    ComboBoxNoLabel("cam", &camIdx, cams, 120.0f);

    // ── Right side: New Entity + Build & Run (push far right) ───────────
    {
        auto* c = GetContext();
        float curX = c->lastItemPos.x + c->lastItemSize.x;
        float target = static_cast<float>(mWidth) - 250.0f;
        float gap = std::max(20.0f, target - curX);
        SameLine(gap);
    }
    if (Button("New Entity", Icons::Plus, Vec2(110.0f, 26.0f))) {
        auto* scene = scene::SceneManager::Instance().GetActiveScene();
        if (scene) {
            auto entity = scene->CreateEntity("New Entity");
            scene->GetRegistry().AddComponent<ecs::TransformComponent>(entity);
            mEditorUI.SetSelectedEntity(entity);
        }
    }
    SameLine();
    PushButtonStyle(accentStyle());
    if (Button("Build & Run", Icons::Play, Vec2(120.0f, 26.0f))) {
        if (mEditorMode == EditorMode::Editor) EnterPlayMode();
        else ExitPlayMode();
    }
    PopButtonStyle();

    EndToolbar();
}

void App::RenderUI() {
    auto* ctx = FluentUI::GetContext();
    if (!ctx) return;

    // Restore full-window viewport for UI rendering
    glViewport(0, 0, mWidth, mHeight);

    FluentUI::NewFrame(mDeltaTime);

    // Menu bar and toolbar (drawn first, above everything)
    if (mLayout.showMenuBar)  DrawMenuBar();
    if (mLayout.showToolbar)  DrawToolbar();

    // Update GameUI mouse state
    {
        float mx, my;
        SDL_GetMouseState(&mx, &my);
        bool clicked = InputSystem::Instance().IsMouseButtonPressed(1); // left click
        GameUI::Instance().SetMouseState(mx, my, clicked);
        GameUI::Instance().SetScreenSize(mLayout.viewportW, mLayout.viewportH);
        GameUI::Instance().BeginFrame(mDeltaTime);
    }

    auto* activeScene = scene::SceneManager::Instance().GetActiveScene();
    float panelY = static_cast<float>(mLayout.viewportY);
    float panelH = static_cast<float>(mLayout.viewportH);

    // Left panel: Scene Hierarchy (no title bar — draw title manually for cleaner look)
    if (mLayout.showLeftPanel) {
        mEditorUI.DrawHierarchyPanel(activeScene, mRenderer,
            0.0f, panelY, mLayout.leftPanelWidth, panelH);
    }

    // Right panel: Renderer Settings (upper, toggled with Tab) + Properties/Inspector (lower or full)
    if (mLayout.showRightPanel) {
        float rightX = static_cast<float>(mLayout.viewportX + mLayout.viewportW);
        float rightW = mLayout.rightPanelWidth;

        // RendererUI occupies the upper half when visible (Tab to toggle)
        mRendererUI.Draw(mRenderer, mCamera, mDeltaTime,
            static_cast<int>(rightX), static_cast<int>(panelY));

        // Inspector: full height if RendererUI hidden, lower half otherwise
        float inspectorY, inspectorH;
        if (mRendererUI.IsVisible()) {
            inspectorY = panelY + panelH * 0.5f;
            inspectorH = panelH * 0.5f;
        } else {
            inspectorY = panelY;
            inspectorH = panelH;
        }
        mEditorUI.DrawInspectorPanel(activeScene,
            rightX, inspectorY, rightW, inspectorH);
    }

    // Bottom panel: Assets + Console tabs
    if (mLayout.showBottomPanel) {
        DrawBottomPanel();
    }

    // Draw debug UI (stats overlay, toasts; suppress console overlay when bottom panel has it)
    mDebugUI.Draw(activeScene, mRenderer, mCamera, mDeltaTime, mLayout.viewportW, mWidth, mHeight,
                  mLayout.showBottomPanel);

    // Lua BattleManager draws game UI
    {
        auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
        sol::table bm = lua["BattleManager"];
        if (bm.valid()) {
            sol::protected_function drawUI = bm["DrawUI"];
            if (drawUI.valid()) {
                auto result = drawUI();
                if (!result.valid()) {
                    sol::error err = result;
                    static bool logged = false;
                    if (!logged) { std::cerr << "[BattleUI] " << err.what() << std::endl; logged = true; }
                }
            }
        }
    }

    // Update dialogue state for Lua
    {
        auto& dlgState = GameUI::Instance().GetDialogueState();
        dlgState.active = mDialogueActive;
        dlgState.nearbyNPC = (mNearbyNPC != ecs::NULL_ENTITY) && (mEditorMode == EditorMode::Playing);
        if (mDialogueActive) {
            auto* scene = scene::SceneManager::Instance().GetActiveScene();
            if (scene && scene->GetRegistry().IsAlive(mDialogueEntity) &&
                scene->GetRegistry().HasComponent<ecs::DialogueComponent>(mDialogueEntity)) {
                auto& dlg = scene->GetRegistry().GetComponent<ecs::DialogueComponent>(mDialogueEntity);
                dlgState.speakerName = dlg.speakerName;
                dlgState.lineIndex = mDialogueLine;
                dlgState.lineCount = static_cast<int>(dlg.lines.size());
                if (mDialogueLine < static_cast<int>(dlg.lines.size()))
                    dlgState.currentLine = dlg.lines[mDialogueLine];
            }
        }
    }

    // Dialogue UI (Lua)
    {
        auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
        sol::table dlgUI = lua["DialogueUI"];
        if (dlgUI.valid()) {
            sol::protected_function draw = dlgUI["Draw"];
            if (draw.valid()) {
                auto result = draw();
                if (!result.valid()) {
                    sol::error err = result;
                    static bool dlgLogged = false;
                    if (!dlgLogged) { std::cerr << "[DialogueUI] " << err.what() << std::endl; dlgLogged = true; }
                }
            }
        }
    }

    // Exploration HUD (Lua) — only in Playing mode, not in battle or dialogue
    if (mEditorMode == EditorMode::Playing && !mInBattle && !mDialogueActive) {
        auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
        sol::table hud = lua["HUD"];
        if (hud.valid()) {
            sol::protected_function draw = hud["Draw"];
            if (draw.valid()) {
                sol::table bm = lua["BattleManager"];
                sol::object playerTeam = bm.valid() ? bm["playerTeam"] : sol::make_object(lua, sol::nil);
                auto result = draw(playerTeam, mDeltaTime);
                if (!result.valid()) {
                    sol::error err = result;
                    static bool hudLogged = false;
                    if (!hudLogged) { std::cerr << "[HUD] " << err.what() << std::endl; hudLogged = true; }
                }
            }
        }
    }

    // Viewport overlay (Perspective label, mode hint)
    DrawViewportOverlay();

    // Status bar at the very bottom
    if (mLayout.showStatusBar) DrawStatusBar();

    FluentUI::RenderDeferredDropdowns();
    FluentUI::Render();
}

// ─── Play / Stop / Pause ────────────────────────────────────────────────────
// Implements Unity-style Play/Stop/Pause workflow:
// - EnterPlayMode: snapshots scene → JSON, enters Playing mode
// - ExitPlayMode:  writes snapshot to temp file, loads it fresh via LoadFromFile
//                  (same proven path as the editor's Load button), restores camera
// - TogglePause:   freezes game time, frees mouse for editor tools
// - ResetGameState: zeroes all gameplay flags and cleans up battle entities

/// Resets all transient game state to defaults. Called by both EnterPlayMode
/// and ExitPlayMode to ensure a clean slate.
void App::ResetGameState() {
    mInBattle = false;
    mBattlePhase = 0;
    mDialogueActive = false;
    mDialogueEntity = ecs::NULL_ENTITY;
    mNearbyNPC = ecs::NULL_ENTITY;
    mDialogueLine = 0;
    mFadeState = FadeState::None;
    mFadeProgress = 0.0f;
    mGrassStepCounter = 0.0f;
    mInTallGrass = false;
    mRightMouseDown = false;
    mLeftMouseDown = false;

    // Cleanup battle entities if any
    auto* scene = scene::SceneManager::Instance().GetActiveScene();
    if (scene) {
        auto& reg = scene->GetRegistry();
        for (auto entity : mBattleEntities) {
            if (reg.IsAlive(entity)) reg.DestroyEntity(entity);
        }
    }
    mBattleEntities.clear();
    mBattlePlayerModel.reset();
    mBattleWildModel.reset();
    mBattlePlatformModel.reset();

    mRenderer.SetFade(0.0f);
}

/// Enters Play mode. Flow:
/// 1. Captures renderer UI settings into the scene
/// 2. Snapshots the entire scene to JSON in memory (mSceneSnapshot)
/// 3. Saves editor camera position for later restore
/// 4. Resets game state + ThirdPersonCamera orbit
/// 5. Re-inits Lua BattleManager and per-entity scripts (fires OnCreate)
void App::EnterPlayMode() {
    if (mEditorMode == EditorMode::Playing) return;

    auto& sm = scene::SceneManager::Instance();
    auto* activeScene = sm.GetActiveScene();
    if (!activeScene) return;

    // Capture current renderer UI settings into the scene before snapshot
    activeScene->rendererSettings = mRendererUI.CaptureSettings();

    // Save scene name and snapshot
    mPlayStartSceneName = activeScene->GetName();
    mSceneSnapshot = scene::SceneSerializer::SaveToJson(*activeScene);

    // Save editor camera
    mPrePlayCamera = mCamera;

    // Reset all game state flags
    ResetGameState();

    // Reset third-person camera orbit to defaults
    mThirdPersonCamera.Reset();

    // Enter play mode
    mEditorMode = EditorMode::Playing;
    mMouseCaptured = true;
    mSkipNextMouseMotion = true;
    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), true);

    // Clear editor selection
    mEditorUI.SetSelectedEntity(ecs::NULL_ENTITY);

    // Re-init Lua BattleManager
    {
        auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
        lua.safe_script(R"(
            if BattleManager and BattleManager.Init then
                BattleManager.active = false
                BattleManager.Init()
            end
        )", sol::script_pass_on_error);
    }

    // Re-init scripts for OnCreate
    auto& scriptEngine = scripting::ScriptEngine::Instance();
    scriptEngine.SetRegistry(&activeScene->GetRegistry());
    scriptEngine.SetCollisionSystem(&activeScene->GetCollisionSystem());
    mScriptSystem.Init(activeScene->GetRegistry());

    std::cout << "[App] Entered Play mode" << std::endl;
}

/// Exits Play mode and restores the scene to its pre-Play state. Flow:
/// 1. Switches to Editor mode immediately (blocks trigger events during cleanup)
/// 2. Stops audio, resets game state, shuts down scripts on the current scene
/// 3. Writes mSceneSnapshot to a temp file, loads it via LoadFromFile (full scene recreation)
/// 4. Re-inits scripting, resets Lua BattleManager, restores editor camera
///
/// Uses the same Load path as the editor's Load button — this guarantees terrain
/// regeneration, primitive color recreation, and collider setup.
void App::ExitPlayMode() {
    if (mEditorMode == EditorMode::Editor) return;

    // Switch to editor mode FIRST to prevent trigger events during cleanup
    mEditorMode = EditorMode::Editor;
    mMouseCaptured = false;
    SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), false);

    // Stop audio
    audio::AudioManager::Instance().StopAll();

    // Reset all game state flags
    ResetGameState();

    auto& sm = scene::SceneManager::Instance();
    auto* activeScene = sm.GetActiveScene();

    // Shutdown scripts BEFORE destroying the scene
    if (activeScene)
        mScriptSystem.Shutdown(activeScene->GetRegistry());

    // Save snapshot to temp file, then load it fresh (same flow as editor Load)
    const std::string tempPath = "Assets/Scenes/_playmode_snapshot.json";
    if (!mSceneSnapshot.is_null()) {
        // Write snapshot to temp file
        std::ofstream file(tempPath);
        if (file.is_open()) {
            file << mSceneSnapshot.dump(2);
            file.close();
        }

        // Load scene from file (creates brand new Scene with full lifecycle)
        auto loaded = scene::SceneSerializer::LoadFromFile(tempPath);
        if (loaded) {
            // Apply renderer settings if present
            if (!loaded->rendererSettings.empty())
                mRendererUI.ApplySettings(loaded->rendererSettings, mRenderer);

            // Register and switch to the restored scene
            sm.RegisterScene(loaded->GetName(), [loaded]() { return loaded; });
            sm.ChangeScene(loaded->GetName());
            sm.Update(0.0f); // apply immediately

            // Reload environment
            auto* newScene = sm.GetActiveScene();
            if (newScene && !newScene->hdrEnvironmentPath.empty())
                mRenderer.LoadEnvironment(newScene->hdrEnvironmentPath);

            // Re-init scripting for the fresh scene
            if (newScene) {
                auto& scriptEngine = scripting::ScriptEngine::Instance();
                scriptEngine.SetRegistry(&newScene->GetRegistry());
                scriptEngine.SetCollisionSystem(&newScene->GetCollisionSystem());
                mScriptSystem.Init(newScene->GetRegistry());
            }
        }

        // Cleanup temp file
        std::filesystem::remove(tempPath);
    }

    // Reset Lua BattleManager
    {
        auto& lua = scripting::ScriptEngine::Instance().GetLuaState();
        lua.safe_script(R"(
            if BattleManager and BattleManager.Init then
                BattleManager.active = false
                BattleManager.phase = 0
                BattleManager.fadeProgress = 0
                BattleManager.inGrass = false
                BattleManager.grassTimer = 0
                BattleManager.battle = nil
                BattleManager.fadingIn = false
                BattleManager.Init()
            end
        )", sol::script_pass_on_error);
    }

    // Restore editor camera
    mCamera = mPrePlayCamera;

    // Clear editor selection
    mEditorUI.SetSelectedEntity(ecs::NULL_ENTITY);

    // Clear fade
    mRenderer.SetFade(0.0f);

    // Clear snapshot
    mSceneSnapshot = nlohmann::json();

    std::cout << "[App] Exited Play mode — scene restored from snapshot" << std::endl;
}

/// Toggles between Playing and Paused modes.
/// Paused: game time stops (dt=0), mouse freed, editor camera/gizmo/picking work.
/// Clears mouse button states and skips one mouse motion event to prevent camera jumps
/// caused by SDL's relative→normal mouse mode transition generating a large delta.
void App::TogglePause() {
    if (mEditorMode == EditorMode::Editor) return;

    if (mEditorMode == EditorMode::Playing) {
        mEditorMode = EditorMode::Paused;
        // Sync editor camera Yaw/Pitch from current Front (set by ThirdPersonCamera)
        // so right-click drag doesn't jump to stale pre-Play angles
        mCamera.Pitch = glm::degrees(asin(glm::clamp(mCamera.Front.y, -1.0f, 1.0f)));
        mCamera.Yaw = glm::degrees(atan2(mCamera.Front.z, mCamera.Front.x));
        mMouseCaptured = false;
        mRightMouseDown = false;
        mLeftMouseDown = false;
        mSkipNextMouseMotion = true; // skip stale mouse delta from mode switch
        SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), false);
        std::cout << "[App] Paused" << std::endl;
    } else {
        mEditorMode = EditorMode::Playing;
        mMouseCaptured = true;
        mRightMouseDown = false;
        mLeftMouseDown = false;
        mSkipNextMouseMotion = true; // skip stale mouse delta from mode switch
        SDL_SetWindowRelativeMouseMode(mWindow.GetSDLWindow(), true);
        std::cout << "[App] Resumed" << std::endl;
    }
}

// ─── Scene Transitions ─────────────────────────────────────────────────────

void App::StartTransition(const std::string& scene, const glm::vec3& spawnPos,
                           const scene::TransitionConfig& config) {
    if (mFadeState != FadeState::None) return;
    mNextScene = scene;
    mSpawnPosition = spawnPos;
    mNextSpawnId.clear();
    mTransitionConfig = config;
    mFadeState = FadeState::FadingOut;
    mFadeProgress = 0.0f;
}

void App::StartTransition(const std::string& scene, const std::string& spawnId,
                           const scene::TransitionConfig& config) {
    if (mFadeState != FadeState::None) return;
    mNextScene = scene;
    mNextSpawnId = spawnId;
    mSpawnPosition = glm::vec3(0.0f, 5.0f, 0.0f); // fallback, resolved after load
    mTransitionConfig = config;
    mFadeState = FadeState::FadingOut;
    mFadeProgress = 0.0f;
}

void App::UpdateTransition(float dt) {
    if (mFadeState == FadeState::None) return;

    float speed = 1.0f / mTransitionConfig.duration;

    if (mFadeState == FadeState::FadingOut) {
        mFadeProgress += speed * dt;
        if (mFadeProgress >= 1.0f) {
            mFadeProgress = 1.0f;

            // Battle handles its own scene transitions
            if (mInBattle) { mRenderer.SetFade(mFadeProgress); return; }

            // Screen is fully covered — switch scene
            auto& sm = scene::SceneManager::Instance();
            sm.ChangeScene(mNextScene);
            sm.Update(0.0f); // apply immediately

            // Reload environment for new scene
            auto* newScene = sm.GetActiveScene();
            if (newScene) {
                if (!newScene->hdrEnvironmentPath.empty())
                    mRenderer.LoadEnvironment(newScene->hdrEnvironmentPath);

                // Resolve spawn position (named spawn point or raw position)
                glm::vec3 spawnPos = mSpawnPosition;
                if (!mNextSpawnId.empty()) {
                    spawnPos = newScene->FindSpawnPoint(mNextSpawnId);
                }

                // Move player to spawn position
                auto& reg = newScene->GetRegistry();
                for (auto [entity, cam, transform] :
                     reg.GetView<ecs::ThirdPersonCameraComponent, ecs::TransformComponent>()) {
                    transform.position = spawnPos;
                    transform.worldMatrix = transform.GetMatrix();
                    break;
                }

                // Re-init scripting for new scene
                auto& scriptEngine = scripting::ScriptEngine::Instance();
                scriptEngine.SetRegistry(&newScene->GetRegistry());
                scriptEngine.SetCollisionSystem(&newScene->GetCollisionSystem());
                mScriptSystem.Init(newScene->GetRegistry());
            }

            mFadeState = FadeState::FadingIn;
        }
    } else if (mFadeState == FadeState::FadingIn) {
        mFadeProgress -= speed * dt;
        if (mFadeProgress <= 0.0f) {
            mFadeProgress = 0.0f;
            mFadeState = FadeState::None;
        }
    }

    // Apply visual effect based on transition type
    switch (mTransitionConfig.type) {
        case scene::TransitionType::Fade:
            mRenderer.SetFade(mFadeProgress);
            break;
        case scene::TransitionType::Wipe:
            mRenderer.SetFade(mFadeProgress);  // TODO: wipe shader mask
            break;
        case scene::TransitionType::Slide:
            mRenderer.SetFade(mFadeProgress);  // TODO: slide shader offset
            break;
    }
}

// ─── NPC Dialogue ───────────────────────────────────────────────────────────

void App::UpdateDialogue() {
    auto& input = InputSystem::Instance();

    if (!mDialogueActive) {
        // Start dialogue when near NPC and pressing Interact (F)
        if (mNearbyNPC != ecs::NULL_ENTITY && input.IsPressed(InputAction::Interact)) {
            auto* scene = scene::SceneManager::Instance().GetActiveScene();
            if (scene && scene->GetRegistry().IsAlive(mNearbyNPC) &&
                scene->GetRegistry().HasComponent<ecs::DialogueComponent>(mNearbyNPC)) {
                auto& dlg = scene->GetRegistry().GetComponent<ecs::DialogueComponent>(mNearbyNPC);
                if (!dlg.lines.empty()) {
                    mDialogueActive = true;
                    mDialogueEntity = mNearbyNPC;
                    mDialogueLine = 0;
                }
            }
        }
    } else {
        // Advance or close dialogue
        if (input.IsPressed(InputAction::Interact) || input.IsPressed(InputAction::Confirm)) {
            auto* scene = scene::SceneManager::Instance().GetActiveScene();
            if (scene && scene->GetRegistry().IsAlive(mDialogueEntity)) {
                auto& dlg = scene->GetRegistry().GetComponent<ecs::DialogueComponent>(mDialogueEntity);
                mDialogueLine++;
                if (mDialogueLine >= static_cast<int>(dlg.lines.size())) {
                    mDialogueActive = false;
                    mDialogueEntity = ecs::NULL_ENTITY;
                    mDialogueLine = 0;
                }
            } else {
                mDialogueActive = false;
            }
        }
        // Cancel dialogue
        if (input.IsPressed(InputAction::Cancel)) {
            mDialogueActive = false;
            mDialogueEntity = ecs::NULL_ENTITY;
            mDialogueLine = 0;
        }
    }
}

void App::DrawDialogueUI() {
    // Dialogue rendering migrated to Lua (DialogueUI.lua)
    // This function is kept for backward compatibility but no longer used.
    // Dialogue state is synced via GameUI::DialogueState and drawn in RenderUI().
}

// ─── Wild Encounters & Battle (in-scene) ────────────────────────────────────

void App::TryWildEncounter(float dt) {
    if (!mInTallGrass || mInBattle || mFadeState != FadeState::None) return;

    auto& input = InputSystem::Instance();
    bool moving = input.IsHeld(InputAction::MoveForward) || input.IsHeld(InputAction::MoveBackward) ||
                  input.IsHeld(InputAction::MoveLeft) || input.IsHeld(InputAction::MoveRight);
    if (!moving) return;

    mGrassStepCounter += dt;
    if (mGrassStepCounter < 0.5f) return;
    mGrassStepCounter = 0.0f;

    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> dist(1, 100);
    if (dist(rng) > 20) return;

    auto& db = pokemon::PokemonDB::Instance();
    std::uniform_int_distribution<int> speciesDist(0, 1);
    std::uniform_int_distribution<int> levelDist(2, 5);
    std::string species = speciesDist(rng) == 0 ? "Rattata" : "Pidgey";

    auto wild = db.CreateWild(species, levelDist(rng));
    StartBattle(wild);
}

void App::StartBattle(const pokemon::Pokemon& wild) {
    if (mInBattle) return;
    mWildPokemonData = wild;
    mInBattle = true;
    mBattlePhase = 1; // fading out

    // Save camera state
    mPreBattleCamPos = mCamera.Position;
    mPreBattleCamFront = mCamera.Front;
    mPreBattleCamZoom = mCamera.Zoom;

    // Start fade out (use default fade for battles)
    mTransitionConfig = scene::TransitionConfig{};
    mFadeState = FadeState::FadingOut;
    mFadeProgress = 0.0f;
}

void App::SpawnBattleEntities() {
    auto* scene = scene::SceneManager::Instance().GetActiveScene();
    if (!scene) return;
    auto& reg = scene->GetRegistry();

    // Find player position to place battle nearby
    glm::vec3 playerPos(0.0f);
    for (auto [e, cam, t] : reg.GetView<ecs::ThirdPersonCameraComponent, ecs::TransformComponent>()) {
        playerPos = t.GetWorldPosition();
        break;
    }

    // Color wild Pokemon by type
    auto* wildSp = pokemon::PokemonDB::Instance().GetSpecies(mWildPokemonData.speciesName);
    glm::vec3 wildColor(0.7f, 0.7f, 0.7f);
    if (wildSp) {
        switch (wildSp->type1) {
            case pokemon::Type::Fire:     wildColor = glm::vec3(0.9f, 0.4f, 0.2f); break;
            case pokemon::Type::Water:    wildColor = glm::vec3(0.2f, 0.4f, 0.9f); break;
            case pokemon::Type::Grass:    wildColor = glm::vec3(0.2f, 0.7f, 0.3f); break;
            case pokemon::Type::Electric: wildColor = glm::vec3(0.9f, 0.8f, 0.2f); break;
            case pokemon::Type::Flying:   wildColor = glm::vec3(0.6f, 0.7f, 0.9f); break;
            case pokemon::Type::Normal:   wildColor = glm::vec3(0.7f, 0.7f, 0.65f); break;
            default:                      wildColor = glm::vec3(0.7f, 0.5f, 0.7f); break;
        }
    }

    mBattlePlayerModel   = Primitives::CreateSphere(0.7f, 12, 8, glm::vec3(0.2f, 0.6f, 1.0f));
    mBattleWildModel     = Primitives::CreateSphere(0.7f, 12, 8, wildColor);
    mBattlePlatformModel = Primitives::CreateCube(1.0f, glm::vec3(0.3f, 0.3f, 0.3f));

    auto createBattleEntity = [&](const std::string& name, const glm::vec3& pos,
                                   const glm::vec3& scale, Model* model) {
        auto e = scene->CreateEntity(name);
        auto& t = reg.AddComponent<ecs::TransformComponent>(e);
        t.position = pos;
        t.scale = scale;
        t.worldMatrix = t.GetMatrix();
        auto& r = reg.AddComponent<ecs::RenderComponent>(e);
        r.model = model;
        mBattleEntities.push_back(e);
    };

    // Player Pokemon (left/front)
    createBattleEntity("BattlePlayerPkmn",
        playerPos + glm::vec3(-2.5f, 0.8f, 1.5f), glm::vec3(1.0f), mBattlePlayerModel.get());

    // Player platform
    createBattleEntity("BattlePlayerPlat",
        playerPos + glm::vec3(-2.5f, -0.1f, 1.5f), glm::vec3(2.0f, 0.2f, 2.0f), mBattlePlatformModel.get());

    // Wild Pokemon (right/back)
    createBattleEntity("BattleWildPkmn",
        playerPos + glm::vec3(2.5f, 0.8f, -2.0f), glm::vec3(1.0f), mBattleWildModel.get());

    // Wild platform
    createBattleEntity("BattleWildPlat",
        playerPos + glm::vec3(2.5f, -0.1f, -2.0f), glm::vec3(2.0f, 0.2f, 2.0f), mBattlePlatformModel.get());

    // Position camera to see both Pokemon
    mCamera.Position = playerPos + glm::vec3(0.0f, 3.5f, 6.0f);
    mCamera.Yaw = -90.0f;
    mCamera.Pitch = -20.0f;
    mCamera.Zoom = 50.0f;
    mCamera.updateCameraVectors();
}

void App::CleanupBattleEntities() {
    auto* scene = scene::SceneManager::Instance().GetActiveScene();
    if (!scene) return;
    auto& reg = scene->GetRegistry();

    for (auto e : mBattleEntities) {
        if (reg.IsAlive(e)) reg.DestroyEntity(e);
    }
    mBattleEntities.clear();
    mBattlePlayerModel.reset();
    mBattleWildModel.reset();
    mBattlePlatformModel.reset();

    // Restore camera
    mCamera.Position = mPreBattleCamPos;
    mCamera.Front = mPreBattleCamFront;
    mCamera.Zoom = mPreBattleCamZoom;
}

void App::UpdateBattle() {
    auto& input = InputSystem::Instance();

    // Phase 1: Fading out to black before showing battle
    if (mBattlePhase == 1) {
        if (mFadeState == FadeState::FadingOut && mFadeProgress >= 1.0f) {
            // Screen is black — spawn battle entities and start battle
            SpawnBattleEntities();

            auto* playerPkmn = pokemon::PlayerTeam::Instance().GetFirstAlive();
            if (playerPkmn) {
                mBattleSystem.StartWild(*playerPkmn, mWildPokemonData);
            }

            mBattlePhase = 2;
            mFadeState = FadeState::FadingIn;
        }
        return;
    }

    // Phase 2: Battle active
    if (mBattlePhase == 2) {
        auto state = mBattleSystem.GetState();

        // Handle input
        if (state == pokemon::BattleState::Intro || state == pokemon::BattleState::ShowMessages ||
            state == pokemon::BattleState::PlayerWon || state == pokemon::BattleState::PlayerLost ||
            state == pokemon::BattleState::PlayerRan) {
            if (input.IsPressed(InputAction::Interact) || input.IsPressed(InputAction::Confirm)) {
                mBattleSystem.AdvanceMessage();
            }
        }

        mBattleSystem.Update(mDeltaTime);

        // Battle ended
        if (mBattleSystem.GetState() == pokemon::BattleState::Ended) {
            mBattlePhase = 3;
            mFadeState = FadeState::FadingOut;
            mFadeProgress = 0.0f;
        }
        return;
    }

    // Phase 3: Fading out after battle ended
    if (mBattlePhase == 3) {
        if (mFadeState == FadeState::FadingOut && mFadeProgress >= 1.0f) {
            // Screen is black — cleanup and restore
            CleanupBattleEntities();

            if (pokemon::PlayerTeam::Instance().IsWhitedOut()) {
                pokemon::PlayerTeam::Instance().HealAll();
            }

            mInBattle = false;
            mBattlePhase = 0;
            mInTallGrass = false;
            mGrassStepCounter = 0.0f;

            mFadeState = FadeState::FadingIn;
        }
        return;
    }
}

void App::DrawBattleUI() {
    if (mBattlePhase != 2) return; // Only draw UI during active battle

    auto& battle = mBattleSystem;
    auto state = battle.GetState();
    float vw = static_cast<float>(mLayout.viewportW);
    float vh = static_cast<float>(mLayout.viewportH);

    // ─── Wild Pokemon info (top-left) ─────────────────────────────────────
    {
        auto& wild = battle.GetWildPokemon();
        float panelW = 260.0f, panelH = 60.0f;

        if (FluentUI::BeginPanel("WildInfo", FluentUI::Vec2(panelW, panelH), false,
                true, 0.85f, FluentUI::Vec2(20.0f, 40.0f), panelH)) {
            FluentUI::Label(wild.DisplayName() + "  Lv." + std::to_string(wild.level),
                std::nullopt, FluentUI::TypographyStyle::BodyStrong);
            FluentUI::ProgressBar(battle.GetWildHPPercent(), FluentUI::Vec2(panelW - 24.0f, 10.0f));
        }
        FluentUI::EndPanel();
    }

    // ─── Player Pokemon info (bottom-right) ───────────────────────────────
    {
        auto& player = battle.GetPlayerPokemon();
        float panelW = 260.0f, panelH = 70.0f;

        if (FluentUI::BeginPanel("PlayerInfo", FluentUI::Vec2(panelW, panelH), false,
                true, 0.85f, FluentUI::Vec2(vw - panelW - 20.0f, vh - panelH - 180.0f), panelH)) {
            FluentUI::Label(player.DisplayName() + "  Lv." + std::to_string(player.level),
                std::nullopt, FluentUI::TypographyStyle::BodyStrong);
            FluentUI::ProgressBar(battle.GetPlayerHPPercent(), FluentUI::Vec2(panelW - 24.0f, 10.0f));
            FluentUI::Label(std::to_string(player.currentHP) + " / " + std::to_string(player.maxHP),
                std::nullopt, FluentUI::TypographyStyle::Caption);
        }
        FluentUI::EndPanel();
    }

    // ─── Action / Message box (bottom center) ─────────────────────────────
    float boxW = vw * 0.65f, boxH = 110.0f;
    float boxX = (vw - boxW) * 0.5f;
    float boxY = vh - boxH - 20.0f;

    FluentUI::PanelStyle bStyle;
    bStyle.background = FluentUI::Color(0.08f, 0.08f, 0.12f, 0.95f);
    bStyle.headerBackground = FluentUI::Color(0.08f, 0.08f, 0.12f, 0.0f);
    bStyle.borderColor = FluentUI::Color(0.35f, 0.35f, 0.5f, 1.0f);
    bStyle.borderWidth = 2.0f;
    bStyle.cornerRadius = 8.0f;
    FluentUI::PushPanelStyle(bStyle);

    if (FluentUI::BeginPanel("BattleBox", FluentUI::Vec2(boxW, boxH), false,
            true, 0.92f, FluentUI::Vec2(boxX, boxY), boxH)) {

        if (state == pokemon::BattleState::PlayerChoose) {
            FluentUI::Label("What will " + battle.GetPlayerPokemon().DisplayName() + " do?",
                std::nullopt, FluentUI::TypographyStyle::Body);
            FluentUI::Spacing(6.0f);
            FluentUI::BeginHorizontal(8.0f);
            if (FluentUI::Button("[1] Fight", FluentUI::Vec2(100.0f, 28.0f)))
                battle.SelectFight();
            if (FluentUI::Button("[3] Run", FluentUI::Vec2(100.0f, 28.0f)))
                battle.SelectRun();
            FluentUI::EndHorizontal();

        } else if (state == pokemon::BattleState::MoveSelect) {
            FluentUI::Label("Choose a move:", std::nullopt, FluentUI::TypographyStyle::Body);
            FluentUI::Spacing(4.0f);
            FluentUI::BeginHorizontal(6.0f);
            auto& pkmn = battle.GetPlayerPokemon();
            for (int i = 0; i < 4; i++) {
                if (pkmn.moves[i].empty()) continue;
                auto* mv = pokemon::PokemonDB::Instance().GetMove(pkmn.moves[i]);
                std::string label = mv ? mv->name : pkmn.moves[i];
                if (pkmn.currentPP[i] <= 0) label += " (0)";
                if (FluentUI::Button(label, FluentUI::Vec2(120.0f, 28.0f)))
                    battle.SelectMove(i);
            }
            FluentUI::EndHorizontal();

        } else {
            FluentUI::Label(battle.GetCurrentMessage(), std::nullopt, FluentUI::TypographyStyle::Body);
            FluentUI::Spacing(6.0f);
            FluentUI::PushTextColor(FluentUI::Color(0.6f, 0.6f, 0.6f, 1.0f));
            FluentUI::Label("[F] Continue...", std::nullopt, FluentUI::TypographyStyle::Caption);
            FluentUI::PopTextColor();
        }
    }
    FluentUI::EndPanel();
    FluentUI::PopPanelStyle();
}
