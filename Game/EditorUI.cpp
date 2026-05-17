#include "EditorUI.h"
#include "EditorIcons.h"
#include "RendererUI.h"
#include "../Core/Scene/Scene.h"
#include "../Core/ECS/Registry.h"
#include "../Core/ECS/CommonComponents.h"
#include "../Rendering/Renderer.h"
#include "../Rendering/Animator.h"
#include "../Core/Camera.h"
#include "../Core/Scripting/ScriptComponent.h"
#include "../Core/Scripting/ScriptProperty.h"
#include "../Core/Scripting/ScriptEngine.h"
#include "../Core/Scene/SceneSerializer.h"
#include "../Core/Scene/SceneManager.h"
#include <FluentGUI.h>
#include <glm/gtc/quaternion.hpp>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include "../Core/ResourceManager.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// Helper: collapsible section header (returns true if section is open)
static bool SectionHeader(const char* label, bool* open) {
    using namespace FluentUI;
    bool clicked = TreeNode(label, label, open, nullptr);
    return *open;
}

void EditorUI::Draw(scene::Scene* scene, Renderer& renderer, Camera& camera,
                    float deltaTime, int viewportWidth, int panelTopY) {
    using namespace FluentUI;
    auto* ctx = GetContext();
    if (!ctx) return;

    mLastScene = scene;

    float panelX = static_cast<float>(viewportWidth);
    float sidebarWidth = ctx->renderer.GetViewportSize().x - panelX;
    float availableHeight = ctx->renderer.GetViewportSize().y - static_cast<float>(panelTopY);

    float editorPanelY = static_cast<float>(panelTopY) + availableHeight * 0.5f;
    float editorPanelHeight = availableHeight * 0.5f;

    if (BeginPanel("Editor", Vec2(sidebarWidth, editorPanelHeight), false,
                   false, 1.0f, Vec2(panelX, editorPanelY), editorPanelHeight)) {

        std::vector<std::string> tabs = {"Hierarchy", "Inspector", "Assets"};
        if (BeginTabView("EditorTabs", &mActiveTab, tabs, Vec2(sidebarWidth - 16.0f, editorPanelHeight - 40.0f))) {
            switch (mActiveTab) {
                case 0: DrawSceneHierarchy(scene, renderer); break;
                case 1: DrawInspector(scene); break;
                case 2: DrawAssetBrowser(); break;
            }
            EndTabView();
        }
    }
    EndPanel();
}

// ─── Standalone Panel Entry Points ──────────────────────────────────────────

void EditorUI::DrawHierarchyPanel(scene::Scene* scene, Renderer& renderer,
                                   float x, float y, float w, float h) {
    using namespace FluentUI;
    mLastScene = scene;

    if (BeginPanel("Scene Hierarchy", Vec2(w, h), false,
                   false, 1.0f, Vec2(x, y), h)) {
        static int leftTab = 0;
        std::vector<std::pair<std::string, uint32_t>> tabs = {
            {"Hierarchy", Icons::Layout},
            {"Layers",    Icons::GridN2XN2},
        };
        if (BeginTabView("LeftTabs", &leftTab, tabs, Vec2(w - 16.0f, h - 40.0f))) {
            if (leftTab == 0) {
                DrawSceneHierarchy(scene, renderer);
            } else {
                Label("Layers", std::nullopt, TypographyStyle::Caption);
                Spacing(4.0f);
                static std::vector<std::string> layers = {"Default", "UI", "FX", "Player", "Enemies"};
                for (size_t i = 0; i < layers.size(); ++i) {
                    bool v = true;
                    Checkbox(layers[i] + "##layerVis" + std::to_string(i), &v);
                }
            }
            EndTabView();
        }
    }
    EndPanel();
}

void EditorUI::DrawInspectorPanel(scene::Scene* scene,
                                   float x, float y, float w, float h) {
    using namespace FluentUI;
    mLastScene = scene;

    if (BeginPanel("Properties", Vec2(w, h), false,
                   false, 1.0f, Vec2(x, y), h)) {
        static int rightTab = 0;
        std::vector<std::pair<std::string, uint32_t>> tabs = {
            {"Inspector", Icons::Settings},
            {"Profiler",  Icons::Activity},
        };
        if (BeginTabView("RightTabs", &rightTab, tabs, Vec2(w - 16.0f, h - 40.0f))) {
            if (rightTab == 0) {
                DrawInspector(scene);
            } else {
                // Lightweight profiler tab
                Label("Profiler", std::nullopt, TypographyStyle::BodyStrong);
                Spacing(4.0f);
                auto* ctx = FluentUI::GetContext();
                const auto& p = ctx->perfCounters;
                char buf[256];
                snprintf(buf, sizeof(buf), "CPU: %.2f ms", p.cpuFrameTimeMs);
                Label(buf, std::nullopt, TypographyStyle::Caption);
                snprintf(buf, sizeof(buf), "Draw calls: %u", p.drawCalls);
                Label(buf, std::nullopt, TypographyStyle::Caption);
                snprintf(buf, sizeof(buf), "Vertices: %u", p.vertexCount);
                Label(buf, std::nullopt, TypographyStyle::Caption);
                snprintf(buf, sizeof(buf), "Widgets: %u", p.widgetNodeCount);
                Label(buf, std::nullopt, TypographyStyle::Caption);
                snprintf(buf, sizeof(buf), "Text cache: %u hits / %u misses",
                         p.textCacheHits, p.textCacheMisses);
                Label(buf, std::nullopt, TypographyStyle::Caption);
            }
            EndTabView();
        }
    }
    EndPanel();
}

// ─── Hierarchy ───────────────────────────────────────────────────────────────

void EditorUI::DrawSceneHierarchy(scene::Scene* scene, Renderer& renderer) {
    using namespace FluentUI;

    if (!scene) { Label("No active scene"); return; }

    // Toolbar: create/delete entity
    if (Button("+Entity", Vec2(70.0f, 24.0f))) {
        auto entity = scene->CreateEntity("New Entity");
        auto& reg = scene->GetRegistry();
        reg.AddComponent<ecs::TransformComponent>(entity);
        mSelectedEntity = entity;
    }
    SameLine();
    if (mSelectedEntity != ecs::NULL_ENTITY) {
        if (Button("Delete", Vec2(55.0f, 24.0f))) {
            auto& reg = scene->GetRegistry();
            // Clean up parent-child relationships before destroying
            if (reg.HasComponent<ecs::ChildrenComponent>(mSelectedEntity)) {
                auto& children = reg.GetComponent<ecs::ChildrenComponent>(mSelectedEntity).children;
                for (auto child : children) {
                    if (reg.IsAlive(child))
                        reg.RemoveComponent<ecs::ParentComponent>(child);
                }
            }
            if (reg.HasComponent<ecs::ParentComponent>(mSelectedEntity)) {
                scene->RemoveParent(mSelectedEntity);
            }
            reg.DestroyEntity(mSelectedEntity);
            mSelectedEntity = ecs::NULL_ENTITY;
        }
    }

    // Save / Load buttons
    SameLine();
    if (Button("Save", Vec2(45.0f, 24.0f))) {
        mShowSaveModal = true;
        mSaveFileName = scene->GetName();
    }
    SameLine();
    if (Button("Load", Vec2(45.0f, 24.0f))) {
        mShowLoadModal = true;
        mSceneFiles.clear();
        mSelectedSceneFile = -1;
        try {
            for (auto& entry : std::filesystem::directory_iterator("Assets/Scenes")) {
                if (entry.path().extension() == ".json") {
                    mSceneFiles.push_back(entry.path().filename().string());
                }
            }
            std::sort(mSceneFiles.begin(), mSceneFiles.end());
        } catch (...) {}
    }

    // Save modal
    if (mShowSaveModal) {
        if (BeginModal("SaveScene", "Save Scene", &mShowSaveModal, Vec2(280.0f, 120.0f))) {
            TextInput("Filename##save", &mSaveFileName, 220.0f);
            Spacing(8.0f);
            if (Button("Save##confirm", Vec2(100.0f, 28.0f))) {
                if (mRendererUI)
                    scene->rendererSettings = mRendererUI->CaptureSettings();
                std::string path = "Assets/Scenes/" + mSaveFileName + ".json";
                scene::SceneSerializer::SaveToFile(*scene, path);
                mShowSaveModal = false;
            }
            SameLine();
            if (Button("Cancel##save", Vec2(80.0f, 28.0f))) {
                mShowSaveModal = false;
            }
            EndModal();
        }
    }

    // Load modal
    if (mShowLoadModal) {
        if (BeginModal("LoadScene", "Load Scene", &mShowLoadModal, Vec2(280.0f, 200.0f))) {
            if (!mSceneFiles.empty()) {
                BeginListView("SceneList", Vec2(260.0f, 120.0f), &mSelectedSceneFile, mSceneFiles);
                EndListView();
            } else {
                Label("No scene files in Assets/Scenes/");
            }
            Spacing(8.0f);
            if (mSelectedSceneFile >= 0 && mSelectedSceneFile < static_cast<int>(mSceneFiles.size())) {
                if (Button("Load##confirm", Vec2(100.0f, 28.0f))) {
                    std::string path = "Assets/Scenes/" + mSceneFiles[mSelectedSceneFile];
                    auto loaded = scene::SceneSerializer::LoadFromFile(path);
                    if (loaded) {
                        if (mRendererUI && !loaded->rendererSettings.empty())
                            mRendererUI->ApplySettings(loaded->rendererSettings, renderer);
                        auto& sm = scene::SceneManager::Instance();
                        sm.RegisterScene(loaded->GetName(), [loaded]() { return loaded; });
                        sm.ChangeScene(loaded->GetName());
                        mSelectedEntity = ecs::NULL_ENTITY;
                    }
                    mShowLoadModal = false;
                }
                SameLine();
            }
            if (Button("Cancel##load", Vec2(80.0f, 28.0f))) {
                mShowLoadModal = false;
            }
            EndModal();
        }
    }

    Spacing(4.0f);

    // Search filter
    TextInput("Search##hier", &mSearchFilter, 200.0f);
    Spacing(4.0f);

    auto& reg = scene->GetRegistry();
    const auto& entities = reg.GetAliveEntities();

    std::vector<ecs::Entity> sorted(entities.begin(), entities.end());
    std::sort(sorted.begin(), sorted.end());

    if (BeginTreeView("SceneTree", Vec2(0.0f, 0.0f))) {
        for (auto entity : sorted) {
            // Skip children at root level
            if (reg.HasComponent<ecs::ParentComponent>(entity) &&
                reg.GetComponent<ecs::ParentComponent>(entity).parent != ecs::NULL_ENTITY) {
                continue;
            }

            std::string name;
            if (reg.HasComponent<ecs::TagComponent>(entity)) {
                name = reg.GetComponent<ecs::TagComponent>(entity).name;
            }
            if (name.empty()) name = "Entity " + std::to_string(ecs::GetEntityIndex(entity));

            // Apply search filter
            if (!mSearchFilter.empty()) {
                std::string nameLower = name;
                std::string filterLower = mSearchFilter;
                std::transform(nameLower.begin(), nameLower.end(), nameLower.begin(), ::tolower);
                std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(), ::tolower);
                if (nameLower.find(filterLower) == std::string::npos) continue;
            }

            // Determine icon type based on components
            EditorIcons::Type iconType = EditorIcons::Type::Object;
            if (name.find("Camera") != std::string::npos)
                iconType = EditorIcons::Type::Camera;
            else if (reg.HasComponent<ecs::PointLightComponent>(entity))
                iconType = EditorIcons::Type::Light;
            else if (reg.HasComponent<ecs::SpotLightComponent>(entity))
                iconType = EditorIcons::Type::SpotLight;
            else if (reg.HasComponent<ecs::SpriteComponent>(entity))
                iconType = EditorIcons::Type::Sprite;
            else if (reg.HasComponent<ecs::ParticleEmitterComponent>(entity))
                iconType = EditorIcons::Type::Particle;
            else if (reg.HasComponent<ecs::AudioSourceComponent>(entity))
                iconType = EditorIcons::Type::Audio;
            else if (reg.HasComponent<ecs::RenderComponent>(entity))
                iconType = EditorIcons::Type::Mesh;

            std::string displayName = name;

            bool isSelected = (entity == mSelectedEntity);
            bool isOpen = false;

            bool hasChildren = reg.HasComponent<ecs::ChildrenComponent>(entity) &&
                              !reg.GetComponent<ecs::ChildrenComponent>(entity).children.empty();

            if (TreeNode(std::to_string(entity), displayName, hasChildren ? &isOpen : nullptr, &isSelected)) {
                if (isSelected) mSelectedEntity = entity;
            }

            // Draw icon in the 20px slot before the text
            {
                auto* c = FluentUI::GetContext();
                float iconSize = 14.0f;
                // Icon X: after expand button area, in the icon slot
                float expandSpace = hasChildren ? 18.0f : 0.0f;
                float iconX = c->lastItemPos.x + expandSpace + 4.0f;
                float iconY = c->lastItemPos.y + (c->lastItemSize.y - iconSize) * 0.5f;
                FluentUI::Color iconColor(0.6f, 0.6f, 0.6f, 0.9f);
                EditorIcons::Draw(c->renderer, iconType,
                    FluentUI::Vec2(iconX, iconY), iconSize, iconColor);
            }

            if (hasChildren && isOpen) {
                TreeNodePush();
                auto& children = reg.GetComponent<ecs::ChildrenComponent>(entity).children;
                for (auto child : children) {
                    if (!reg.IsAlive(child)) continue;
                    std::string childName;
                    if (reg.HasComponent<ecs::TagComponent>(child))
                        childName = reg.GetComponent<ecs::TagComponent>(child).name;
                    if (childName.empty()) childName = "Entity " + std::to_string(ecs::GetEntityIndex(child));

                    EditorIcons::Type childIconType = EditorIcons::Type::Object;
                    if (reg.HasComponent<ecs::RenderComponent>(child)) childIconType = EditorIcons::Type::Mesh;
                    else if (reg.HasComponent<ecs::SpriteComponent>(child)) childIconType = EditorIcons::Type::Sprite;
                    else if (reg.HasComponent<ecs::PointLightComponent>(child)) childIconType = EditorIcons::Type::Light;

                    bool childSelected = (child == mSelectedEntity);
                    if (TreeNode(std::to_string(child), childName, nullptr, &childSelected)) {
                        if (childSelected) mSelectedEntity = child;
                    }
                    {
                        auto* c = FluentUI::GetContext();
                        float is = 14.0f;
                        float ix = c->lastItemPos.x + 4.0f;  // no expand button for leaves
                        float iy = c->lastItemPos.y + (c->lastItemSize.y - is) * 0.5f;
                        EditorIcons::Draw(c->renderer, childIconType,
                            FluentUI::Vec2(ix, iy), is, FluentUI::Color(0.6f, 0.6f, 0.6f, 0.9f));
                    }
                }
                TreeNodePop();
            }
        }
        EndTreeView();
    }

    Spacing(4.0f);
    char buf[64];
    snprintf(buf, sizeof(buf), "%zu entities", entities.size());
    Label(buf, std::nullopt, TypographyStyle::Caption);
}

// ─── Inspector ───────────────────────────────────────────────────────────────

void EditorUI::DrawInspector(scene::Scene* scene) {
    using namespace FluentUI;

    if (!scene || mSelectedEntity == ecs::NULL_ENTITY) {
        Label("Select an entity to inspect");
        return;
    }

    auto& reg = scene->GetRegistry();
    if (!reg.IsAlive(mSelectedEntity)) {
        mSelectedEntity = ecs::NULL_ENTITY;
        Label("Entity was destroyed");
        return;
    }

    // Header with entity info
    std::string headerName;
    if (reg.HasComponent<ecs::TagComponent>(mSelectedEntity)) {
        auto& tag = reg.GetComponent<ecs::TagComponent>(mSelectedEntity);
        headerName = tag.name;
        mTagNameBuf = tag.name;
        if (TextInput("Name", &mTagNameBuf, 180.0f)) {
            tag.name = mTagNameBuf;
        }
    } else {
        // Entity has no TagComponent — add one so it can be named
        auto& tag = reg.AddComponent<ecs::TagComponent>(mSelectedEntity);
        tag.name = "Entity " + std::to_string(ecs::GetEntityIndex(mSelectedEntity));
        mTagNameBuf = tag.name;
        if (TextInput("Name", &mTagNameBuf, 180.0f)) {
            tag.name = mTagNameBuf;
        }
    }

    Spacing(4.0f);

    // Component sections (collapsible)
    if (reg.HasComponent<ecs::TransformComponent>(mSelectedEntity)) DrawTransformSection(scene);
    if (reg.HasComponent<ecs::RenderComponent>(mSelectedEntity)) DrawRenderSection(scene);
    if (reg.HasComponent<ecs::PointLightComponent>(mSelectedEntity) ||
        reg.HasComponent<ecs::SpotLightComponent>(mSelectedEntity)) DrawLightSection(scene);
    if (reg.HasComponent<ecs::EmissiveComponent>(mSelectedEntity)) DrawEmissiveSection(scene);
    if (reg.HasComponent<ecs::SSSComponent>(mSelectedEntity)) DrawSSSSection(scene);
    if (reg.HasComponent<ecs::DissolveComponent>(mSelectedEntity)) DrawDissolveSection(scene);
    if (reg.HasComponent<ecs::ParticleEmitterComponent>(mSelectedEntity)) DrawParticleSection(scene);
    if (reg.HasComponent<ecs::AnimationComponent>(mSelectedEntity)) DrawAnimationSection(scene);
    if (reg.HasComponent<ecs::AudioSourceComponent>(mSelectedEntity)) DrawAudioSection(scene);
    if (reg.HasComponent<ecs::SpriteComponent>(mSelectedEntity)) DrawSpriteSection(scene);
    if (reg.HasComponent<ecs::SDFComponent>(mSelectedEntity)) DrawSDFSection(scene);
    if (reg.HasComponent<scripting::ScriptComponent>(mSelectedEntity)) DrawScriptSection(scene);
    if (reg.HasComponent<ecs::ThirdPersonCameraComponent>(mSelectedEntity)) DrawCameraSection(scene);
    if (reg.HasComponent<ecs::DialogueComponent>(mSelectedEntity)) DrawDialogueSection(scene);
    if (reg.HasComponent<ecs::ZoneTransitionComponent>(mSelectedEntity)) DrawZoneTransitionSection(scene);
    if (reg.HasComponent<ecs::SpawnPointComponent>(mSelectedEntity)) DrawSpawnPointSection(scene);

    Spacing(8.0f);

    // Add Component button
    DrawAddComponentMenu(scene);
}

// ─── Component Sections ──────────────────────────────────────────────────────

void EditorUI::DrawTransformSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Transform", &mShowTransform)) return;

    auto& t = scene->GetRegistry().GetComponent<ecs::TransformComponent>(mSelectedEntity);

    mTransformPos[0] = t.position.x; mTransformPos[1] = t.position.y; mTransformPos[2] = t.position.z;
    if (DragFloat3("Position", mTransformPos, 0.1f, -100.0f, 100.0f)) {
        t.position = glm::vec3(mTransformPos[0], mTransformPos[1], mTransformPos[2]);
        t.worldMatrix = t.GetMatrix();
    }
    Tooltip("Drag to move, double-click to type exact values");

    glm::vec3 euler = glm::degrees(glm::eulerAngles(t.rotation));
    mTransformRot[0] = euler.x; mTransformRot[1] = euler.y; mTransformRot[2] = euler.z;
    if (DragFloat3("Rotation", mTransformRot, 1.0f, -180.0f, 180.0f)) {
        t.rotation = glm::quat(glm::radians(glm::vec3(mTransformRot[0], mTransformRot[1], mTransformRot[2])));
        t.worldMatrix = t.GetMatrix();
    }

    mTransformScale[0] = t.scale.x; mTransformScale[1] = t.scale.y; mTransformScale[2] = t.scale.z;
    if (DragFloat3("Scale", mTransformScale, 0.05f, 0.01f, 20.0f)) {
        t.scale = glm::vec3(mTransformScale[0], mTransformScale[1], mTransformScale[2]);
        t.worldMatrix = t.GetMatrix();
    }

    Separator();
}

void EditorUI::DrawRenderSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Render", &mShowRender)) return;

    auto& reg = scene->GetRegistry();
    auto& rc = reg.GetComponent<ecs::RenderComponent>(mSelectedEntity);
    Checkbox("Visible", &rc.visible);
    Checkbox("Cast Shadow", &rc.castShadow);
    mModelPathBuf = rc.modelPath;
    if (TextInput("Model##render", &mModelPathBuf, 180.0f, false, std::nullopt, "Assets/Models/model.gltf")) {
        rc.modelPath = mModelPathBuf;
        if (!mModelPathBuf.empty()) {
            auto model = ResourceManager::Instance().LoadModel(mModelPathBuf);
            rc.model = model.get();
        }
    }
    if (rc.model) Label("Status: loaded", std::nullopt, TypographyStyle::Caption);
    else Label("Status: no model", std::nullopt, TypographyStyle::Caption);
    if (Button("Remove##render", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::RenderComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawLightSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Light", &mShowLight)) return;

    auto& reg = scene->GetRegistry();

    if (reg.HasComponent<ecs::PointLightComponent>(mSelectedEntity)) {
        auto& pl = reg.GetComponent<ecs::PointLightComponent>(mSelectedEntity);
        Label("Type: Point Light", std::nullopt, TypographyStyle::Caption);
        DragFloat("Intensity##pl", &pl.intensity, 0.5f, 0.0f, 100.0f, "%.1f");
        Color plColor(pl.color.x, pl.color.y, pl.color.z, 1.0f);
        if (ColorPicker("Color##pl", &plColor)) {
            pl.color = glm::vec3(plColor.r, plColor.g, plColor.b);
        }
        if (Button("Remove##pl", Vec2(65.0f, 22.0f))) {
            reg.RemoveComponent<ecs::PointLightComponent>(mSelectedEntity);
        }
    }

    if (reg.HasComponent<ecs::SpotLightComponent>(mSelectedEntity)) {
        auto& sl = reg.GetComponent<ecs::SpotLightComponent>(mSelectedEntity);
        Label("Type: Spot Light", std::nullopt, TypographyStyle::Caption);
        DragFloat("Intensity##sl", &sl.intensity, 0.5f, 0.0f, 100.0f, "%.1f");
        Color slColor(sl.color.x, sl.color.y, sl.color.z, 1.0f);
        if (ColorPicker("Color##sl", &slColor)) {
            sl.color = glm::vec3(slColor.r, slColor.g, slColor.b);
        }
        SliderFloat("Cut Off##sl", &sl.cutOff, 0.0f, 1.0f, 140.0f, "%.3f");
        Tooltip("Cosine of inner cone angle");
        SliderFloat("Outer Cut Off##sl", &sl.outerCutOff, 0.0f, 1.0f, 140.0f, "%.3f");
        Tooltip("Cosine of outer cone angle");
        if (Button("Remove##sl", Vec2(65.0f, 22.0f))) {
            reg.RemoveComponent<ecs::SpotLightComponent>(mSelectedEntity);
        }
    }

    Separator();
}

void EditorUI::DrawEmissiveSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Emissive", &mShowEmissive)) return;

    auto& em = scene->GetRegistry().GetComponent<ecs::EmissiveComponent>(mSelectedEntity);
    auto& regEm = scene->GetRegistry();
    DragFloat("Intensity##em", &em.intensity, 0.5f, 0.0f, 50.0f, "%.1f");
    Color emColor(em.color.x, em.color.y, em.color.z, 1.0f);
    if (ColorPicker("Color##em", &emColor)) {
        em.color = glm::vec3(emColor.r, emColor.g, emColor.b);
    }
    if (Button("Remove##emissive", Vec2(65.0f, 22.0f))) {
        regEm.RemoveComponent<ecs::EmissiveComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawSSSSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Subsurface", &mShowSSS)) return;

    auto& reg = scene->GetRegistry();
    auto& sss = reg.GetComponent<ecs::SSSComponent>(mSelectedEntity);
    SliderFloat("Strength##sss", &sss.strength, 0.0f, 1.0f, 140.0f, "%.2f");
    Color sssTint(sss.tintColor.x, sss.tintColor.y, sss.tintColor.z, 1.0f);
    if (ColorPicker("Tint##sss", &sssTint)) {
        sss.tintColor = glm::vec3(sssTint.r, sssTint.g, sssTint.b);
    }
    if (Button("Remove##sss", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::SSSComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawDissolveSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Dissolve", &mShowDissolve)) return;

    auto& reg = scene->GetRegistry();
    auto& dis = reg.GetComponent<ecs::DissolveComponent>(mSelectedEntity);
    Checkbox("Active##dis", &dis.active);
    SliderFloat("Amount##dis", &dis.amount, 0.0f, 1.0f, 140.0f, "%.2f");
    SliderFloat("Speed##dis", &dis.speed, 0.0f, 5.0f, 140.0f, "%.1f");
    SliderFloat("Edge Width##dis", &dis.edgeWidth, 0.0f, 0.2f, 140.0f, "%.3f");
    Checkbox("Reverse##dis", &dis.reverse);
    if (Button("Remove##dissolve", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::DissolveComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawParticleSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Particles", &mShowParticle)) return;

    auto& reg = scene->GetRegistry();
    auto& pe = reg.GetComponent<ecs::ParticleEmitterComponent>(mSelectedEntity);
    DragFloat("Emit Rate", &pe.config.emitRate, 1.0f, 0.0f, 200.0f, "%.0f");
    DragFloat("Spread##pe", &pe.config.spread, 0.01f, 0.0f, 3.14f, "%.2f");
    DragFloat("Min Speed", &pe.config.minSpeed, 0.1f, 0.0f, 10.0f, "%.1f");
    DragFloat("Max Speed", &pe.config.maxSpeed, 0.1f, 0.0f, 10.0f, "%.1f");
    DragFloat("Start Size", &pe.config.startSize, 0.01f, 0.0f, 1.0f, "%.2f");
    DragFloat("End Size", &pe.config.endSize, 0.01f, 0.0f, 1.0f, "%.2f");
    if (Button("Remove##particle", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::ParticleEmitterComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawAnimationSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Animation", &mShowAnimation)) return;

    auto& animComp = scene->GetRegistry().GetComponent<ecs::AnimationComponent>(mSelectedEntity);
    if (animComp.animator) {
        int clipCount = animComp.animator->GetClipCount();
        char clipBuf[128];
        snprintf(clipBuf, sizeof(clipBuf), "Clips: %d | Current: %d", clipCount, animComp.currentClip);
        Label(clipBuf, std::nullopt, TypographyStyle::Caption);

        if (animComp.playing) {
            if (Button("Stop##anim", Vec2(55.0f, 24.0f))) {
                animComp.playing = false;
                animComp.animator->Stop();
            }
        } else {
            if (Button("Play##anim", Vec2(55.0f, 24.0f))) {
                int clip = animComp.currentClip >= 0 ? animComp.currentClip : 0;
                if (clip < clipCount) {
                    animComp.animator->PlayClip(clip, animComp.loop);
                    animComp.currentClip = clip;
                    animComp.playing = true;
                }
            }
        }
        Checkbox("Loop##anim", &animComp.loop);
    } else {
        Label("No animator", std::nullopt, TypographyStyle::Caption);
    }
    if (Button("Remove##animation", Vec2(65.0f, 22.0f))) {
        scene->GetRegistry().RemoveComponent<ecs::AnimationComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawAudioSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Audio", &mShowAudio)) return;

    auto& reg = scene->GetRegistry();
    auto& as = reg.GetComponent<ecs::AudioSourceComponent>(mSelectedEntity);
    TextInput("Clip##audio", &as.clipName, 140.0f);
    SliderFloat("Volume##audio", &as.volume, 0.0f, 1.0f, 140.0f, "%.2f");
    Checkbox("Loop##audio", &as.loop);
    Checkbox("Play On Start##audio", &as.playOnStart);
    if (Button("Remove##audio", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::AudioSourceComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawSpriteSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Sprite", &mShowSprite)) return;

    auto& sprite = scene->GetRegistry().GetComponent<ecs::SpriteComponent>(mSelectedEntity);

    // Texture path + load
    mSpritePathBuf = sprite.texturePath;
    if (TextInput("Texture##sprite", &mSpritePathBuf, 180.0f, false, std::nullopt, "path/to/sprite.png")) {
        sprite.texturePath = mSpritePathBuf;
        if (!mSpritePathBuf.empty()) {
            sprite.textureID = ResourceManager::Instance().LoadTexture(mSpritePathBuf, true);
        }
    }
    if (sprite.textureID) {
        char texBuf[64];
        snprintf(texBuf, sizeof(texBuf), "Loaded (ID: %u)", sprite.textureID);
        Label(texBuf, std::nullopt, TypographyStyle::Caption);
    }

    Spacing(4.0f);

    // Visibility
    Checkbox("Visible##sprite", &sprite.visible);
    Checkbox("Cast Shadow##sprite", &sprite.castShadow);
    Checkbox("Unlit##sprite", &sprite.unlit);
    Checkbox("Flip X##sprite", &sprite.flipX);
    Checkbox("Flip Y##sprite", &sprite.flipY);

    Spacing(4.0f);

    // Size
    float spriteSize[2] = { sprite.size.x, sprite.size.y };
    if (DragFloat("Width##sprite", &spriteSize[0], 0.05f, 0.01f, 50.0f, "%.2f"))
        sprite.size.x = spriteSize[0];
    if (DragFloat("Height##sprite", &spriteSize[1], 0.05f, 0.01f, 50.0f, "%.2f"))
        sprite.size.y = spriteSize[1];

    // Color tint
    Color spriteTint(sprite.color.r, sprite.color.g, sprite.color.b, sprite.color.a);
    if (ColorPicker("Tint##sprite", &spriteTint)) {
        sprite.color = glm::vec4(spriteTint.r, spriteTint.g, spriteTint.b, spriteTint.a);
    }

    // Alpha clip
    SliderFloat("Alpha Clip##sprite", &sprite.alphaClip, 0.0f, 1.0f, 140.0f, "%.2f");
    Tooltip("Fragments below this alpha are discarded");

    Spacing(4.0f);

    // Billboard mode
    int bbMode = static_cast<int>(sprite.billboardMode);
    std::vector<std::string> bbModes = { "Full (Spherical)", "Axis-Y (Cylindrical)", "None" };
    if (ComboBox("Billboard##sprite", &bbMode, bbModes, 160.0f)) {
        sprite.billboardMode = static_cast<ecs::SpriteComponent::BillboardMode>(bbMode);
    }

    Spacing(4.0f);

    // Material
    Label("Material", std::nullopt, TypographyStyle::Caption);
    SliderFloat("Metallic##sprite", &sprite.metallic, 0.0f, 1.0f, 140.0f, "%.2f");
    SliderFloat("Roughness##sprite", &sprite.roughness, 0.0f, 1.0f, 140.0f, "%.2f");

    Spacing(4.0f);

    // Sprite sheet
    Label("Sprite Sheet", std::nullopt, TypographyStyle::Caption);
    DragInt("Columns##sprite", &sprite.sheetGridSize.x, 1.0f, 1, 64);
    DragInt("Rows##sprite", &sprite.sheetGridSize.y, 1.0f, 1, 64);
    int maxFrame = glm::max(sprite.sheetGridSize.x * sprite.sheetGridSize.y - 1, 0);
    SliderInt("Frame##sprite", &sprite.currentFrame, 0, maxFrame, 140.0f);

    Spacing(4.0f);

    // Animation
    Label("Animation", std::nullopt, TypographyStyle::Caption);
    Checkbox("Animated##sprite", &sprite.animated);
    if (sprite.animated) {
        DragFloat("Frame Rate##sprite", &sprite.frameRate, 0.5f, 0.1f, 60.0f, "%.1f fps");
        DragInt("Start Frame##sprite", &sprite.frameStart, 1.0f, 0, maxFrame);
        DragInt("End Frame##sprite", &sprite.frameEnd, 1.0f, 0, maxFrame);
        Checkbox("Loop##sprite", &sprite.looping);
    }
    if (Button("Remove##sprite", Vec2(65.0f, 22.0f))) {
        scene->GetRegistry().RemoveComponent<ecs::SpriteComponent>(mSelectedEntity);
    }

    Separator();
}

void EditorUI::DrawSDFSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("SDF", &mShowSDF)) return;

    auto& reg = scene->GetRegistry();
    auto& sdf = reg.GetComponent<ecs::SDFComponent>(mSelectedEntity);
    char buf[64];
    snprintf(buf, sizeof(buf), "Res: %d | %s", sdf.resolution, sdf.generated ? "Generated" : "Pending");
    Label(buf, std::nullopt, TypographyStyle::Caption);
    if (Button("Remove##sdf", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::SDFComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawScriptSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Script", &mShowScript)) return;

    auto& sc = scene->GetRegistry().GetComponent<scripting::ScriptComponent>(mSelectedEntity);
    mScriptPathBuf = sc.scriptPath;
    if (TextInput("Path##script", &mScriptPathBuf, 180.0f, false, std::nullopt, "Scripts/my_script.lua")) {
        sc.scriptPath = mScriptPathBuf;
    }
    if (sc.initialized)
        Label("Status: Active", std::nullopt, TypographyStyle::Caption);
    else
        Label("Status: Not initialized", std::nullopt, TypographyStyle::Caption);

    // Property inspector (C3) — show even when not initialized (like Unity)
    if (!sc.scriptPath.empty()) {
        // Ensure schema is loaded even in Editor mode
        if (!sc.propertySchema) {
            auto& engine = scripting::ScriptEngine::Instance();
            // Try loading the script to extract schema (doesn't create an instance)
            sol::table classTable = engine.LoadScript(sc.scriptPath);
            if (classTable.valid()) {
                sc.propertySchema = &engine.GetPropertySchema(sc.scriptPath);
            }
        }

        if (sc.propertySchema && !sc.propertySchema->properties.empty()) {
            Spacing(4.0f);
            Label("Properties", std::nullopt, TypographyStyle::BodyStrong);
            for (const auto& prop : sc.propertySchema->properties) {
                DrawScriptProperty(sc, prop);
            }
            Spacing(4.0f);
        }
    }

    if (Button("Remove##script", Vec2(65.0f, 22.0f))) {
        scene->GetRegistry().RemoveComponent<scripting::ScriptComponent>(mSelectedEntity);
    }
    Separator();
}

// Helper to safely read sol2 values without get_or ambiguity
namespace {
    template<typename T>
    T solRead(const sol::object& obj, T fallback) {
        if (obj.valid() && obj.is<T>()) return obj.as<T>();
        return fallback;
    }
    float solReadF(const sol::table& t, int idx, float fallback) {
        sol::object o = t[idx];
        if (o.valid() && o.is<float>()) return o.as<float>();
        if (o.valid() && o.is<double>()) return static_cast<float>(o.as<double>());
        return fallback;
    }
}

void EditorUI::DrawScriptProperty(scripting::ScriptComponent& sc, const scripting::PropertyDef& prop) {
    using namespace FluentUI;

    bool hasInstance = sc.instance.valid();
    std::string uid = "##sp_" + prop.name;

    // Helper: get current value from live instance (Play) or overrides/defaults (Editor)
    auto getFloat = [&]() -> float {
        if (hasInstance) return solRead<float>(sc.instance[prop.name], 0.0f);
        if (sc.propertyOverrides.contains(prop.name)) return sc.propertyOverrides[prop.name].get<float>();
        return std::get<float>(prop.defaultValue);
    };
    auto getInt = [&]() -> int {
        if (hasInstance) return solRead<int>(sc.instance[prop.name], 0);
        if (sc.propertyOverrides.contains(prop.name)) return sc.propertyOverrides[prop.name].get<int>();
        return std::get<int>(prop.defaultValue);
    };
    auto getBool = [&]() -> bool {
        if (hasInstance) return solRead<bool>(sc.instance[prop.name], false);
        if (sc.propertyOverrides.contains(prop.name)) return sc.propertyOverrides[prop.name].get<bool>();
        return std::get<bool>(prop.defaultValue);
    };
    auto getString = [&]() -> std::string {
        if (hasInstance) return solRead<std::string>(sc.instance[prop.name], std::string(""));
        if (sc.propertyOverrides.contains(prop.name)) return sc.propertyOverrides[prop.name].get<std::string>();
        return std::get<std::string>(prop.defaultValue);
    };
    auto getVec3 = [&]() -> glm::vec3 {
        if (hasInstance) {
            sol::object obj = sc.instance[prop.name];
            if (obj.get_type() == sol::type::table) {
                sol::table t = obj.as<sol::table>();
                return {solReadF(t, 1, 0.0f), solReadF(t, 2, 0.0f), solReadF(t, 3, 0.0f)};
            }
        }
        if (sc.propertyOverrides.contains(prop.name) && sc.propertyOverrides[prop.name].is_array()) {
            auto& a = sc.propertyOverrides[prop.name];
            return {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()};
        }
        return std::get<glm::vec3>(prop.defaultValue);
    };

    switch (prop.type) {
    case scripting::PropertyType::Float: {
        float val = getFloat();
        float lo = prop.hasRange ? prop.min : -1000.0f;
        float hi = prop.hasRange ? prop.max : 1000.0f;
        float speed = prop.hasRange ? (prop.max - prop.min) * 0.005f : 0.1f;
        if (DragFloat((prop.name + uid).c_str(), &val, speed, lo, hi, "%.2f")) {
            if (hasInstance) sc.instance[prop.name] = val;
            sc.propertyOverrides[prop.name] = val;
        }
        break;
    }
    case scripting::PropertyType::Int: {
        int val = getInt();
        int lo = prop.hasRange ? static_cast<int>(prop.min) : -1000;
        int hi = prop.hasRange ? static_cast<int>(prop.max) : 1000;
        if (DragInt((prop.name + uid).c_str(), &val, 1.0f, lo, hi)) {
            if (hasInstance) sc.instance[prop.name] = val;
            sc.propertyOverrides[prop.name] = val;
        }
        break;
    }
    case scripting::PropertyType::Bool: {
        bool val = getBool();
        if (Checkbox((prop.name + uid).c_str(), &val)) {
            if (hasInstance) sc.instance[prop.name] = val;
            sc.propertyOverrides[prop.name] = val;
        }
        break;
    }
    case scripting::PropertyType::String: {
        std::string bufKey = std::to_string(static_cast<uint32_t>(mSelectedEntity)) + "_" + prop.name;
        auto& buf = mScriptStringBufs[bufKey];
        buf = getString();
        if (TextInput((prop.name + uid).c_str(), &buf, 180.0f)) {
            if (hasInstance) sc.instance[prop.name] = buf;
            sc.propertyOverrides[prop.name] = buf;
        }
        break;
    }
    case scripting::PropertyType::Color: {
        glm::vec3 v = getVec3();
        Color c(v.x, v.y, v.z, 1.0f);
        if (ColorPicker((prop.name + uid).c_str(), &c)) {
            if (hasInstance) {
                sol::object obj = sc.instance[prop.name];
                if (obj.get_type() == sol::type::table) {
                    sol::table t = obj.as<sol::table>();
                    t[1] = c.r; t[2] = c.g; t[3] = c.b;
                }
            }
            sc.propertyOverrides[prop.name] = {c.r, c.g, c.b};
        }
        break;
    }
    case scripting::PropertyType::Vec3: {
        glm::vec3 v = getVec3();
        float vals[3] = {v.x, v.y, v.z};
        float lo = prop.hasRange ? prop.min : -100.0f;
        float hi = prop.hasRange ? prop.max : 100.0f;
        if (DragFloat3((prop.name + uid).c_str(), vals, 0.1f, lo, hi)) {
            if (hasInstance) {
                sol::object obj = sc.instance[prop.name];
                if (obj.get_type() == sol::type::table) {
                    sol::table t = obj.as<sol::table>();
                    t[1] = vals[0]; t[2] = vals[1]; t[3] = vals[2];
                }
            }
            sc.propertyOverrides[prop.name] = {vals[0], vals[1], vals[2]};
        }
        break;
    }
    }

    if (!prop.tooltip.empty()) {
        Tooltip(prop.tooltip);
    }
}

// ─── Add Component Menu ──────────────────────────────────────────────────────

void EditorUI::DrawDialogueSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Dialogue", &mShowDialogue)) return;

    auto& reg = scene->GetRegistry();
    auto& dlg = reg.GetComponent<ecs::DialogueComponent>(mSelectedEntity);

    mDialogueSpeakerBuf = dlg.speakerName;
    if (TextInput("Speaker##dlg", &mDialogueSpeakerBuf, 180.0f)) {
        dlg.speakerName = mDialogueSpeakerBuf;
    }

    Label("Lines: " + std::to_string(dlg.lines.size()), std::nullopt, TypographyStyle::Caption);

    for (int i = 0; i < static_cast<int>(dlg.lines.size()); i++) {
        std::string label = std::to_string(i + 1) + "##dlgline" + std::to_string(i);
        std::string buf = dlg.lines[i];
        if (TextInput(label, &buf, 180.0f)) {
            dlg.lines[i] = buf;
        }
    }

    // Add new line
    if (TextInput("New line##dlgadd", &mDialogueLineBuf, 140.0f, false, std::nullopt, "Add line...")) {}
    SameLine();
    if (Button("+##dlgadd", Vec2(26.0f, 22.0f)) && !mDialogueLineBuf.empty()) {
        dlg.lines.push_back(mDialogueLineBuf);
        mDialogueLineBuf.clear();
    }

    if (Button("Remove##dialogue", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::DialogueComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawZoneTransitionSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Zone Transition", &mShowZoneTransition)) return;

    auto& reg = scene->GetRegistry();
    auto& zt = reg.GetComponent<ecs::ZoneTransitionComponent>(mSelectedEntity);

    mZTSceneBuf = zt.targetScene;
    if (TextInput("Target Scene##zt", &mZTSceneBuf, 180.0f)) {
        zt.targetScene = mZTSceneBuf;
    }

    mZTSpawnIdBuf = zt.targetSpawnId;
    if (TextInput("Spawn ID##zt", &mZTSpawnIdBuf, 180.0f)) {
        zt.targetSpawnId = mZTSpawnIdBuf;
    }

    DragFloat3("Spawn Pos##zt", &zt.spawnPosition.x, 0.1f);

    // Transition type combo
    const char* types[] = {"Fade", "Wipe", "Slide"};
    int typeIdx = zt.transitionType;
    if (typeIdx < 0 || typeIdx > 2) typeIdx = 0;
    Label(std::string("Transition: ") + types[typeIdx], std::nullopt, TypographyStyle::Caption);

    DragFloat("Duration##zt", &zt.transitionDuration, 0.05f, 0.1f, 3.0f);

    if (Button("Remove##zonetransition", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::ZoneTransitionComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawSpawnPointSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Spawn Point", &mShowSpawnPoint)) return;

    auto& reg = scene->GetRegistry();
    auto& sp = reg.GetComponent<ecs::SpawnPointComponent>(mSelectedEntity);

    mSpawnIdBuf = sp.spawnId;
    if (TextInput("Spawn ID##sp", &mSpawnIdBuf, 180.0f)) {
        sp.spawnId = mSpawnIdBuf;
    }

    if (Button("Remove##spawnpoint", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::SpawnPointComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawCameraSection(scene::Scene* scene) {
    using namespace FluentUI;
    if (!SectionHeader("Third Person Camera", &mShowCamera)) return;

    auto& reg = scene->GetRegistry();
    auto& cam = reg.GetComponent<ecs::ThirdPersonCameraComponent>(mSelectedEntity);

    DragFloat("Distance##cam", &cam.distance, 0.2f, 1.0f, 30.0f, "%.1f");
    Tooltip("Orbit distance from target");
    DragFloat("Min Distance##cam", &cam.minDistance, 0.1f, 0.5f, 10.0f, "%.1f");
    DragFloat("Max Distance##cam", &cam.maxDistance, 0.5f, 5.0f, 50.0f, "%.1f");
    DragFloat("Height Offset##cam", &cam.heightOffset, 0.1f, 0.0f, 10.0f, "%.1f");
    Tooltip("How high above target the camera looks");
    DragFloat("Smooth Speed##cam", &cam.smoothSpeed, 0.5f, 1.0f, 30.0f, "%.1f");
    Tooltip("Higher = less lag, lower = smoother");
    DragFloat("Mouse Sens##cam", &cam.mouseSensitivity, 0.01f, 0.01f, 1.0f, "%.2f");
    DragFloat("Scroll Sens##cam", &cam.scrollSensitivity, 0.1f, 0.1f, 10.0f, "%.1f");
    DragFloat("FOV##cam", &cam.fov, 0.5f, 20.0f, 120.0f, "%.1f");
    DragFloat("Min Pitch##cam", &cam.minPitch, 1.0f, -89.0f, 0.0f, "%.0f");
    DragFloat("Max Pitch##cam", &cam.maxPitch, 1.0f, 0.0f, 89.0f, "%.0f");
    DragFloat("Collision Offset##cam", &cam.collisionOffset, 0.05f, 0.0f, 2.0f, "%.2f");
    Tooltip("Push camera forward when hitting geometry");

    if (Button("Remove##camera", Vec2(65.0f, 22.0f))) {
        reg.RemoveComponent<ecs::ThirdPersonCameraComponent>(mSelectedEntity);
    }
    Separator();
}

void EditorUI::DrawAddComponentMenu(scene::Scene* scene) {
    using namespace FluentUI;

    Button("+ Add Component", Vec2(130.0f, 26.0f));
    Tooltip("Right-click to add a component");

    if (BeginContextMenu("AddComponentCtx")) {
        auto& reg = scene->GetRegistry();

        if (!reg.HasComponent<ecs::RenderComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Render Component"))
                reg.AddComponent<ecs::RenderComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::PointLightComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Point Light"))
                reg.AddComponent<ecs::PointLightComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::SpotLightComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Spot Light"))
                reg.AddComponent<ecs::SpotLightComponent>(mSelectedEntity);
        }
        ContextMenuSeparator();
        if (!reg.HasComponent<ecs::EmissiveComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Emissive"))
                reg.AddComponent<ecs::EmissiveComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::SSSComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Subsurface Scattering"))
                reg.AddComponent<ecs::SSSComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::DissolveComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Dissolve"))
                reg.AddComponent<ecs::DissolveComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::SpriteComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Sprite"))
                reg.AddComponent<ecs::SpriteComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::ParticleEmitterComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Particle Emitter"))
                reg.AddComponent<ecs::ParticleEmitterComponent>(mSelectedEntity);
        }
        ContextMenuSeparator();
        if (!reg.HasComponent<ecs::AnimationComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Animation"))
                reg.AddComponent<ecs::AnimationComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::AudioSourceComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Audio Source"))
                reg.AddComponent<ecs::AudioSourceComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<scripting::ScriptComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Script")) {
                reg.AddComponent<scripting::ScriptComponent>(mSelectedEntity);
            }
        }
        if (!reg.HasComponent<ecs::ThirdPersonCameraComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Third Person Camera"))
                reg.AddComponent<ecs::ThirdPersonCameraComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::DialogueComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Dialogue"))
                reg.AddComponent<ecs::DialogueComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::ZoneTransitionComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Zone Transition"))
                reg.AddComponent<ecs::ZoneTransitionComponent>(mSelectedEntity);
        }
        if (!reg.HasComponent<ecs::SpawnPointComponent>(mSelectedEntity)) {
            if (ContextMenuItem("Spawn Point"))
                reg.AddComponent<ecs::SpawnPointComponent>(mSelectedEntity);
        }
        ContextMenuSeparator();
        if (!reg.HasComponent<ecs::SDFComponent>(mSelectedEntity)) {
            if (ContextMenuItem("SDF Volume"))
                reg.AddComponent<ecs::SDFComponent>(mSelectedEntity);
        }
        EndContextMenu();
    }
}

// ─── Asset Browser ───────────────────────────────────────────────────────────

void EditorUI::DrawAssetBrowser() {
    using namespace FluentUI;

    Label(mAssetPath, std::nullopt, TypographyStyle::Caption);
    Spacing(2.0f);

    if (mAssetPath != "Assets") {
        if (Button(".. Up", Vec2(55.0f, 24.0f))) {
            std::filesystem::path p(mAssetPath);
            mAssetPath = p.parent_path().string();
            mAssetsDirty = true;
        }
        SameLine();
    }
    if (Button("Refresh", Vec2(60.0f, 24.0f))) {
        mAssetsDirty = true;
    }
    Spacing(4.0f);

    if (mAssetsDirty) {
        mCachedFiles.clear();
        try {
            if (std::filesystem::exists(mAssetPath)) {
                for (auto& entry : std::filesystem::directory_iterator(mAssetPath)) {
                    std::string name = entry.path().filename().string();
                    if (entry.is_directory()) {
                        mCachedFiles.push_back("[DIR] " + name);
                    } else {
                        // Add file extension icon
                        std::string ext = entry.path().extension().string();
                        std::string prefix = "     ";
                        if (ext == ".obj" || ext == ".fbx" || ext == ".gltf" || ext == ".glb") prefix = "[3D] ";
                        else if (ext == ".png" || ext == ".jpg" || ext == ".hdr") prefix = "[TX] ";
                        else if (ext == ".wav" || ext == ".ogg" || ext == ".mp3") prefix = "[AU] ";
                        else if (ext == ".json" || ext == ".lua") prefix = "[SC] ";
                        mCachedFiles.push_back(prefix + name);
                    }
                }
                std::sort(mCachedFiles.begin(), mCachedFiles.end());
            }
        } catch (...) {}
        mAssetsDirty = false;
    }

    if (!mCachedFiles.empty()) {
        int selectedFile = -1;
        if (BeginListView("AssetList", Vec2(0.0f, 200.0f), &selectedFile, mCachedFiles)) {
            EndListView();
        }

        if (selectedFile >= 0 && selectedFile < static_cast<int>(mCachedFiles.size())) {
            const auto& sel = mCachedFiles[selectedFile];
            if (sel.find("[DIR] ") == 0) {
                // Navigate into directory
                std::string dirName = sel.substr(6);
                mAssetPath = (std::filesystem::path(mAssetPath) / dirName).string();
                mAssetsDirty = true;
            } else if (mSelectedEntity != ecs::NULL_ENTITY) {
                // Extract filename (skip 5-char prefix like "[3D] ")
                std::string fileName = sel.substr(5);
                std::string fullPath = (std::filesystem::path(mAssetPath) / fileName).string();
                // Normalize path separators to forward slashes
                std::replace(fullPath.begin(), fullPath.end(), '\\', '/');
                std::string ext = std::filesystem::path(fileName).extension().string();

                auto& reg = mLastScene->GetRegistry();

                if (ext == ".gltf" || ext == ".fbx" || ext == ".obj" || ext == ".glb") {
                    // Assign model to entity
                    if (!reg.HasComponent<ecs::RenderComponent>(mSelectedEntity))
                        reg.AddComponent<ecs::RenderComponent>(mSelectedEntity);
                    auto& rc = reg.GetComponent<ecs::RenderComponent>(mSelectedEntity);
                    rc.modelPath = fullPath;
                    auto model = ResourceManager::Instance().LoadModel(fullPath);
                    rc.model = model.get();
                } else if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") {
                    // Assign texture to sprite
                    if (!reg.HasComponent<ecs::SpriteComponent>(mSelectedEntity))
                        reg.AddComponent<ecs::SpriteComponent>(mSelectedEntity);
                    auto& sp = reg.GetComponent<ecs::SpriteComponent>(mSelectedEntity);
                    sp.texturePath = fullPath;
                    sp.textureID = ResourceManager::Instance().LoadTexture(fullPath, true);
                } else if (ext == ".lua") {
                    // Assign script to entity
                    if (!reg.HasComponent<scripting::ScriptComponent>(mSelectedEntity))
                        reg.AddComponent<scripting::ScriptComponent>(mSelectedEntity);
                    auto& sc = reg.GetComponent<scripting::ScriptComponent>(mSelectedEntity);
                    sc.scriptPath = fullPath;
                } else if (ext == ".wav" || ext == ".ogg" || ext == ".mp3") {
                    // Assign audio clip
                    if (!reg.HasComponent<ecs::AudioSourceComponent>(mSelectedEntity))
                        reg.AddComponent<ecs::AudioSourceComponent>(mSelectedEntity);
                    auto& as = reg.GetComponent<ecs::AudioSourceComponent>(mSelectedEntity);
                    as.clipName = std::filesystem::path(fileName).stem().string();
                }
            }
        }
    } else {
        Label("(empty)", std::nullopt, TypographyStyle::Caption);
    }

    // Show hint about asset assignment
    if (mSelectedEntity != ecs::NULL_ENTITY) {
        Label("Click file to assign to selected entity", std::nullopt, TypographyStyle::Caption);
    }
}
