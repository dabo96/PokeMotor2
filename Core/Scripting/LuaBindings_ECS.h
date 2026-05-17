#pragma once

#include <sol/sol.hpp>

namespace ecs { class Registry; }

namespace scripting {
    void RegisterECSBindings(sol::state& lua);
    void SetWorldGlobal(sol::state& lua, ecs::Registry* registry);
}
