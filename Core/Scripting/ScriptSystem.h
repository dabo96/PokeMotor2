#pragma once

#include "Systems.h"
#include "Registry.h"
#include "EventBus.h"
#include "GameEvents.h"

namespace scripting {

class ScriptSystem : public ecs::System {
public:
    ScriptSystem() = default;
    ~ScriptSystem() = default;

    // Initialize: subscribe to collision/trigger events
    void Init(ecs::Registry& registry);

    // Called each fixed timestep (60Hz)
    void FixedUpdate(ecs::Registry& registry, float dt);

    // Called each frame — also initializes new scripts and checks hot-reload
    void Update(ecs::Registry& registry, float dt) override;

    // Shutdown: call OnDestroy on all scripts
    void Shutdown(ecs::Registry& registry);

private:
    // Initialize newly-added ScriptComponents
    void InitializeNewScripts(ecs::Registry& registry);

    // Cache function references from instance table
    void CacheFunctions(struct ScriptComponent& sc);

    // Event listener IDs for cleanup
    events::ListenerID mCollisionListenerID = 0;
    events::ListenerID mTriggerListenerID = 0;

    bool mInitialized = false;
};

} // namespace scripting
