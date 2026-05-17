#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <vector>
#include <unordered_map>

namespace anim {

struct KeyPosition {
    glm::vec3 position;
    float timeStamp;
};

struct KeyRotation {
    glm::quat orientation;
    float timeStamp;
};

struct KeyScale {
    glm::vec3 scale;
    float timeStamp;
};

struct BoneAnimation {
    std::string boneName;
    std::vector<KeyPosition> positions;
    std::vector<KeyRotation> rotations;
    std::vector<KeyScale> scales;
};

struct FrameEvent {
    float time;          // in animation ticks
    std::string name;    // event identifier
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    float ticksPerSecond = 25.0f;
    std::vector<BoneAnimation> channels;
    std::vector<FrameEvent> events;
};

struct BoneInfo {
    int id = -1;              // index into finalBoneMatrices
    glm::mat4 offset{1.0f};  // bone-space transform (inverse bind pose)
};

} // namespace anim
