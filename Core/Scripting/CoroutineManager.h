#pragma once

#include <vector>
#include <sol/sol.hpp>
#include "Entity.h"

namespace scripting {

struct ActiveCoroutine {
    sol::thread thread;
    sol::coroutine coroutine;
    ecs::Entity owner;
    float waitTime = 0.0f;
    bool finished = false;
};

class CoroutineManager {
public:
    // Start a new coroutine from a Lua function, bound to an entity
    void StartCoroutine(sol::state& lua, sol::function fn, sol::table instance, ecs::Entity owner);

    // Resume all ready coroutines (called each frame)
    void Update(float dt);

    // Remove all coroutines owned by an entity
    void RemoveCoroutines(ecs::Entity entity);

    // Remove all
    void Clear();

private:
    std::vector<ActiveCoroutine> mCoroutines;
};

} // namespace scripting
