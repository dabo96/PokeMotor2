#include "LuaBindings_Animation.h"
#include "../ECS/Registry.h"
#include "../ECS/CommonComponents.h"
#include "../../Rendering/Animator.h"

namespace scripting {

void RegisterAnimationBindings(sol::state& lua) {
    auto animTable = lua.create_named_table("Animation");

    animTable.set_function("Play", [&lua](uint32_t entityId, sol::optional<int> clipIndex, sol::optional<bool> loop) {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (!ac.animator) return;
        int clip = clipIndex.value_or(0);
        bool lp = loop.value_or(true);
        ac.animator->PlayClip(clip, lp);
        ac.currentClip = clip;
        ac.playing = true;
        ac.loop = lp;
    });

    animTable.set_function("Crossfade", [&lua](uint32_t entityId, int clipIndex, float duration, sol::optional<bool> loop) {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (!ac.animator) return;
        bool lp = loop.value_or(true);
        ac.animator->CrossfadeTo(clipIndex, duration, lp);
        ac.currentClip = clipIndex;
        ac.playing = true;
        ac.loop = lp;
    });

    animTable.set_function("Stop", [&lua](uint32_t entityId) {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (ac.animator) ac.animator->Stop();
        ac.playing = false;
    });

    animTable.set_function("IsPlaying", [&lua](uint32_t entityId) -> bool {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return false;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return false;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return false;
        return reg->GetComponent<ecs::AnimationComponent>(entity).playing;
    });

    animTable.set_function("IsBlending", [&lua](uint32_t entityId) -> bool {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return false;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return false;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return false;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        return ac.animator && ac.animator->IsBlending();
    });

    animTable.set_function("GetClipCount", [&lua](uint32_t entityId) -> int {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return 0;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return 0;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return 0;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        return ac.animator ? ac.animator->GetClipCount() : 0;
    });

    animTable.set_function("GetClipName", [&lua](uint32_t entityId, int clipIndex) -> std::string {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return "";
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return "";
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return "";
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (!ac.animator || clipIndex < 0 || clipIndex >= ac.animator->GetClipCount()) return "";
        return ac.animator->GetClipName(clipIndex);
    });

    // Frame events
    animTable.set_function("AddFrameEvent", [&lua](uint32_t entityId, int clipIndex, float time, const std::string& name) {
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (ac.animator) ac.animator->AddFrameEvent(clipIndex, time, name);
    });

    animTable.set_function("GetFiredEvents", [&lua](uint32_t entityId) -> sol::table {
        sol::table result = lua.create_table();
        auto worldObj = lua["world"];
        if (!worldObj.valid()) return result;
        auto* reg = worldObj.get<ecs::Registry*>();
        if (!reg) return result;
        ecs::Entity entity = static_cast<ecs::Entity>(entityId);
        if (!reg->HasComponent<ecs::AnimationComponent>(entity)) return result;
        auto& ac = reg->GetComponent<ecs::AnimationComponent>(entity);
        if (!ac.animator) return result;
        auto& events = ac.animator->GetFiredEvents();
        for (int i = 0; i < static_cast<int>(events.size()); ++i)
            result[i + 1] = events[i];
        return result;
    });
}

} // namespace scripting
