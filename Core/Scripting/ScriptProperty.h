#pragma once

#include <string>
#include <variant>
#include <vector>
#include <glm/vec3.hpp>

namespace scripting {

enum class PropertyType {
    Float, Int, Bool, String, Color, Vec3
};

struct PropertyDef {
    std::string name;
    PropertyType type = PropertyType::Float;
    std::variant<float, int, bool, std::string, glm::vec3> defaultValue;
    float min = 0.0f;
    float max = 0.0f;
    bool hasRange = false;
    std::string tooltip;
};

struct ScriptPropertySchema {
    std::vector<PropertyDef> properties;
};

} // namespace scripting
