#include "LuaBindings_Events.h"
#include "ScriptEngine.h"
#include "EventBus.h"
#include "GameEvents.h"
#include "Entity.h"

#include <unordered_map>
#include <vector>
#include <string>

namespace scripting {

// Lua-side event system for string-based events
// Stored in Lua state as __event_listeners table
static void EmitLuaEvent(sol::state& lua, const std::string& eventName, sol::table data)
{
    sol::table listeners = lua["__event_listeners"];
    if (!listeners.valid()) return;

    sol::table eventListeners = listeners[eventName];
    if (!eventListeners.valid()) return;

    for (auto& [key, value] : eventListeners) {
        sol::protected_function fn = value.as<sol::protected_function>();
        if (fn.valid()) {
            auto result = fn(data);
            if (!result.valid()) {
                sol::error err = result;
                ScriptEngine::LogError("Event(" + eventName + ")", err.what());
            }
        }
    }
}

void RegisterEventsBindings(sol::state& lua)
{
    // Create the listener storage table
    lua["__event_listeners"] = lua.create_table();
    lua["__event_next_id"] = 1;

    // -------------------------------------------------------------------------
    // Events namespace
    // -------------------------------------------------------------------------
    auto eventsNs = lua.create_named_table("Events");

    // Subscribe to a string-based event, returns listener ID
    eventsNs["subscribe"] = [&lua](const std::string& eventName, sol::protected_function callback) -> int {
        sol::table listeners = lua["__event_listeners"];

        if (!listeners[eventName].valid() || listeners[eventName].get_type() != sol::type::table) {
            listeners[eventName] = lua.create_table();
        }

        int id = lua["__event_next_id"];
        lua["__event_next_id"] = id + 1;

        sol::table eventListeners = listeners[eventName];
        eventListeners[id] = callback;

        return id;
    };

    // Unsubscribe by event name + listener ID
    eventsNs["unsubscribe"] = [&lua](const std::string& eventName, int listenerID) {
        sol::table listeners = lua["__event_listeners"];
        if (!listeners.valid()) return;

        sol::table eventListeners = listeners[eventName];
        if (!eventListeners.valid()) return;

        eventListeners[listenerID] = sol::nil;
    };

    // Emit a string-based event with data table
    eventsNs["emit"] = [&lua](const std::string& eventName, sol::optional<sol::table> data) {
        sol::table eventData = data.value_or(lua.create_table());
        EmitLuaEvent(lua, eventName, eventData);
    };

    // Bridge C++ events to Lua string events
    // Subscribe to C++ BattleStartEvent -> emit Lua "BattleStart"
    events::EventBus::Instance().Subscribe<events::BattleStartEvent>(
        [&lua](const events::BattleStartEvent& evt) {
            sol::table data = lua.create_table();
            data["wildPokemon"] = evt.wildPokemon;
            data["trainer"] = evt.trainer;
            EmitLuaEvent(lua, "BattleStart", data);
        }
    );

    events::EventBus::Instance().Subscribe<events::BattleEndEvent>(
        [&lua](const events::BattleEndEvent& evt) {
            sol::table data = lua.create_table();
            data["playerWon"] = evt.playerWon;
            EmitLuaEvent(lua, "BattleEnd", data);
        }
    );

    events::EventBus::Instance().Subscribe<events::DialogueStartEvent>(
        [&lua](const events::DialogueStartEvent& evt) {
            sol::table data = lua.create_table();
            data["dialogueID"] = evt.dialogueID;
            data["speaker"] = evt.speaker;
            EmitLuaEvent(lua, "DialogueStart", data);
        }
    );

    events::EventBus::Instance().Subscribe<events::DialogueEndEvent>(
        [&lua](const events::DialogueEndEvent& evt) {
            sol::table data = lua.create_table();
            data["dialogueID"] = evt.dialogueID;
            EmitLuaEvent(lua, "DialogueEnd", data);
        }
    );

    events::EventBus::Instance().Subscribe<events::SceneChangeEvent>(
        [&lua](const events::SceneChangeEvent& evt) {
            sol::table data = lua.create_table();
            data["sceneName"] = evt.sceneName;
            data["spawnPosition"] = evt.spawnPosition;
            EmitLuaEvent(lua, "SceneChange", data);
        }
    );

    // Emit C++ events from Lua
    eventsNs["emitBattleStart"] = [](ecs::Entity wildPokemon, sol::optional<ecs::Entity> trainer) {
        events::BattleStartEvent evt;
        evt.wildPokemon = wildPokemon;
        evt.trainer = trainer.value_or(ecs::NULL_ENTITY);
        events::EventBus::Instance().Emit(evt);
    };

    eventsNs["emitDialogueStart"] = [](const std::string& dialogueID, ecs::Entity speaker) {
        events::DialogueStartEvent evt;
        evt.dialogueID = dialogueID;
        evt.speaker = speaker;
        events::EventBus::Instance().Emit(evt);
    };

    eventsNs["emitSceneChange"] = [](const std::string& sceneName, sol::optional<glm::vec3> spawnPos) {
        events::SceneChangeEvent evt;
        evt.sceneName = sceneName;
        evt.spawnPosition = spawnPos.value_or(glm::vec3(0.0f));
        events::EventBus::Instance().Queue(evt);
    };
}

} // namespace scripting
