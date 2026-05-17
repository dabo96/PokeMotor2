#include "LuaBindings_Math.h"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>
#include <glm/gtx/compatibility.hpp>
#include <sstream>

namespace scripting {

void RegisterMathBindings(sol::state& lua)
{
    // -------------------------------------------------------------------------
    // Vec3
    // -------------------------------------------------------------------------
    lua.new_usertype<glm::vec3>("Vec3",
        sol::constructors<
            glm::vec3(),
            glm::vec3(float),
            glm::vec3(float, float, float)
        >(),
        sol::call_constructor, sol::constructors<
            glm::vec3(),
            glm::vec3(float),
            glm::vec3(float, float, float)
        >(),

        "x", &glm::vec3::x,
        "y", &glm::vec3::y,
        "z", &glm::vec3::z,

        // Operators
        sol::meta_function::addition,
            [](const glm::vec3& a, const glm::vec3& b) { return a + b; },
        sol::meta_function::subtraction,
            [](const glm::vec3& a, const glm::vec3& b) { return a - b; },
        sol::meta_function::multiplication, sol::overload(
            [](const glm::vec3& a, float b) { return a * b; },
            [](float a, const glm::vec3& b) { return a * b; },
            [](const glm::vec3& a, const glm::vec3& b) { return a * b; }
        ),
        sol::meta_function::division, sol::overload(
            [](const glm::vec3& a, float b) { return a / b; },
            [](const glm::vec3& a, const glm::vec3& b) { return a / b; }
        ),
        sol::meta_function::unary_minus,
            [](const glm::vec3& a) { return -a; },
        sol::meta_function::equal_to,
            [](const glm::vec3& a, const glm::vec3& b) { return a == b; },
        sol::meta_function::to_string,
            [](const glm::vec3& v) {
                std::ostringstream ss;
                ss << "Vec3(" << v.x << ", " << v.y << ", " << v.z << ")";
                return ss.str();
            },

        // Methods
        "length", [](const glm::vec3& v) { return glm::length(v); },
        "lengthSquared", [](const glm::vec3& v) { return glm::dot(v, v); },
        "normalize", [](const glm::vec3& v) {
            float len = glm::length(v);
            return len > 0.0001f ? v / len : glm::vec3(0.0f);
        },
        "dot", [](const glm::vec3& a, const glm::vec3& b) { return glm::dot(a, b); },
        "cross", [](const glm::vec3& a, const glm::vec3& b) { return glm::cross(a, b); },
        "lerp", [](const glm::vec3& a, const glm::vec3& b, float t) { return glm::lerp(a, b, t); },
        "distance", [](const glm::vec3& a, const glm::vec3& b) { return glm::distance(a, b); }
    );

    // Static Vec3 constants — set via Lua to avoid sol2 proxy issues with same-type values
    lua.safe_script(R"(
        Vec3.ZERO    = Vec3.new(0, 0, 0)
        Vec3.ONE     = Vec3.new(1, 1, 1)
        Vec3.UP      = Vec3.new(0, 1, 0)
        Vec3.DOWN    = Vec3.new(0, -1, 0)
        Vec3.FORWARD = Vec3.new(0, 0, -1)
        Vec3.BACK    = Vec3.new(0, 0, 1)
        Vec3.RIGHT   = Vec3.new(1, 0, 0)
        Vec3.LEFT    = Vec3.new(-1, 0, 0)
    )");

    // -------------------------------------------------------------------------
    // Vec2
    // -------------------------------------------------------------------------
    lua.new_usertype<glm::vec2>("Vec2",
        sol::constructors<
            glm::vec2(),
            glm::vec2(float),
            glm::vec2(float, float)
        >(),

        "x", &glm::vec2::x,
        "y", &glm::vec2::y,

        sol::meta_function::addition,
            [](const glm::vec2& a, const glm::vec2& b) { return a + b; },
        sol::meta_function::subtraction,
            [](const glm::vec2& a, const glm::vec2& b) { return a - b; },
        sol::meta_function::multiplication, sol::overload(
            [](const glm::vec2& a, float b) { return a * b; },
            [](float a, const glm::vec2& b) { return a * b; }
        ),
        sol::meta_function::to_string,
            [](const glm::vec2& v) {
                std::ostringstream ss;
                ss << "Vec2(" << v.x << ", " << v.y << ")";
                return ss.str();
            },

        "length", [](const glm::vec2& v) { return glm::length(v); },
        "normalize", [](const glm::vec2& v) {
            float len = glm::length(v);
            return len > 0.0001f ? v / len : glm::vec2(0.0f);
        }
    );

    // -------------------------------------------------------------------------
    // Quat
    // -------------------------------------------------------------------------
    lua.new_usertype<glm::quat>("Quat",
        sol::constructors<
            glm::quat(),
            glm::quat(float, float, float, float)
        >(),

        "w", &glm::quat::w,
        "x", &glm::quat::x,
        "y", &glm::quat::y,
        "z", &glm::quat::z,

        sol::meta_function::multiplication,
            [](const glm::quat& a, const glm::quat& b) { return a * b; },
        sol::meta_function::equal_to,
            [](const glm::quat& a, const glm::quat& b) { return a == b; },
        sol::meta_function::to_string,
            [](const glm::quat& q) {
                std::ostringstream ss;
                ss << "Quat(" << q.w << ", " << q.x << ", " << q.y << ", " << q.z << ")";
                return ss.str();
            },

        "normalize", [](const glm::quat& q) { return glm::normalize(q); },
        "slerp", [](const glm::quat& a, const glm::quat& b, float t) {
            return glm::slerp(a, b, t);
        },
        "eulerAngles", [](const glm::quat& q) { return glm::eulerAngles(q); },
        "rotate", [](const glm::quat& q, const glm::vec3& v) { return q * v; },
        "inverse", [](const glm::quat& q) { return glm::inverse(q); }
    );

    // Quat static constants & factory functions — set via Lua table to avoid sol2 proxy issues
    lua.safe_script("Quat.IDENTITY = Quat.new(1, 0, 0, 0)");
    lua["Quat"]["fromEuler"] = [](float pitch, float yaw, float roll) {
        return glm::quat(glm::vec3(pitch, yaw, roll));
    };
    lua["Quat"]["fromAxisAngle"] = [](const glm::vec3& axis, float angle) {
        return glm::angleAxis(angle, glm::normalize(axis));
    };
    lua["Quat"]["lookAt"] = [](const glm::vec3& direction, const glm::vec3& up) {
        return glm::quatLookAt(glm::normalize(direction), up);
    };

    // -------------------------------------------------------------------------
    // Math utility namespace
    // -------------------------------------------------------------------------
    auto mathNs = lua.create_named_table("MathUtil");
    mathNs["lerp"] = [](float a, float b, float t) { return a + (b - a) * t; };
    mathNs["clamp"] = [](float v, float minVal, float maxVal) { return glm::clamp(v, minVal, maxVal); };
    mathNs["radians"] = [](float degrees) { return glm::radians(degrees); };
    mathNs["degrees"] = [](float radians) { return glm::degrees(radians); };
}

} // namespace scripting
