#pragma once
#include "../Core/ECS/Entity.h"
#include <string>
#include <vector>
#include <unordered_map>

namespace scene { class Scene; class SceneManager; }
namespace scripting { struct ScriptComponent; struct PropertyDef; }
class Renderer;
class RendererUI;
class Camera;

class EditorUI {
public:
    // Legacy single-panel draw (kept for compatibility)
    void Draw(scene::Scene* scene, Renderer& renderer, Camera& camera, float deltaTime, int viewportWidth, int panelTopY = 0);

    // Multi-panel entry points (used by the new layout)
    void DrawHierarchyPanel(scene::Scene* scene, Renderer& renderer, float x, float y, float w, float h);
    void DrawInspectorPanel(scene::Scene* scene, float x, float y, float w, float h);

    void SetRendererUI(RendererUI* rui) { mRendererUI = rui; }
    ecs::Entity GetSelectedEntity() const { return mSelectedEntity; }
    void SetSelectedEntity(ecs::Entity entity) { mSelectedEntity = entity; }
    void SetScene(scene::Scene* scene) { mLastScene = scene; }

    // Asset browser content (for embedding in bottom panel)
    void DrawAssetBrowserContent() { DrawAssetBrowser(); }

private:
    void DrawSceneHierarchy(scene::Scene* scene, Renderer& renderer);
    void DrawInspector(scene::Scene* scene);
    void DrawAssetBrowser();

    // Inspector component sections (collapsible)
    void DrawTransformSection(scene::Scene* scene);
    void DrawRenderSection(scene::Scene* scene);
    void DrawLightSection(scene::Scene* scene);
    void DrawEmissiveSection(scene::Scene* scene);
    void DrawSSSSection(scene::Scene* scene);
    void DrawDissolveSection(scene::Scene* scene);
    void DrawParticleSection(scene::Scene* scene);
    void DrawAnimationSection(scene::Scene* scene);
    void DrawAudioSection(scene::Scene* scene);
    void DrawSpriteSection(scene::Scene* scene);
    void DrawSDFSection(scene::Scene* scene);
    void DrawScriptSection(scene::Scene* scene);
    void DrawScriptProperty(scripting::ScriptComponent& sc, const scripting::PropertyDef& prop);
    void DrawCameraSection(scene::Scene* scene);
    void DrawDialogueSection(scene::Scene* scene);
    void DrawZoneTransitionSection(scene::Scene* scene);
    void DrawSpawnPointSection(scene::Scene* scene);

    // Add component popup
    void DrawAddComponentMenu(scene::Scene* scene);

    RendererUI* mRendererUI = nullptr;

    ecs::Entity mSelectedEntity = ecs::NULL_ENTITY;
    scene::Scene* mLastScene = nullptr;
    int mActiveTab = 0;

    // Inspector edit buffers
    std::string mTagNameBuf;
    float mTransformPos[3]{};
    float mTransformRot[3]{};
    float mTransformScale[3]{1, 1, 1};

    // Collapsible section states
    bool mShowTransform = true;
    bool mShowRender = true;
    bool mShowLight = true;
    bool mShowEmissive = true;
    bool mShowSSS = true;
    bool mShowDissolve = false;
    bool mShowParticle = false;
    bool mShowAnimation = true;
    bool mShowAudio = false;
    bool mShowSprite = true;
    bool mShowSDF = false;
    bool mShowScript = true;
    bool mShowCamera = true;
    bool mShowDialogue = true;
    bool mShowZoneTransition = true;
    bool mShowSpawnPoint = true;
    std::string mDialogueSpeakerBuf;
    std::string mDialogueLineBuf;
    std::string mZTSceneBuf;
    std::string mZTSpawnIdBuf;
    std::string mSpawnIdBuf;

    // Editor state buffers
    std::string mSpritePathBuf;
    std::string mScriptPathBuf;
    std::unordered_map<std::string, std::string> mScriptStringBufs;
    std::string mModelPathBuf;

    // Hierarchy
    std::string mSearchFilter;

    // Asset browser
    std::string mAssetPath = "Assets";
    std::vector<std::string> mCachedFiles;
    bool mAssetsDirty = true;

    // Save/Load
    bool mShowSaveModal = false;
    bool mShowLoadModal = false;
    std::string mSaveFileName = "scene";
    std::vector<std::string> mSceneFiles;
    int mSelectedSceneFile = -1;
};
