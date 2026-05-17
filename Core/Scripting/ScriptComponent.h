#pragma once

#include <string>
#include <sol/sol.hpp>
#include <json.hpp>

namespace scripting {

struct ScriptPropertySchema;

struct ScriptComponent {
    std::string scriptPath;
    sol::table instance;

    // Cached function references for performance
    sol::protected_function onCreate;
    sol::protected_function onUpdate;
    sol::protected_function onFixedUpdate;
    sol::protected_function onDestroy;
    sol::protected_function onCollision;
    sol::protected_function onTriggerEnter;
    sol::protected_function onTriggerExit;
    sol::protected_function onHotReload;

    bool initialized = false;

    // Property system (C3)
    const ScriptPropertySchema* propertySchema = nullptr;
    nlohmann::json propertyOverrides;
};

} // namespace scripting
