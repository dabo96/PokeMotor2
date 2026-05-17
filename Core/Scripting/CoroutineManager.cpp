#include "CoroutineManager.h"
#include "ScriptEngine.h"
#include <algorithm>
#include <iostream>

namespace scripting {

void CoroutineManager::StartCoroutine(sol::state& lua, sol::function fn,
                                       sol::table instance, ecs::Entity owner)
{
    ActiveCoroutine ac;
    ac.thread = sol::thread::create(lua);
    ac.coroutine = sol::coroutine(ac.thread.state(), fn);
    ac.owner = owner;
    ac.waitTime = 0.0f;
    ac.finished = false;

    // First resume with instance as self argument
    auto result = ac.coroutine(instance);
    if (!ac.coroutine.runnable()) {
        ac.finished = true;
    } else if (result.valid() && result.get_type() == sol::type::number) {
        ac.waitTime = result.get<float>();
    }

    if (!ac.finished) {
        mCoroutines.push_back(std::move(ac));
    }
}

void CoroutineManager::Update(float dt)
{
    for (auto& ac : mCoroutines) {
        if (ac.finished) continue;

        ac.waitTime -= dt;
        if (ac.waitTime > 0.0f) continue;

        auto result = ac.coroutine();
        if (!ac.coroutine.runnable()) {
            ac.finished = true;
        } else if (result.valid() && result.get_type() == sol::type::number) {
            ac.waitTime = result.get<float>();
        } else {
            ac.waitTime = 0.0f; // resume next frame
        }
    }

    // Erase finished
    mCoroutines.erase(
        std::remove_if(mCoroutines.begin(), mCoroutines.end(),
                       [](const ActiveCoroutine& ac) { return ac.finished; }),
        mCoroutines.end());
}

void CoroutineManager::RemoveCoroutines(ecs::Entity entity)
{
    mCoroutines.erase(
        std::remove_if(mCoroutines.begin(), mCoroutines.end(),
                       [entity](const ActiveCoroutine& ac) { return ac.owner == entity; }),
        mCoroutines.end());
}

void CoroutineManager::Clear()
{
    mCoroutines.clear();
}

} // namespace scripting
