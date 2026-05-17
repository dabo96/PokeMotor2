#pragma once
#include "EditorMode.h"
#include "../Core/Window.h"
#include "../Core/Camera.h"
#include "../Core/ThirdPersonCamera.h"
#include "../Core/CameraController.h"
#include "../Core/Scene/SceneManager.h"
#include "../Core/Scene/SceneSerializer.h"
#include "../Core/Scene/SceneTransition.h"
#include "../Rendering/Renderer.h"
#include "../Game/RendererUI.h"
#include "../Game/EditorUI.h"
#include "../Game/DebugUI.h"
#include "../Core/Audio/AudioManager.h"
#include "../Core/TweenManager.h"
#include "../Core/Debug/DebugDraw.h"
#include "../Core/Debug/DebugConsole.h"
#include "../Core/Debug/TransformGizmo.h"
#include "../Core/Scripting/ScriptSystem.h"
#include "../Core/Events/EventBus.h"
#include "../Core/Events/GameEvents.h"
#include "../Core/Pokemon/BattleSystem.h"
#include <json.hpp>
#include <string>
#include <algorithm>

/// Layout regions for the multi-panel editor.
/// All panels can be toggled independently; the 3D viewport fills the remaining space.
struct EditorLayout {
    // Panel visibility
    bool showMenuBar     = true;
    bool showToolbar     = true;
    bool showLeftPanel   = true;
    bool showRightPanel  = true;   // existing sidebar (enabled by default for backward compat)
    bool showBottomPanel = true;
    bool showStatusBar   = true;

    // Panel sizes (pixels) — Vortex Engine reference layout.
    float menuBarHeight    = 34.0f;
    float toolbarHeight    = 42.0f;
    float statusBarHeight  = 24.0f;
    float leftPanelWidth   = 280.0f;
    float rightPanelWidth  = 320.0f;
    float bottomPanelHeight = 240.0f;

    // Computed 3D viewport region (call Recalculate after changing any flag/size)
    int viewportX = 0, viewportY = 0;
    int viewportW = 0, viewportH = 0;

    void Recalculate(int windowW, int windowH) {
        int top = 0;
        if (showMenuBar)   top += static_cast<int>(menuBarHeight);
        if (showToolbar)   top += static_cast<int>(toolbarHeight);
        int bottom = 0;
        if (showStatusBar)   bottom += static_cast<int>(statusBarHeight);
        if (showBottomPanel) bottom += static_cast<int>(bottomPanelHeight);
        int left  = showLeftPanel  ? static_cast<int>(leftPanelWidth)  : 0;
        int right = showRightPanel ? static_cast<int>(rightPanelWidth) : 0;

        viewportX = left;
        viewportY = top;
        viewportW = std::max(1, windowW - left - right);
        viewportH = std::max(1, windowH - top - bottom);
    }
};

/// Main application class. Owns the window, renderer, editor UI, and game loop.
/// Orchestrates the interaction between editor tools and game systems.
///
/// The app operates in three modes (see EditorMode):
/// - Editor:  scene editing with gizmo, picking, free camera. No game logic.
/// - Playing: game runs (scripts, physics, encounters). Scene snapshot saved on enter.
/// - Paused:  game frozen, editor tools active. Resume or stop to restore snapshot.
class App {
public:
    App(const char* title, int width, int height);
    ~App();

    /// Main loop: ProcessEvents -> Update -> Render -> RenderUI -> SwapWindow
    void Run();

private:
    /// Handles SDL events, routes input to editor or game depending on EditorMode.
    void ProcessEvents();
    /// Advances game systems (only in Playing mode), gizmo sync (always), audio.
    void Update(float deltaTime);
    /// Renders the 3D scene, gizmo, and debug draw.
    void Render();
    /// Renders all UI: toolbar, editor panels, game UI, dialogue, hints.
    void RenderUI();
    /// Draws the top menu bar (File, Edit, View, Settings, Help).
    void DrawMenuBar();
    /// Draws the toolbar strip below the menu bar (Play/Stop, gizmo mode, etc.).
    void DrawToolbar();
    /// Draws the bottom panel with Assets/Console tabs.
    void DrawBottomPanel();
    /// Draws viewport overlay labels (Perspective, mode hints).
    void DrawViewportOverlay();
    /// Draws the status bar at the bottom of the window.
    void DrawStatusBar();

    Window mWindow;
    Camera mCamera;
    ThirdPersonCamera mThirdPersonCamera;
    CameraController mCameraController;
    Renderer mRenderer;
    RendererUI mRendererUI;
    EditorUI mEditorUI;
    DebugUI mDebugUI;
    scripting::ScriptSystem mScriptSystem;

    bool mRunning = true;
    float mLastFrameTime = 0.0f;
    bool mMouseCaptured = false;

    // ─── Play/Stop/Pause system ────────────────────────────────────────────
    EditorMode mEditorMode = EditorMode::Editor; ///< Current editor mode (Editor/Playing/Paused)
    nlohmann::json mSceneSnapshot;       ///< JSON snapshot of the scene taken when entering Play mode
    std::string mPlayStartSceneName;     ///< Name of the scene that was active when Play started
    Camera mPrePlayCamera;               ///< Editor camera state saved on Play, restored on Stop

    /// Snapshots the scene to JSON, captures renderer settings, and enters Playing mode.
    /// Resets game state, re-inits scripts and Lua BattleManager.
    void EnterPlayMode();

    /// Restores the scene from snapshot (writes to temp file, loads fresh via LoadFromFile).
    /// Shuts down scripts, restores editor camera, resets all game state.
    void ExitPlayMode();

    /// Toggles between Playing and Paused. In Paused: game frozen, editor tools work.
    void TogglePause();

    /// Resets all game state flags (battle, dialogue, fade, grass) and cleans up battle entities.
    void ResetGameState();

    // Editor mode: right-click drag for camera, left-click for picking/gizmo
    bool mRightMouseDown = false;
    bool mLeftMouseDown = false;
    bool mSkipNextMouseMotion = false; ///< Eats one mouse motion event after mode switch to avoid camera jump from SDL relative→normal delta

    float mDeltaTime = 0.016f;
    int mWidth, mHeight;

    // Multi-panel editor layout (replaces old kSidebarWidth)
    EditorLayout mLayout;

    // Helpers
    bool IsMouseInViewport(float mx, float my) const;
    void PickEntity(float mouseX, float mouseY);

    // Scene transitions
    enum class FadeState { None, FadingOut, FadingIn };
    FadeState mFadeState = FadeState::None;
    float mFadeProgress = 0.0f;
    scene::TransitionConfig mTransitionConfig;
    std::string mNextScene;
    std::string mNextSpawnId;
    glm::vec3 mSpawnPosition{0.0f};
    events::ListenerID mTriggerListenerID = 0;

    void StartTransition(const std::string& scene, const glm::vec3& spawnPos,
                         const scene::TransitionConfig& config = {});
    void StartTransition(const std::string& scene, const std::string& spawnId,
                         const scene::TransitionConfig& config = {});
    void UpdateTransition(float dt);

    // NPC Dialogue
    bool mDialogueActive = false;
    ecs::Entity mDialogueEntity = ecs::NULL_ENTITY;
    ecs::Entity mNearbyNPC = ecs::NULL_ENTITY;
    int mDialogueLine = 0;
    events::ListenerID mNPCTriggerListenerID = 0;

    void UpdateDialogue();
    void DrawDialogueUI();

    // Battle (in-scene, no scene change)
    bool mInBattle = false;
    int mBattlePhase = 0; // 0=none, 1=fading out, 2=battle active, 3=fading out to end
    float mGrassStepCounter = 0.0f;
    bool mInTallGrass = false;
    pokemon::BattleSystem mBattleSystem;
    pokemon::Pokemon mWildPokemonData;

    // Battle entities (spawned in current scene, cleaned up after)
    std::vector<ecs::Entity> mBattleEntities;
    std::shared_ptr<Model> mBattlePlayerModel;
    std::shared_ptr<Model> mBattleWildModel;
    std::shared_ptr<Model> mBattlePlatformModel;

    // Camera state to restore after battle
    glm::vec3 mPreBattleCamPos{0.0f};
    glm::vec3 mPreBattleCamFront{0.0f};
    float mPreBattleCamZoom = 45.0f;

    void TryWildEncounter(float dt);
    void StartBattle(const pokemon::Pokemon& wild);
    void UpdateBattle();
    void SpawnBattleEntities();
    void CleanupBattleEntities();
    void DrawBattleUI();
};
