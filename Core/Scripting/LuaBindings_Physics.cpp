#include "LuaBindings_Physics.h"
#include "ScriptEngine.h"
#include "CollisionSystem.h"
#include "TerrainCollider.h"
#include "Shapes.h"
#include "Registry.h"
#include "Entity.h"

namespace scripting {

void RegisterPhysicsBindings(sol::state& lua)
{
    // -------------------------------------------------------------------------
    // HitResult
    // -------------------------------------------------------------------------
    lua.new_usertype<physics::HitResult>("HitResult",
        "hit", &physics::HitResult::hit,
        "distance", &physics::HitResult::distance,
        "point", &physics::HitResult::point,
        "normal", &physics::HitResult::normal
    );

    // -------------------------------------------------------------------------
    // Physics namespace
    // -------------------------------------------------------------------------
    auto physicsNs = lua.create_named_table("Physics");

    physicsNs["raycast"] = [](const glm::vec3& origin, const glm::vec3& direction,
                              float maxDist, sol::optional<uint32_t> layerMask,
                              sol::optional<ecs::Entity> ignore) -> physics::HitResult {
        auto& engine = ScriptEngine::Instance();
        auto* collision = engine.GetCollisionSystem();
        auto* registry = engine.GetRegistry();
        if (!collision || !registry) return physics::HitResult{};

        physics::Ray ray{origin, glm::normalize(direction)};
        uint32_t mask = layerMask.value_or(physics::LAYER_ALL);
        ecs::Entity ign = ignore.value_or(ecs::NULL_ENTITY);

        return collision->Raycast(*registry, ray, maxDist, mask, ign);
    };

    physicsNs["raycastTerrain"] = [](const glm::vec3& origin, const glm::vec3& direction,
                                     sol::optional<float> maxDist) -> physics::HitResult {
        auto& engine = ScriptEngine::Instance();
        auto* collision = engine.GetCollisionSystem();
        if (!collision) return physics::HitResult{};

        physics::Ray ray{origin, glm::normalize(direction)};
        return collision->RaycastTerrain(ray, maxDist.value_or(1000.0f));
    };

    physicsNs["getTerrainHeight"] = [](float x, float z) -> sol::object {
        auto& engine = ScriptEngine::Instance();
        auto* collision = engine.GetCollisionSystem();
        if (!collision) return sol::nil;

        auto* terrain = collision->GetTerrain();
        if (!terrain) return sol::nil;

        auto height = terrain->GetHeightAt(x, z);
        if (height.has_value()) {
            return sol::make_object(engine.GetLuaState(), height.value());
        }
        return sol::make_object(engine.GetLuaState(), sol::nil);
    };

    physicsNs["getTerrainNormal"] = [](float x, float z) -> glm::vec3 {
        auto& engine = ScriptEngine::Instance();
        auto* collision = engine.GetCollisionSystem();
        if (!collision) return glm::vec3(0.0f, 1.0f, 0.0f);

        auto* terrain = collision->GetTerrain();
        if (!terrain) return glm::vec3(0.0f, 1.0f, 0.0f);

        return terrain->GetNormalAt(x, z);
    };

    physicsNs["isTerrainInBounds"] = [](float x, float z) -> bool {
        auto& engine = ScriptEngine::Instance();
        auto* collision = engine.GetCollisionSystem();
        if (!collision) return false;

        auto* terrain = collision->GetTerrain();
        if (!terrain) return false;

        return terrain->IsInBounds(x, z);
    };
}

} // namespace scripting
