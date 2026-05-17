#include "LuaBindings_FileSystem.h"
#include "../Persistence/FileSystemManager.h"
#include "../Persistence/ConfigManager.h"
#include <iostream>

namespace scripting {

// ── Lua table <-> JSON conversion ────────────────────────────────────────────

static json LuaToJson(const sol::object& obj)
{
    switch (obj.get_type()) {
    case sol::type::nil:
    case sol::type::none:
        return nullptr;

    case sol::type::boolean:
        return obj.as<bool>();

    case sol::type::number:
        // Preserve integers vs floats
        if (obj.is<int>()) {
            double val = obj.as<double>();
            if (val == static_cast<int>(val)) {
                return static_cast<int>(val);
            }
        }
        return obj.as<double>();

    case sol::type::string:
        return obj.as<std::string>();

    case sol::type::table: {
        sol::table tbl = obj.as<sol::table>();

        // Detect if table is an array (consecutive integer keys starting at 1)
        bool isArray = true;
        int maxKey = 0;
        int count = 0;
        for (auto& [k, v] : tbl) {
            count++;
            if (k.get_type() == sol::type::number) {
                int idx = k.as<int>();
                if (idx > maxKey) maxKey = idx;
            } else {
                isArray = false;
                break;
            }
        }
        if (isArray && maxKey == count && count > 0) {
            json arr = json::array();
            for (int i = 1; i <= maxKey; i++) {
                arr.push_back(LuaToJson(tbl[i]));
            }
            return arr;
        }

        // Otherwise it's an object
        json obj_json = json::object();
        for (auto& [k, v] : tbl) {
            std::string key;
            if (k.get_type() == sol::type::string) {
                key = k.as<std::string>();
            } else if (k.get_type() == sol::type::number) {
                key = std::to_string(k.as<int>());
            } else {
                continue;
            }
            obj_json[key] = LuaToJson(v);
        }
        return obj_json;
    }

    default:
        return nullptr;
    }
}

static sol::object JsonToLua(sol::state& lua, const json& j)
{
    if (j.is_null()) {
        return sol::nil;
    }
    if (j.is_boolean()) {
        return sol::make_object(lua, j.get<bool>());
    }
    if (j.is_number_integer()) {
        return sol::make_object(lua, j.get<int>());
    }
    if (j.is_number_float()) {
        return sol::make_object(lua, j.get<double>());
    }
    if (j.is_string()) {
        return sol::make_object(lua, j.get<std::string>());
    }
    if (j.is_array()) {
        sol::table tbl = lua.create_table();
        for (size_t i = 0; i < j.size(); i++) {
            tbl[static_cast<int>(i + 1)] = JsonToLua(lua, j[i]);
        }
        return tbl;
    }
    if (j.is_object()) {
        sol::table tbl = lua.create_table();
        for (auto& [key, val] : j.items()) {
            tbl[key] = JsonToLua(lua, val);
        }
        return tbl;
    }
    return sol::nil;
}

// ── Binding registration ─────────────────────────────────────────────────────

void RegisterFileSystemBindings(sol::state& lua)
{
    // ── FileSystem namespace ─────────────────────────────────────────────
    auto fs = lua.create_named_table("FileSystem");

    fs.set_function("save", [&lua](const std::string& path, sol::table data) -> bool {
        json j = LuaToJson(data);
        return persistence::FileSystemManager::Instance().Save(path, j);
    });

    fs.set_function("load", [&lua](const std::string& path) -> sol::object {
        json j = persistence::FileSystemManager::Instance().Load(path);
        if (j.is_null()) return sol::nil;
        return JsonToLua(lua, j);
    });

    fs.set_function("saveSlot", [&lua](int slot, sol::table data) -> bool {
        json j = LuaToJson(data);
        return persistence::FileSystemManager::Instance().SaveSlot(slot, j);
    });

    fs.set_function("loadSlot", [&lua](int slot) -> sol::object {
        json j = persistence::FileSystemManager::Instance().LoadSlot(slot);
        if (j.is_null()) return sol::nil;
        return JsonToLua(lua, j);
    });

    fs.set_function("slotExists", [](int slot) -> bool {
        return persistence::FileSystemManager::Instance().SlotExists(slot);
    });

    fs.set_function("deleteSlot", [](int slot) -> bool {
        return persistence::FileSystemManager::Instance().DeleteSlot(slot);
    });

    fs.set_function("listSlots", [&lua]() -> sol::table {
        auto slots = persistence::FileSystemManager::Instance().ListSlots();
        sol::table tbl = lua.create_table();
        for (size_t i = 0; i < slots.size(); i++) {
            tbl[static_cast<int>(i + 1)] = slots[i];
        }
        return tbl;
    });

    fs.set_function("exists", [](const std::string& path) -> bool {
        return persistence::FileSystemManager::Instance().Exists(path);
    });

    fs.set_function("delete", [](const std::string& path) -> bool {
        return persistence::FileSystemManager::Instance().Delete(path);
    });

    // ── Config namespace ─────────────────────────────────────────────────
    auto config = lua.create_named_table("Config");

    config.set_function("save", [&lua](const std::string& key, sol::object value) {
        json j = LuaToJson(value);
        persistence::ConfigManager::Instance().Save(key, j);
    });

    config.set_function("load", [&lua](const std::string& key, sol::optional<sol::object> defaultValue) -> sol::object {
        json def = nullptr;
        if (defaultValue.has_value()) {
            def = LuaToJson(defaultValue.value());
        }
        json result = persistence::ConfigManager::Instance().Load(key, def);
        if (result.is_null()) return sol::nil;
        return JsonToLua(lua, result);
    });

    config.set_function("has", [](const std::string& key) -> bool {
        return persistence::ConfigManager::Instance().Has(key);
    });

    config.set_function("remove", [](const std::string& key) {
        persistence::ConfigManager::Instance().Remove(key);
    });
}

} // namespace scripting
