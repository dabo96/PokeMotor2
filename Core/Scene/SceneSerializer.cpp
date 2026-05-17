#include "SceneSerializer.h"
#include "../ResourceManager.h"
#include "../Scripting/ScriptComponent.h"
#include "../../Rendering/Model.h"
#include "../../Rendering/LODModel.h"
#include "../../Rendering/Primitives.h"
#include "../../Rendering/TerrainGenerator.h"
#include "../Physics/CollisionSystem.h"
#include <json.hpp>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <sstream>

using json = nlohmann::json;

namespace scene {

// ─── Helpers ────────────────────────────────────────────────────────────────

static json Vec3ToJson(const glm::vec3& v) {
    return {v.x, v.y, v.z};
}

static json Vec4ToJson(const glm::vec4& v) {
    return {v.x, v.y, v.z, v.w};
}

static json QuatToJson(const glm::quat& q) {
    return {q.w, q.x, q.y, q.z};
}

static json IVec2ToJson(const glm::ivec2& v) {
    return {v.x, v.y};
}

static glm::vec3 JsonToVec3(const json& j, const glm::vec3& def = glm::vec3(0.0f)) {
    if (!j.is_array() || j.size() < 3) return def;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

static glm::vec4 JsonToVec4(const json& j, const glm::vec4& def = glm::vec4(1.0f)) {
    if (!j.is_array() || j.size() < 4) return def;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()};
}

static glm::quat JsonToQuat(const json& j) {
    if (!j.is_array() || j.size() < 4) return glm::quat(1, 0, 0, 0);
    return glm::quat(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>());
}

static glm::ivec2 JsonToIVec2(const json& j, const glm::ivec2& def = glm::ivec2(1)) {
    if (!j.is_array() || j.size() < 2) return def;
    return {j[0].get<int>(), j[1].get<int>()};
}

// Primitive cache: keeps shared_ptrs alive for the lifetime of the loaded scene
static std::vector<std::shared_ptr<Model>> sPrimitiveCache;

static std::shared_ptr<Model> CreatePrimitiveFromDesc(const std::string& desc) {
    std::istringstream ss(desc);
    std::string type;
    std::getline(ss, type, ':');

    if (type == "cube") {
        float size = 1.0f;
        glm::vec3 color(0.8f);
        std::string tok;
        if (std::getline(ss, tok, ':')) size = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.r = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.g = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.b = std::stof(tok);
        return Primitives::CreateCube(size, color);
    }
    if (type == "sphere") {
        float radius = 0.5f; int sectors = 32, stacks = 16;
        glm::vec3 color(0.8f);
        std::string tok;
        if (std::getline(ss, tok, ':')) radius = std::stof(tok);
        if (std::getline(ss, tok, ':')) sectors = std::stoi(tok);
        if (std::getline(ss, tok, ':')) stacks = std::stoi(tok);
        if (std::getline(ss, tok, ':')) color.r = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.g = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.b = std::stof(tok);
        return Primitives::CreateSphere(radius, sectors, stacks, color);
    }
    if (type == "plane") {
        float w = 10.0f, d = 10.0f;
        glm::vec3 color(0.8f);
        std::string tok;
        if (std::getline(ss, tok, ':')) w = std::stof(tok);
        if (std::getline(ss, tok, ':')) d = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.r = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.g = std::stof(tok);
        if (std::getline(ss, tok, ':')) color.b = std::stof(tok);
        return Primitives::CreatePlane(w, d, color);
    }
    return nullptr;
}

// ─── Save ───────────────────────────────────────────────────────────────────

json SceneSerializer::SaveToJson(const Scene& scene) {
    json data;
    data["version"] = 2;
    data["name"] = scene.GetName();
    // Terrain config
    if (!scene.terrainConfig.heightmapPath.empty() || scene.terrainConfig.isFlat) {
        json terrainData = {
            {"heightmap", scene.terrainConfig.heightmapPath},
            {"texture", scene.terrainConfig.texturePath},
            {"width", scene.terrainConfig.width},
            {"depth", scene.terrainConfig.depth},
            {"heightScale", scene.terrainConfig.heightScale},
            {"uvTiling", scene.terrainConfig.uvTiling},
            {"resolution", scene.terrainConfig.resolution},
            {"isFlat", scene.terrainConfig.isFlat},
            {"color", Vec3ToJson(scene.terrainConfig.color)}
        };
        data["terrain"] = terrainData;
    }
    data["hdr_environment"] = scene.hdrEnvironmentPath;
    data["directional_light"] = Vec3ToJson(scene.directionalLightDir);
    data["directional_light_color"] = Vec3ToJson(scene.directionalLightColor);
    data["directional_light_intensity"] = scene.directionalLightIntensity;
    data["player_spawn"] = Vec3ToJson(scene.playerSpawnPosition);
    if (!scene.rendererSettings.empty())
        data["renderer_settings"] = scene.rendererSettings;

    // Scene metadata
    if (!scene.backgroundMusic.empty())
        data["background_music"] = scene.backgroundMusic;
    if (scene.ambientColor != glm::vec3(0.1f, 0.1f, 0.15f))
        data["ambient_color"] = Vec3ToJson(scene.ambientColor);
    if (!scene.skyboxPath.empty())
        data["skybox"] = scene.skyboxPath;
    if (!scene.encounterTableRef.empty())
        data["encounter_table"] = scene.encounterTableRef;

    // Serialize all entities from the ECS registry
    json entities = json::array();
    const auto& registry = const_cast<Scene&>(scene).GetRegistry();
    const auto& aliveEntities = registry.GetAliveEntities();

    // Build entity index map for hierarchy serialization
    std::unordered_map<ecs::Entity, int> entityIndexMap;
    std::vector<ecs::Entity> entityList(aliveEntities.begin(), aliveEntities.end());
    std::sort(entityList.begin(), entityList.end());
    for (int i = 0; i < static_cast<int>(entityList.size()); ++i) {
        entityIndexMap[entityList[i]] = i;
    }

    for (auto entity : entityList) {
        // Skip terrain entity — it's regenerated from terrainConfig on load
        if (registry.HasComponent<ecs::TagComponent>(entity)) {
            auto& checkTag = registry.GetComponent<ecs::TagComponent>(entity);
            if (checkTag.name == "Terrain") continue;
        }

        json entData;

        // Tag
        if (registry.HasComponent<ecs::TagComponent>(entity)) {
            auto& tag = registry.GetComponent<ecs::TagComponent>(entity);
            entData["tag"] = {{"name", tag.name}, {"layer", tag.layer}};
        }

        // Transform
        if (registry.HasComponent<ecs::TransformComponent>(entity)) {
            auto& t = registry.GetComponent<ecs::TransformComponent>(entity);
            entData["transform"] = {
                {"position", Vec3ToJson(t.position)},
                {"rotation", QuatToJson(t.rotation)},
                {"scale", Vec3ToJson(t.scale)}
            };
        }

        // Render
        if (registry.HasComponent<ecs::RenderComponent>(entity)) {
            auto& rc = registry.GetComponent<ecs::RenderComponent>(entity);
            json renderData = {
                {"modelPath", rc.modelPath},
                {"visible", rc.visible},
                {"castShadow", rc.castShadow},
                {"isFoliage", rc.isFoliage}
            };
            if (!rc.primitiveDesc.empty())
                renderData["primitiveDesc"] = rc.primitiveDesc;
            entData["render"] = renderData;
        }

        // Point Light
        if (registry.HasComponent<ecs::PointLightComponent>(entity)) {
            auto& pl = registry.GetComponent<ecs::PointLightComponent>(entity);
            entData["pointLight"] = {
                {"color", Vec3ToJson(pl.color)},
                {"intensity", pl.intensity}
            };
        }

        // Spot Light
        if (registry.HasComponent<ecs::SpotLightComponent>(entity)) {
            auto& sl = registry.GetComponent<ecs::SpotLightComponent>(entity);
            entData["spotLight"] = {
                {"color", Vec3ToJson(sl.color)},
                {"intensity", sl.intensity},
                {"direction", Vec3ToJson(sl.direction)},
                {"cutOff", sl.cutOff},
                {"outerCutOff", sl.outerCutOff}
            };
        }

        // Emissive
        if (registry.HasComponent<ecs::EmissiveComponent>(entity)) {
            auto& em = registry.GetComponent<ecs::EmissiveComponent>(entity);
            entData["emissive"] = {
                {"color", Vec3ToJson(em.color)},
                {"intensity", em.intensity}
            };
        }

        // SSS
        if (registry.HasComponent<ecs::SSSComponent>(entity)) {
            auto& sss = registry.GetComponent<ecs::SSSComponent>(entity);
            entData["sss"] = {
                {"strength", sss.strength},
                {"tintColor", Vec3ToJson(sss.tintColor)}
            };
        }

        // Dissolve
        if (registry.HasComponent<ecs::DissolveComponent>(entity)) {
            auto& dis = registry.GetComponent<ecs::DissolveComponent>(entity);
            entData["dissolve"] = {
                {"amount", dis.amount},
                {"edgeColor", Vec3ToJson(dis.edgeColor)},
                {"edgeWidth", dis.edgeWidth},
                {"noiseScale", dis.noiseScale},
                {"active", dis.active},
                {"speed", dis.speed},
                {"reverse", dis.reverse}
            };
        }

        // Sprite
        if (registry.HasComponent<ecs::SpriteComponent>(entity)) {
            auto& sp = registry.GetComponent<ecs::SpriteComponent>(entity);
            entData["sprite"] = {
                {"texturePath", sp.texturePath},
                {"size", {sp.size.x, sp.size.y}},
                {"color", Vec4ToJson(sp.color)},
                {"alphaClip", sp.alphaClip},
                {"visible", sp.visible},
                {"billboardMode", static_cast<int>(sp.billboardMode)},
                {"metallic", sp.metallic},
                {"roughness", sp.roughness},
                {"castShadow", sp.castShadow},
                {"unlit", sp.unlit},
                {"flipX", sp.flipX},
                {"flipY", sp.flipY},
                {"sheetGridSize", IVec2ToJson(sp.sheetGridSize)},
                {"currentFrame", sp.currentFrame},
                {"animated", sp.animated},
                {"frameRate", sp.frameRate},
                {"frameStart", sp.frameStart},
                {"frameEnd", sp.frameEnd},
                {"looping", sp.looping}
            };
        }

        // Particle Emitter
        if (registry.HasComponent<ecs::ParticleEmitterComponent>(entity)) {
            auto& pe = registry.GetComponent<ecs::ParticleEmitterComponent>(entity);
            auto& cfg = pe.config;
            entData["particleEmitter"] = {
                {"direction", Vec3ToJson(cfg.direction)},
                {"spread", cfg.spread},
                {"minSpeed", cfg.minSpeed},
                {"maxSpeed", cfg.maxSpeed},
                {"minLifetime", cfg.minLifetime},
                {"maxLifetime", cfg.maxLifetime},
                {"startSize", cfg.startSize},
                {"endSize", cfg.endSize},
                {"startColor", Vec4ToJson(cfg.startColor)},
                {"endColor", Vec4ToJson(cfg.endColor)},
                {"gravity", Vec3ToJson(cfg.gravity)},
                {"emitRate", cfg.emitRate},
                {"maxParticles", cfg.maxParticles},
                {"loop", cfg.loop}
            };
        }

        // Audio Source
        if (registry.HasComponent<ecs::AudioSourceComponent>(entity)) {
            auto& as = registry.GetComponent<ecs::AudioSourceComponent>(entity);
            entData["audioSource"] = {
                {"clipName", as.clipName},
                {"volume", as.volume},
                {"loop", as.loop},
                {"playOnStart", as.playOnStart}
            };
        }

        // SDF
        if (registry.HasComponent<ecs::SDFComponent>(entity)) {
            auto& sdf = registry.GetComponent<ecs::SDFComponent>(entity);
            entData["sdf"] = {{"resolution", sdf.resolution}};
        }

        // Script
        if (registry.HasComponent<scripting::ScriptComponent>(entity)) {
            auto& sc = registry.GetComponent<scripting::ScriptComponent>(entity);
            nlohmann::json scriptData = {{"scriptPath", sc.scriptPath}};
            if (!sc.propertyOverrides.empty()) {
                scriptData["properties"] = sc.propertyOverrides;
            }
            entData["script"] = scriptData;
        }

        // Dialogue
        if (registry.HasComponent<ecs::DialogueComponent>(entity)) {
            auto& dlg = registry.GetComponent<ecs::DialogueComponent>(entity);
            entData["dialogue"] = {
                {"speakerName", dlg.speakerName},
                {"lines", dlg.lines}
            };
        }

        // Zone Transition
        if (registry.HasComponent<ecs::ZoneTransitionComponent>(entity)) {
            auto& zt = registry.GetComponent<ecs::ZoneTransitionComponent>(entity);
            json ztData = {
                {"targetScene", zt.targetScene},
                {"spawnPosition", Vec3ToJson(zt.spawnPosition)}
            };
            if (!zt.targetSpawnId.empty())
                ztData["targetSpawnId"] = zt.targetSpawnId;
            if (zt.transitionType != 0)
                ztData["transitionType"] = zt.transitionType;
            if (zt.transitionDuration != 0.5f)
                ztData["transitionDuration"] = zt.transitionDuration;
            entData["zoneTransition"] = ztData;
        }

        // Spawn Point
        if (registry.HasComponent<ecs::SpawnPointComponent>(entity)) {
            auto& sp = registry.GetComponent<ecs::SpawnPointComponent>(entity);
            entData["spawnPoint"] = {{"spawnId", sp.spawnId}};
        }

        // Third Person Camera
        if (registry.HasComponent<ecs::ThirdPersonCameraComponent>(entity)) {
            auto& cam = registry.GetComponent<ecs::ThirdPersonCameraComponent>(entity);
            entData["thirdPersonCamera"] = {
                {"distance", cam.distance},
                {"minDistance", cam.minDistance},
                {"maxDistance", cam.maxDistance},
                {"heightOffset", cam.heightOffset},
                {"smoothSpeed", cam.smoothSpeed},
                {"mouseSensitivity", cam.mouseSensitivity},
                {"scrollSensitivity", cam.scrollSensitivity},
                {"minPitch", cam.minPitch},
                {"maxPitch", cam.maxPitch},
                {"fov", cam.fov},
                {"collisionOffset", cam.collisionOffset}
            };
        }

        // Animation
        if (registry.HasComponent<ecs::AnimationComponent>(entity)) {
            auto& ac = registry.GetComponent<ecs::AnimationComponent>(entity);
            entData["animation"] = {
                {"currentClip", ac.currentClip},
                {"playing", ac.playing},
                {"loop", ac.loop}
            };
        }

        // Collider
        if (registry.HasComponent<physics::ColliderComponent>(entity)) {
            auto& col = registry.GetComponent<physics::ColliderComponent>(entity);
            std::string type = "aabb";
            if (col.type == physics::ColliderComponent::Type::Sphere) type = "sphere";
            else if (col.type == physics::ColliderComponent::Type::Capsule) type = "capsule";
            entData["collider"] = {
                {"type", type},
                {"halfExtents", Vec3ToJson(col.halfExtents)},
                {"radius", col.radius},
                {"isTrigger", col.isTrigger}
            };
        }

        // RigidBody
        if (registry.HasComponent<physics::RigidBodyComponent>(entity)) {
            auto& rb = registry.GetComponent<physics::RigidBodyComponent>(entity);
            entData["rigidBody"] = {
                {"velocity", Vec3ToJson(rb.velocity)},
                {"useGravity", rb.useGravity}
            };
        }

        // Parent (store as index into entityList)
        if (registry.HasComponent<ecs::ParentComponent>(entity)) {
            auto& parent = registry.GetComponent<ecs::ParentComponent>(entity);
            auto it = entityIndexMap.find(parent.parent);
            if (it != entityIndexMap.end()) {
                entData["parentIndex"] = it->second;
            }
        }

        entities.push_back(entData);
    }

    data["entities"] = entities;
    return data;
}

bool SceneSerializer::SaveToFile(const Scene& scene, const std::string& jsonPath) {
    json data = SaveToJson(scene);

    std::filesystem::create_directories(std::filesystem::path(jsonPath).parent_path());

    std::ofstream file(jsonPath);
    if (!file.is_open()) {
        std::cerr << "SceneSerializer: Cannot write to " << jsonPath << std::endl;
        return false;
    }
    file << data.dump(2);
    int entityCount = data.contains("entities") ? static_cast<int>(data["entities"].size()) : 0;
    std::cout << "SceneSerializer: Saved " << entityCount << " entities to " << jsonPath << std::endl;
    return true;
}

// ─── Load ───────────────────────────────────────────────────────────────────

std::shared_ptr<Scene> SceneSerializer::LoadFromFile(const std::string& jsonPath) {
    sPrimitiveCache.clear();

    std::ifstream file(jsonPath);
    if (!file.is_open()) {
        std::cerr << "SceneSerializer: Cannot open " << jsonPath << std::endl;
        return nullptr;
    }

    json data;
    try {
        data = json::parse(file);
    } catch (const json::parse_error& e) {
        std::cerr << "SceneSerializer: Parse error in " << jsonPath << ": " << e.what() << std::endl;
        return nullptr;
    }

    std::string sceneName = data.value("name", "Untitled");
    auto scene = std::make_shared<Scene>(sceneName);
    auto& registry = scene->GetRegistry();
    auto& rm = ResourceManager::Instance();

    // Scene-level properties
    if (data.contains("terrain")) {
        auto& td = data["terrain"];
        if (td.is_object()) {
            scene->terrainConfig.heightmapPath = td.value("heightmap", "");
            scene->terrainConfig.texturePath = td.value("texture", "");
            scene->terrainConfig.width = td.value("width", 100.0f);
            scene->terrainConfig.depth = td.value("depth", 100.0f);
            scene->terrainConfig.heightScale = td.value("heightScale", 20.0f);
            scene->terrainConfig.uvTiling = td.value("uvTiling", 10.0f);
            scene->terrainConfig.resolution = td.value("resolution", 256);
            scene->terrainConfig.isFlat = td.value("isFlat", false);
            scene->terrainConfig.color = JsonToVec3(td.value("color", json::array({0.35f, 0.55f, 0.3f})),
                                                     glm::vec3(0.35f, 0.55f, 0.3f));
        }
    }
    if (data.contains("hdr_environment"))
        scene->hdrEnvironmentPath = data["hdr_environment"].get<std::string>();
    if (data.contains("directional_light"))
        scene->directionalLightDir = JsonToVec3(data["directional_light"]);
    if (data.contains("directional_light_color"))
        scene->directionalLightColor = JsonToVec3(data["directional_light_color"], glm::vec3(1.0f));
    if (data.contains("directional_light_intensity"))
        scene->directionalLightIntensity = data["directional_light_intensity"].get<float>();
    if (data.contains("player_spawn"))
        scene->playerSpawnPosition = JsonToVec3(data["player_spawn"]);
    if (data.contains("renderer_settings"))
        scene->rendererSettings = data["renderer_settings"];

    // Scene metadata
    if (data.contains("background_music"))
        scene->backgroundMusic = data["background_music"].get<std::string>();
    if (data.contains("ambient_color"))
        scene->ambientColor = JsonToVec3(data["ambient_color"], glm::vec3(0.1f, 0.1f, 0.15f));
    if (data.contains("skybox"))
        scene->skyboxPath = data["skybox"].get<std::string>();
    if (data.contains("encounter_table"))
        scene->encounterTableRef = data["encounter_table"].get<std::string>();

    // Regenerate terrain from config (flat or heightmap).
    // Terrain entities are excluded from the JSON (skipped in SaveToJson) because
    // their Model is generated procedurally and can't be described by primitiveDesc.
    // Instead, we rebuild the terrain model + physics collider from TerrainConfig here.
    {
        auto& tc = scene->terrainConfig;
        TerrainResult terrainResult;
        if (tc.isFlat) {
            terrainResult = TerrainGenerator::GenerateFlat(
                tc.width, tc.depth, tc.uvTiling, tc.resolution, tc.color);
        } else if (!tc.heightmapPath.empty()) {
            terrainResult = TerrainGenerator::Generate(tc);
        }
        if (terrainResult.model) {
            scene->SetTerrainModel(terrainResult.model);
            scene->CreateStaticModel("Terrain", terrainResult.model.get(), glm::vec3(0.0f));

            auto collider = std::make_shared<physics::TerrainCollider>();
            collider->BuildFromMesh(terrainResult.positions, terrainResult.indices);
            scene->GetCollisionSystem().SetTerrain(collider);
        }
    }

    int version = data.value("version", 1);

    // Version 1: legacy format (point_lights + spot_lights + simple entities)
    if (version < 2) {
        // Point lights
        if (data.contains("point_lights")) {
            for (auto& light : data["point_lights"]) {
                glm::vec3 pos = JsonToVec3(light["position"]);
                glm::vec3 color = JsonToVec3(light["color"], glm::vec3(1.0f));
                float intensity = light.value("intensity", 10.0f);
                auto entity = scene->CreateEntity("PointLight");
                auto& transform = registry.AddComponent<ecs::TransformComponent>(entity);
                transform.position = pos;
                registry.AddComponent<ecs::PointLightComponent>(entity,
                    ecs::PointLightComponent{color, intensity});
            }
        }
        // Spot lights
        if (data.contains("spot_lights")) {
            for (auto& light : data["spot_lights"]) {
                glm::vec3 pos = JsonToVec3(light["position"]);
                glm::vec3 dir = JsonToVec3(light["direction"], glm::vec3(0, -1, 0));
                glm::vec3 color = JsonToVec3(light["color"], glm::vec3(1.0f));
                float intensity = light.value("intensity", 100.0f);
                float cutOff = light.value("cutOff", 25.5f);
                float outerCutOff = light.value("outerCutOff", 30.5f);
                auto entity = scene->CreateEntity("SpotLight");
                auto& transform = registry.AddComponent<ecs::TransformComponent>(entity);
                transform.position = pos;
                registry.AddComponent<ecs::SpotLightComponent>(entity,
                    ecs::SpotLightComponent{color, intensity, dir, cutOff, outerCutOff});
            }
        }
        // Static entities
        if (data.contains("entities")) {
            for (auto& ent : data["entities"]) {
                std::string name = ent.value("name", "");
                std::string modelPath = ent.value("model", "");
                glm::vec3 pos = JsonToVec3(ent.value("position", json::array({0, 0, 0})));
                glm::vec3 scale = JsonToVec3(ent.value("scale", json::array({1, 1, 1})), glm::vec3(1.0f));
                if (!modelPath.empty()) {
                    auto model = rm.LoadModel(modelPath);
                    auto entity = scene->CreateStaticModel(name, model.get(), pos, scale);
                    // Set modelPath on RenderComponent
                    if (registry.HasComponent<ecs::RenderComponent>(entity)) {
                        registry.GetComponent<ecs::RenderComponent>(entity).modelPath = modelPath;
                    }
                }
            }
        }
        return scene;
    }

    // Version 2: full ECS serialization
    if (!data.contains("entities")) return scene;

    auto& entArray = data["entities"];
    std::vector<ecs::Entity> createdEntities;
    createdEntities.reserve(entArray.size());

    for (auto& entData : entArray) {
        // Create entity with name from TagComponent
        std::string name;
        if (entData.contains("tag")) {
            name = entData["tag"].value("name", "");
        }
        auto entity = scene->CreateEntity(name);

        // Tag layer
        if (entData.contains("tag") && registry.HasComponent<ecs::TagComponent>(entity)) {
            registry.GetComponent<ecs::TagComponent>(entity).layer =
                entData["tag"].value("layer", 0u);
        }

        // Transform
        if (entData.contains("transform")) {
            auto& td = entData["transform"];
            if (!registry.HasComponent<ecs::TransformComponent>(entity))
                registry.AddComponent<ecs::TransformComponent>(entity);
            auto& t = registry.GetComponent<ecs::TransformComponent>(entity);
            t.position = JsonToVec3(td["position"]);
            t.rotation = JsonToQuat(td["rotation"]);
            t.scale = JsonToVec3(td["scale"], glm::vec3(1.0f));
            t.worldMatrix = t.GetMatrix();
        }

        // Render
        if (entData.contains("render")) {
            auto& rd = entData["render"];
            auto& rc = registry.AddComponent<ecs::RenderComponent>(entity);
            rc.modelPath = rd.value("modelPath", "");
            rc.primitiveDesc = rd.value("primitiveDesc", "");
            rc.visible = rd.value("visible", true);
            rc.castShadow = rd.value("castShadow", true);
            rc.isFoliage = rd.value("isFoliage", false);
            if (!rc.modelPath.empty()) {
                auto model = rm.LoadModel(rc.modelPath);
                rc.model = model.get();
            } else if (!rc.primitiveDesc.empty()) {
                auto prim = CreatePrimitiveFromDesc(rc.primitiveDesc);
                if (prim) {
                    rc.model = prim.get();
                    sPrimitiveCache.push_back(std::move(prim));
                }
            }
        }

        // Point Light
        if (entData.contains("pointLight")) {
            auto& pld = entData["pointLight"];
            auto& pl = registry.AddComponent<ecs::PointLightComponent>(entity);
            pl.color = JsonToVec3(pld["color"], glm::vec3(1.0f));
            pl.intensity = pld.value("intensity", 10.0f);
        }

        // Spot Light
        if (entData.contains("spotLight")) {
            auto& sld = entData["spotLight"];
            auto& sl = registry.AddComponent<ecs::SpotLightComponent>(entity);
            sl.color = JsonToVec3(sld["color"], glm::vec3(1.0f));
            sl.intensity = sld.value("intensity", 10.0f);
            sl.direction = JsonToVec3(sld["direction"], glm::vec3(0, -1, 0));
            sl.cutOff = sld.value("cutOff", 0.9063f);
            sl.outerCutOff = sld.value("outerCutOff", 0.8192f);
        }

        // Emissive
        if (entData.contains("emissive")) {
            auto& emd = entData["emissive"];
            auto& em = registry.AddComponent<ecs::EmissiveComponent>(entity);
            em.color = JsonToVec3(emd["color"]);
            em.intensity = emd.value("intensity", 5.0f);
        }

        // SSS
        if (entData.contains("sss")) {
            auto& sssd = entData["sss"];
            auto& sss = registry.AddComponent<ecs::SSSComponent>(entity);
            sss.strength = sssd.value("strength", 0.5f);
            sss.tintColor = JsonToVec3(sssd["tintColor"], glm::vec3(1.0f, 0.2f, 0.1f));
        }

        // Dissolve
        if (entData.contains("dissolve")) {
            auto& disd = entData["dissolve"];
            auto& dis = registry.AddComponent<ecs::DissolveComponent>(entity);
            dis.amount = disd.value("amount", 0.0f);
            dis.edgeColor = JsonToVec3(disd["edgeColor"], glm::vec3(1.0f, 0.4f, 0.1f));
            dis.edgeWidth = disd.value("edgeWidth", 0.05f);
            dis.noiseScale = disd.value("noiseScale", 3.0f);
            dis.active = disd.value("active", false);
            dis.speed = disd.value("speed", 1.0f);
            dis.reverse = disd.value("reverse", false);
        }

        // Sprite
        if (entData.contains("sprite")) {
            auto& spd = entData["sprite"];
            auto& sp = registry.AddComponent<ecs::SpriteComponent>(entity);
            sp.texturePath = spd.value("texturePath", "");
            if (!sp.texturePath.empty()) {
                sp.textureID = rm.LoadTexture(sp.texturePath, true);
            }
            sp.size = glm::vec2(
                spd.value("size", json::array({1.0f, 1.0f}))[0].get<float>(),
                spd.value("size", json::array({1.0f, 1.0f}))[1].get<float>()
            );
            sp.color = JsonToVec4(spd.value("color", json::array({1,1,1,1})));
            sp.alphaClip = spd.value("alphaClip", 0.5f);
            sp.visible = spd.value("visible", true);
            sp.billboardMode = static_cast<ecs::SpriteComponent::BillboardMode>(spd.value("billboardMode", 0));
            sp.metallic = spd.value("metallic", 0.0f);
            sp.roughness = spd.value("roughness", 0.5f);
            sp.castShadow = spd.value("castShadow", true);
            sp.unlit = spd.value("unlit", true);
            sp.flipX = spd.value("flipX", false);
            sp.flipY = spd.value("flipY", false);
            sp.sheetGridSize = JsonToIVec2(spd.value("sheetGridSize", json::array({1,1})));
            sp.currentFrame = spd.value("currentFrame", 0);
            sp.animated = spd.value("animated", false);
            sp.frameRate = spd.value("frameRate", 12.0f);
            sp.frameStart = spd.value("frameStart", 0);
            sp.frameEnd = spd.value("frameEnd", 0);
            sp.looping = spd.value("looping", true);
        }

        // Particle Emitter
        if (entData.contains("particleEmitter")) {
            auto& ped = entData["particleEmitter"];
            auto& pe = registry.AddComponent<ecs::ParticleEmitterComponent>(entity);
            pe.config.direction = JsonToVec3(ped["direction"], glm::vec3(0, 1, 0));
            pe.config.spread = ped.value("spread", 0.5f);
            pe.config.minSpeed = ped.value("minSpeed", 1.0f);
            pe.config.maxSpeed = ped.value("maxSpeed", 3.0f);
            pe.config.minLifetime = ped.value("minLifetime", 0.5f);
            pe.config.maxLifetime = ped.value("maxLifetime", 2.0f);
            pe.config.startSize = ped.value("startSize", 0.1f);
            pe.config.endSize = ped.value("endSize", 0.0f);
            pe.config.startColor = JsonToVec4(ped.value("startColor", json::array({1,1,1,1})));
            pe.config.endColor = JsonToVec4(ped.value("endColor", json::array({1,1,1,0})));
            pe.config.gravity = JsonToVec3(ped["gravity"], glm::vec3(0, -9.81f, 0));
            pe.config.emitRate = ped.value("emitRate", 50.0f);
            pe.config.maxParticles = ped.value("maxParticles", 1000);
            pe.config.loop = ped.value("loop", true);
            pe.needsRegistration = true;
        }

        // Audio Source
        if (entData.contains("audioSource")) {
            auto& asd = entData["audioSource"];
            auto& as = registry.AddComponent<ecs::AudioSourceComponent>(entity);
            as.clipName = asd.value("clipName", "");
            as.volume = asd.value("volume", 1.0f);
            as.loop = asd.value("loop", false);
            as.playOnStart = asd.value("playOnStart", false);
        }

        // SDF (texture regenerated at runtime, only save resolution)
        if (entData.contains("sdf")) {
            auto& sdfd = entData["sdf"];
            auto& sdf = registry.AddComponent<ecs::SDFComponent>(entity);
            sdf.resolution = sdfd.value("resolution", 64);
        }

        // Script
        if (entData.contains("script")) {
            auto& scd = entData["script"];
            auto& sc = registry.AddComponent<scripting::ScriptComponent>(entity);
            sc.scriptPath = scd.value("scriptPath", "");
            if (scd.contains("properties") && scd["properties"].is_object()) {
                sc.propertyOverrides = scd["properties"];
            }
        }

        // Dialogue
        if (entData.contains("dialogue")) {
            auto& dd = entData["dialogue"];
            auto& dlg = registry.AddComponent<ecs::DialogueComponent>(entity);
            dlg.speakerName = dd.value("speakerName", "NPC");
            if (dd.contains("lines") && dd["lines"].is_array()) {
                for (auto& line : dd["lines"])
                    dlg.lines.push_back(line.get<std::string>());
            }
        }

        // Zone Transition
        if (entData.contains("zoneTransition")) {
            auto& ztd = entData["zoneTransition"];
            auto& zt = registry.AddComponent<ecs::ZoneTransitionComponent>(entity);
            zt.targetScene = ztd.value("targetScene", "");
            zt.spawnPosition = JsonToVec3(ztd.value("spawnPosition", json::array({0, 5, 0})), glm::vec3(0, 5, 0));
            zt.targetSpawnId = ztd.value("targetSpawnId", "");
            zt.transitionType = ztd.value("transitionType", 0);
            zt.transitionDuration = ztd.value("transitionDuration", 0.5f);
        }

        // Spawn Point
        if (entData.contains("spawnPoint")) {
            auto& spd = entData["spawnPoint"];
            auto& sp = registry.AddComponent<ecs::SpawnPointComponent>(entity);
            sp.spawnId = spd.value("spawnId", "");
        }

        // Third Person Camera
        if (entData.contains("thirdPersonCamera")) {
            auto& cd = entData["thirdPersonCamera"];
            auto& cam = registry.AddComponent<ecs::ThirdPersonCameraComponent>(entity);
            cam.distance = cd.value("distance", 8.0f);
            cam.minDistance = cd.value("minDistance", 2.0f);
            cam.maxDistance = cd.value("maxDistance", 20.0f);
            cam.heightOffset = cd.value("heightOffset", 2.0f);
            cam.smoothSpeed = cd.value("smoothSpeed", 8.0f);
            cam.mouseSensitivity = cd.value("mouseSensitivity", 0.15f);
            cam.scrollSensitivity = cd.value("scrollSensitivity", 2.0f);
            cam.minPitch = cd.value("minPitch", -60.0f);
            cam.maxPitch = cd.value("maxPitch", 75.0f);
            cam.fov = cd.value("fov", 45.0f);
            cam.collisionOffset = cd.value("collisionOffset", 0.3f);
        }

        // Animation
        if (entData.contains("animation")) {
            auto& acd = entData["animation"];
            auto& ac = registry.AddComponent<ecs::AnimationComponent>(entity);
            ac.currentClip = acd.value("currentClip", -1);
            ac.playing = acd.value("playing", false);
            ac.loop = acd.value("loop", true);
        }

        // Collider
        if (entData.contains("collider")) {
            auto& cold = entData["collider"];
            physics::ColliderComponent col;
            std::string type = cold.value("type", "aabb");
            if (type == "sphere") col.type = physics::ColliderComponent::Type::Sphere;
            else if (type == "capsule") col.type = physics::ColliderComponent::Type::Capsule;
            col.halfExtents = JsonToVec3(cold.value("halfExtents", json::array({0.5, 0.5, 0.5})), glm::vec3(0.5f));
            col.radius = cold.value("radius", 0.5f);
            col.isTrigger = cold.value("isTrigger", false);
            registry.AddComponent<physics::ColliderComponent>(entity, col);
        }

        // RigidBody
        if (entData.contains("rigidBody")) {
            auto& rbd = entData["rigidBody"];
            physics::RigidBodyComponent rb;
            rb.velocity = JsonToVec3(rbd["velocity"]);
            rb.useGravity = rbd.value("useGravity", true);
            registry.AddComponent<physics::RigidBodyComponent>(entity, rb);
        }

        createdEntities.push_back(entity);
    }

    // Resolve parent-child hierarchy (second pass)
    for (int i = 0; i < static_cast<int>(entArray.size()); ++i) {
        if (entArray[i].contains("parentIndex")) {
            int parentIdx = entArray[i]["parentIndex"].get<int>();
            if (parentIdx >= 0 && parentIdx < static_cast<int>(createdEntities.size())) {
                scene->SetParent(createdEntities[i], createdEntities[parentIdx]);
            }
        }
    }

    std::cout << "SceneSerializer: Loaded " << createdEntities.size() << " entities from " << jsonPath << std::endl;
    return scene;
}

// ─── LoadFromJson (restore into existing scene) ────────────────────────────

void SceneSerializer::LoadFromJson(Scene& scene, const json& data) {
    sPrimitiveCache.clear();

    auto& registry = scene.GetRegistry();
    auto& rm = ResourceManager::Instance();

    // Clear all entities but keep scene-level state (terrain, HDR, lights, collision)
    registry.Clear();

    int version = data.value("version", 1);
    if (version < 2 || !data.contains("entities")) return;

    auto& entArray = data["entities"];
    std::vector<ecs::Entity> createdEntities;
    createdEntities.reserve(entArray.size());

    for (auto& entData : entArray) {
        std::string name;
        if (entData.contains("tag")) {
            name = entData["tag"].value("name", "");
        }
        auto entity = scene.CreateEntity(name);

        // Tag layer
        if (entData.contains("tag") && registry.HasComponent<ecs::TagComponent>(entity)) {
            registry.GetComponent<ecs::TagComponent>(entity).layer =
                entData["tag"].value("layer", 0u);
        }

        // Transform
        if (entData.contains("transform")) {
            auto& td = entData["transform"];
            if (!registry.HasComponent<ecs::TransformComponent>(entity))
                registry.AddComponent<ecs::TransformComponent>(entity);
            auto& t = registry.GetComponent<ecs::TransformComponent>(entity);
            t.position = JsonToVec3(td["position"]);
            t.rotation = JsonToQuat(td["rotation"]);
            t.scale = JsonToVec3(td["scale"], glm::vec3(1.0f));
            t.worldMatrix = t.GetMatrix();
        }

        // Render
        if (entData.contains("render")) {
            auto& rd = entData["render"];
            auto& rc = registry.AddComponent<ecs::RenderComponent>(entity);
            rc.modelPath = rd.value("modelPath", "");
            rc.primitiveDesc = rd.value("primitiveDesc", "");
            rc.visible = rd.value("visible", true);
            rc.castShadow = rd.value("castShadow", true);
            rc.isFoliage = rd.value("isFoliage", false);
            if (!rc.modelPath.empty()) {
                auto model = rm.LoadModel(rc.modelPath);
                rc.model = model.get();
            } else if (!rc.primitiveDesc.empty()) {
                auto prim = CreatePrimitiveFromDesc(rc.primitiveDesc);
                if (prim) {
                    rc.model = prim.get();
                    sPrimitiveCache.push_back(std::move(prim));
                }
            }
        }

        // Point Light
        if (entData.contains("pointLight")) {
            auto& pld = entData["pointLight"];
            auto& pl = registry.AddComponent<ecs::PointLightComponent>(entity);
            pl.color = JsonToVec3(pld["color"], glm::vec3(1.0f));
            pl.intensity = pld.value("intensity", 10.0f);
        }

        // Spot Light
        if (entData.contains("spotLight")) {
            auto& sld = entData["spotLight"];
            auto& sl = registry.AddComponent<ecs::SpotLightComponent>(entity);
            sl.color = JsonToVec3(sld["color"], glm::vec3(1.0f));
            sl.intensity = sld.value("intensity", 10.0f);
            sl.direction = JsonToVec3(sld["direction"], glm::vec3(0, -1, 0));
            sl.cutOff = sld.value("cutOff", 0.9063f);
            sl.outerCutOff = sld.value("outerCutOff", 0.8192f);
        }

        // Emissive
        if (entData.contains("emissive")) {
            auto& emd = entData["emissive"];
            auto& em = registry.AddComponent<ecs::EmissiveComponent>(entity);
            em.color = JsonToVec3(emd["color"]);
            em.intensity = emd.value("intensity", 5.0f);
        }

        // SSS
        if (entData.contains("sss")) {
            auto& sssd = entData["sss"];
            auto& sss = registry.AddComponent<ecs::SSSComponent>(entity);
            sss.strength = sssd.value("strength", 0.5f);
            sss.tintColor = JsonToVec3(sssd["tintColor"], glm::vec3(1.0f, 0.2f, 0.1f));
        }

        // Dissolve
        if (entData.contains("dissolve")) {
            auto& disd = entData["dissolve"];
            auto& dis = registry.AddComponent<ecs::DissolveComponent>(entity);
            dis.amount = disd.value("amount", 0.0f);
            dis.edgeColor = JsonToVec3(disd["edgeColor"], glm::vec3(1.0f, 0.4f, 0.1f));
            dis.edgeWidth = disd.value("edgeWidth", 0.05f);
            dis.noiseScale = disd.value("noiseScale", 3.0f);
            dis.active = disd.value("active", false);
            dis.speed = disd.value("speed", 1.0f);
            dis.reverse = disd.value("reverse", false);
        }

        // Sprite
        if (entData.contains("sprite")) {
            auto& spd = entData["sprite"];
            auto& sp = registry.AddComponent<ecs::SpriteComponent>(entity);
            sp.texturePath = spd.value("texturePath", "");
            if (!sp.texturePath.empty()) {
                sp.textureID = rm.LoadTexture(sp.texturePath, true);
            }
            sp.size = glm::vec2(
                spd.value("size", json::array({1.0f, 1.0f}))[0].get<float>(),
                spd.value("size", json::array({1.0f, 1.0f}))[1].get<float>()
            );
            sp.color = JsonToVec4(spd.value("color", json::array({1,1,1,1})));
            sp.alphaClip = spd.value("alphaClip", 0.5f);
            sp.visible = spd.value("visible", true);
            sp.billboardMode = static_cast<ecs::SpriteComponent::BillboardMode>(spd.value("billboardMode", 0));
            sp.metallic = spd.value("metallic", 0.0f);
            sp.roughness = spd.value("roughness", 0.5f);
            sp.castShadow = spd.value("castShadow", true);
            sp.unlit = spd.value("unlit", true);
            sp.flipX = spd.value("flipX", false);
            sp.flipY = spd.value("flipY", false);
            sp.sheetGridSize = JsonToIVec2(spd.value("sheetGridSize", json::array({1,1})));
            sp.currentFrame = spd.value("currentFrame", 0);
            sp.animated = spd.value("animated", false);
            sp.frameRate = spd.value("frameRate", 12.0f);
            sp.frameStart = spd.value("frameStart", 0);
            sp.frameEnd = spd.value("frameEnd", 0);
            sp.looping = spd.value("looping", true);
        }

        // Particle Emitter
        if (entData.contains("particleEmitter")) {
            auto& ped = entData["particleEmitter"];
            auto& pe = registry.AddComponent<ecs::ParticleEmitterComponent>(entity);
            pe.config.direction = JsonToVec3(ped["direction"], glm::vec3(0, 1, 0));
            pe.config.spread = ped.value("spread", 0.5f);
            pe.config.minSpeed = ped.value("minSpeed", 1.0f);
            pe.config.maxSpeed = ped.value("maxSpeed", 3.0f);
            pe.config.minLifetime = ped.value("minLifetime", 0.5f);
            pe.config.maxLifetime = ped.value("maxLifetime", 2.0f);
            pe.config.startSize = ped.value("startSize", 0.1f);
            pe.config.endSize = ped.value("endSize", 0.0f);
            pe.config.startColor = JsonToVec4(ped.value("startColor", json::array({1,1,1,1})));
            pe.config.endColor = JsonToVec4(ped.value("endColor", json::array({1,1,1,0})));
            pe.config.gravity = JsonToVec3(ped["gravity"], glm::vec3(0, -9.81f, 0));
            pe.config.emitRate = ped.value("emitRate", 50.0f);
            pe.config.maxParticles = ped.value("maxParticles", 1000);
            pe.config.loop = ped.value("loop", true);
            pe.needsRegistration = true;
        }

        // Audio Source
        if (entData.contains("audioSource")) {
            auto& asd = entData["audioSource"];
            auto& as = registry.AddComponent<ecs::AudioSourceComponent>(entity);
            as.clipName = asd.value("clipName", "");
            as.volume = asd.value("volume", 1.0f);
            as.loop = asd.value("loop", false);
            as.playOnStart = asd.value("playOnStart", false);
        }

        // SDF
        if (entData.contains("sdf")) {
            auto& sdfd = entData["sdf"];
            auto& sdf = registry.AddComponent<ecs::SDFComponent>(entity);
            sdf.resolution = sdfd.value("resolution", 64);
        }

        // Script
        if (entData.contains("script")) {
            auto& scd = entData["script"];
            auto& sc = registry.AddComponent<scripting::ScriptComponent>(entity);
            sc.scriptPath = scd.value("scriptPath", "");
            if (scd.contains("properties") && scd["properties"].is_object()) {
                sc.propertyOverrides = scd["properties"];
            }
        }

        // Dialogue
        if (entData.contains("dialogue")) {
            auto& dd = entData["dialogue"];
            auto& dlg = registry.AddComponent<ecs::DialogueComponent>(entity);
            dlg.speakerName = dd.value("speakerName", "NPC");
            if (dd.contains("lines") && dd["lines"].is_array()) {
                for (auto& line : dd["lines"])
                    dlg.lines.push_back(line.get<std::string>());
            }
        }

        // Zone Transition
        if (entData.contains("zoneTransition")) {
            auto& ztd = entData["zoneTransition"];
            auto& zt = registry.AddComponent<ecs::ZoneTransitionComponent>(entity);
            zt.targetScene = ztd.value("targetScene", "");
            zt.spawnPosition = JsonToVec3(ztd.value("spawnPosition", json::array({0, 5, 0})), glm::vec3(0, 5, 0));
            zt.targetSpawnId = ztd.value("targetSpawnId", "");
            zt.transitionType = ztd.value("transitionType", 0);
            zt.transitionDuration = ztd.value("transitionDuration", 0.5f);
        }

        // Spawn Point
        if (entData.contains("spawnPoint")) {
            auto& spd = entData["spawnPoint"];
            auto& sp = registry.AddComponent<ecs::SpawnPointComponent>(entity);
            sp.spawnId = spd.value("spawnId", "");
        }

        // Third Person Camera
        if (entData.contains("thirdPersonCamera")) {
            auto& cd = entData["thirdPersonCamera"];
            auto& cam = registry.AddComponent<ecs::ThirdPersonCameraComponent>(entity);
            cam.distance = cd.value("distance", 8.0f);
            cam.minDistance = cd.value("minDistance", 2.0f);
            cam.maxDistance = cd.value("maxDistance", 20.0f);
            cam.heightOffset = cd.value("heightOffset", 2.0f);
            cam.smoothSpeed = cd.value("smoothSpeed", 8.0f);
            cam.mouseSensitivity = cd.value("mouseSensitivity", 0.15f);
            cam.scrollSensitivity = cd.value("scrollSensitivity", 2.0f);
            cam.minPitch = cd.value("minPitch", -60.0f);
            cam.maxPitch = cd.value("maxPitch", 75.0f);
            cam.fov = cd.value("fov", 45.0f);
            cam.collisionOffset = cd.value("collisionOffset", 0.3f);
        }

        // Animation
        if (entData.contains("animation")) {
            auto& acd = entData["animation"];
            auto& ac = registry.AddComponent<ecs::AnimationComponent>(entity);
            ac.currentClip = acd.value("currentClip", -1);
            ac.playing = acd.value("playing", false);
            ac.loop = acd.value("loop", true);
        }

        // Collider
        if (entData.contains("collider")) {
            auto& cold = entData["collider"];
            physics::ColliderComponent col;
            std::string type = cold.value("type", "aabb");
            if (type == "sphere") col.type = physics::ColliderComponent::Type::Sphere;
            else if (type == "capsule") col.type = physics::ColliderComponent::Type::Capsule;
            col.halfExtents = JsonToVec3(cold.value("halfExtents", json::array({0.5, 0.5, 0.5})), glm::vec3(0.5f));
            col.radius = cold.value("radius", 0.5f);
            col.isTrigger = cold.value("isTrigger", false);
            registry.AddComponent<physics::ColliderComponent>(entity, col);
        }

        // RigidBody
        if (entData.contains("rigidBody")) {
            auto& rbd = entData["rigidBody"];
            physics::RigidBodyComponent rb;
            rb.velocity = JsonToVec3(rbd["velocity"]);
            rb.useGravity = rbd.value("useGravity", true);
            registry.AddComponent<physics::RigidBodyComponent>(entity, rb);
        }

        createdEntities.push_back(entity);
    }

    // Resolve parent-child hierarchy (second pass)
    for (int i = 0; i < static_cast<int>(entArray.size()); ++i) {
        if (entArray[i].contains("parentIndex")) {
            int parentIdx = entArray[i]["parentIndex"].get<int>();
            if (parentIdx >= 0 && parentIdx < static_cast<int>(createdEntities.size())) {
                scene.SetParent(createdEntities[i], createdEntities[parentIdx]);
            }
        }
    }

    // Re-attach terrain model (it survives Clear since it's on the Scene object, not in the registry)
    Model* terrainModel = scene.GetTerrainModel();
    if (terrainModel) {
        for (auto entity : createdEntities) {
            if (registry.HasComponent<ecs::TagComponent>(entity)) {
                auto& tag = registry.GetComponent<ecs::TagComponent>(entity);
                if (tag.name == "Terrain" && registry.HasComponent<ecs::RenderComponent>(entity)) {
                    auto& rc = registry.GetComponent<ecs::RenderComponent>(entity);
                    if (!rc.model) {
                        rc.model = terrainModel;
                    }
                    break;
                }
            }
        }
    }

    std::cout << "SceneSerializer: Restored " << createdEntities.size() << " entities from snapshot" << std::endl;
}

} // namespace scene
