#pragma once

namespace scene {

enum class TransitionType { Fade = 0, Wipe = 1, Slide = 2 };

struct TransitionConfig {
    TransitionType type = TransitionType::Fade;
    float duration = 0.5f;
};

} // namespace scene
