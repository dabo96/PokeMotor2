#include "LuaBindings_Tween.h"
#include "../TweenManager.h"

namespace scripting {

void RegisterTweenBindings(sol::state& lua) {
    auto tweenTable = lua.create_named_table("Tween");

    // Tween.create(from, to, duration, easingName, onUpdate, [onComplete]) → id
    tweenTable.set_function("create",
        [](float from, float to, float duration, const std::string& easingName,
           sol::function onUpdate, sol::optional<sol::function> onComplete) -> uint32_t {

        auto easeFn = easing::FromName(easingName);

        // Wrap Lua functions in std::function for C++ callbacks
        std::function<void(float)> updateCb = [onUpdate](float value) {
            auto result = onUpdate(value);
            (void)result;
        };

        std::function<void()> completeCb = nullptr;
        if (onComplete.has_value()) {
            sol::function fn = onComplete.value();
            completeCb = [fn]() {
                auto result = fn();
                (void)result;
            };
        }

        return TweenManager::Instance().Create(from, to, duration, easeFn,
            std::move(updateCb), std::move(completeCb));
    });

    // Tween.cancel(id)
    tweenTable.set_function("cancel", [](uint32_t id) {
        TweenManager::Instance().Cancel(id);
    });

    // Tween.cancelAll()
    tweenTable.set_function("cancelAll", []() {
        TweenManager::Instance().CancelAll();
    });

    // Tween.isActive(id) → bool
    tweenTable.set_function("isActive", [](uint32_t id) -> bool {
        return TweenManager::Instance().IsActive(id);
    });
}

} // namespace scripting
