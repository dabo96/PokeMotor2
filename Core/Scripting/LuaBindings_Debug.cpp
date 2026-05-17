#include "LuaBindings_Debug.h"
#include "../Debug/DebugDraw.h"
#include "../Debug/DebugConsole.h"

namespace scripting {

void RegisterDebugBindings(sol::state& lua) {
    auto debugTable = lua.create_named_table("Debug");

    // Logging
    debugTable.set_function("Log", [](const std::string& msg) {
        DebugConsole::Instance().Log(msg);
    });

    debugTable.set_function("Warn", [](const std::string& msg) {
        DebugConsole::Instance().Warn(msg);
    });

    debugTable.set_function("Error", [](const std::string& msg) {
        DebugConsole::Instance().Error(msg);
    });

    // Debug draw
    debugTable.set_function("DrawLine", [](float x1, float y1, float z1,
                                           float x2, float y2, float z2,
                                           sol::optional<float> r, sol::optional<float> g, sol::optional<float> b) {
        glm::vec3 color(r.value_or(1.0f), g.value_or(1.0f), b.value_or(0.0f));
        DebugDraw::Instance().Line(glm::vec3(x1, y1, z1), glm::vec3(x2, y2, z2), color);
    });

    debugTable.set_function("DrawSphere", [](float x, float y, float z, float radius,
                                             sol::optional<float> r, sol::optional<float> g, sol::optional<float> b) {
        glm::vec3 color(r.value_or(0.0f), g.value_or(1.0f), b.value_or(1.0f));
        DebugDraw::Instance().Sphere(glm::vec3(x, y, z), radius, color);
    });

    debugTable.set_function("DrawAABB", [](float mnx, float mny, float mnz,
                                           float mxx, float mxy, float mxz,
                                           sol::optional<float> r, sol::optional<float> g, sol::optional<float> b) {
        glm::vec3 color(r.value_or(0.0f), g.value_or(1.0f), b.value_or(0.0f));
        DebugDraw::Instance().AABB(glm::vec3(mnx, mny, mnz), glm::vec3(mxx, mxy, mxz), color);
    });

    // Console command registration from Lua
    debugTable.set_function("RegisterCommand", [](const std::string& name, const std::string& help, sol::function fn) {
        DebugConsole::Instance().RegisterCommand(name, help,
            [fn](const std::vector<std::string>& args) -> std::string {
                sol::state_view luaView(fn.lua_state());
                sol::table argTable = luaView.create_table();
                for (size_t i = 0; i < args.size(); i++) {
                    argTable[i + 1] = args[i];
                }
                auto result = fn(argTable);
                if (result.valid() && result.get_type() == sol::type::string) {
                    return result.get<std::string>();
                }
                return "";
            });
    });
}

} // namespace scripting
