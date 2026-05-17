#include "LuaBindings_Input.h"
#include "InputSystem.h"
#include <glm/glm.hpp>

namespace scripting {

void RegisterInputBindings(sol::state& lua)
{
    // -------------------------------------------------------------------------
    // InputAction enum
    // -------------------------------------------------------------------------
    lua.new_enum("Action",
        "MoveForward",    static_cast<int>(InputAction::MoveForward),
        "MoveBackward",   static_cast<int>(InputAction::MoveBackward),
        "MoveLeft",       static_cast<int>(InputAction::MoveLeft),
        "MoveRight",      static_cast<int>(InputAction::MoveRight),
        "MoveUp",         static_cast<int>(InputAction::MoveUp),
        "MoveDown",       static_cast<int>(InputAction::MoveDown),
        "Run",            static_cast<int>(InputAction::Run),
        "Jump",           static_cast<int>(InputAction::Jump),
        "Interact",       static_cast<int>(InputAction::Interact),
        "Confirm",        static_cast<int>(InputAction::Confirm),
        "Cancel",         static_cast<int>(InputAction::Cancel),
        "Pause",          static_cast<int>(InputAction::Pause),
        "ToggleDebug",    static_cast<int>(InputAction::ToggleDebug),
        "CameraZoomIn",   static_cast<int>(InputAction::CameraZoomIn),
        "CameraZoomOut",  static_cast<int>(InputAction::CameraZoomOut)
    );

    // -------------------------------------------------------------------------
    // GamepadAxis enum
    // -------------------------------------------------------------------------
    lua.new_enum("GamepadAxis",
        "LeftX",         static_cast<int>(GamepadAxis::LeftX),
        "LeftY",         static_cast<int>(GamepadAxis::LeftY),
        "RightX",        static_cast<int>(GamepadAxis::RightX),
        "RightY",        static_cast<int>(GamepadAxis::RightY),
        "LeftTrigger",   static_cast<int>(GamepadAxis::LeftTrigger),
        "RightTrigger",  static_cast<int>(GamepadAxis::RightTrigger)
    );

    // -------------------------------------------------------------------------
    // GamepadButton enum (maps to SDL_GAMEPAD_BUTTON_*)
    // -------------------------------------------------------------------------
    lua.new_enum("GamepadButton",
        "South",          SDL_GAMEPAD_BUTTON_SOUTH,
        "East",           SDL_GAMEPAD_BUTTON_EAST,
        "West",           SDL_GAMEPAD_BUTTON_WEST,
        "North",          SDL_GAMEPAD_BUTTON_NORTH,
        "Back",           SDL_GAMEPAD_BUTTON_BACK,
        "Guide",          SDL_GAMEPAD_BUTTON_GUIDE,
        "Start",          SDL_GAMEPAD_BUTTON_START,
        "LeftStick",      SDL_GAMEPAD_BUTTON_LEFT_STICK,
        "RightStick",     SDL_GAMEPAD_BUTTON_RIGHT_STICK,
        "LeftShoulder",   SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
        "RightShoulder",  SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
        "DPadUp",         SDL_GAMEPAD_BUTTON_DPAD_UP,
        "DPadDown",       SDL_GAMEPAD_BUTTON_DPAD_DOWN,
        "DPadLeft",       SDL_GAMEPAD_BUTTON_DPAD_LEFT,
        "DPadRight",      SDL_GAMEPAD_BUTTON_DPAD_RIGHT
    );

    // -------------------------------------------------------------------------
    // Input namespace (singleton wrapper)
    // -------------------------------------------------------------------------
    auto inputNs = lua.create_named_table("Input");

    // Action queries
    inputNs["isPressed"] = [](int action) -> bool {
        return InputSystem::Instance().IsPressed(static_cast<InputAction>(action));
    };

    inputNs["isHeld"] = [](int action) -> bool {
        return InputSystem::Instance().IsHeld(static_cast<InputAction>(action));
    };

    inputNs["isReleased"] = [](int action) -> bool {
        return InputSystem::Instance().IsReleased(static_cast<InputAction>(action));
    };

    // Mouse
    inputNs["getMouseDelta"] = []() -> glm::vec2 {
        return InputSystem::Instance().GetMouseDelta();
    };

    inputNs["getMousePosition"] = []() -> glm::vec2 {
        return InputSystem::Instance().GetMousePosition();
    };

    inputNs["getScrollDelta"] = []() -> float {
        return InputSystem::Instance().GetScrollDelta();
    };

    inputNs["isMouseButtonHeld"] = [](int button) -> bool {
        return InputSystem::Instance().IsMouseButtonHeld(button);
    };

    inputNs["isMouseButtonPressed"] = [](int button) -> bool {
        return InputSystem::Instance().IsMouseButtonPressed(button);
    };

    inputNs["isUIMode"] = []() -> bool {
        return InputSystem::Instance().IsUIMode();
    };

    // Gamepad
    inputNs["isGamepadConnected"] = []() -> bool {
        return InputSystem::Instance().IsGamepadConnected();
    };

    inputNs["getGamepadName"] = []() -> std::string {
        return InputSystem::Instance().GetGamepadName();
    };

    inputNs["getAxis"] = [](int axis) -> float {
        return InputSystem::Instance().GetAxis(static_cast<GamepadAxis>(axis));
    };

    inputNs["getLeftStick"] = []() -> glm::vec2 {
        return InputSystem::Instance().GetLeftStick();
    };

    inputNs["getRightStick"] = []() -> glm::vec2 {
        return InputSystem::Instance().GetRightStick();
    };

    inputNs["isGamepadButtonHeld"] = [](int button) -> bool {
        return InputSystem::Instance().IsGamepadButtonHeld(button);
    };

    inputNs["isGamepadButtonPressed"] = [](int button) -> bool {
        return InputSystem::Instance().IsGamepadButtonPressed(button);
    };

    inputNs["isGamepadButtonReleased"] = [](int button) -> bool {
        return InputSystem::Instance().IsGamepadButtonReleased(button);
    };

    inputNs["rumble"] = [](float lowFreq, float highFreq, int durationMs) {
        InputSystem::Instance().Rumble(lowFreq, highFreq, static_cast<uint32_t>(durationMs));
    };

    inputNs["setDeadzone"] = [](float deadzone) {
        InputSystem::Instance().SetDeadzone(deadzone);
    };

    inputNs["getDeadzone"] = []() -> float {
        return InputSystem::Instance().GetDeadzone();
    };

    // Rebinding
    inputNs["bindGamepadButton"] = [](int button, int action) {
        InputSystem::Instance().BindGamepadButton(button, static_cast<InputAction>(action));
    };
}

} // namespace scripting
