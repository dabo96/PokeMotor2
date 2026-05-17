#pragma once
#include "Animation.h"
#include <glm/glm.hpp>
#include <vector>
#include <unordered_map>
#include <string>

struct aiNode;

namespace anim {

static constexpr int MAX_BONES = 128;

// Node in the skeleton hierarchy (mirrors aiNode tree)
struct SkeletonNode {
    std::string name;
    glm::mat4 transform{1.0f};
    std::vector<SkeletonNode> children;
};

class Animator {
public:
    Animator() = default;

    // Setup from model data
    void SetSkeleton(const SkeletonNode& root) { mRootNode = root; }
    void SetBoneInfoMap(const std::unordered_map<std::string, BoneInfo>& map) { mBoneInfoMap = map; }
    void SetBoneCount(int count) { mBoneCount = count; }
    void AddClip(const AnimationClip& clip) { mClips.push_back(clip); }

    // Playback
    void PlayClip(int index, bool loop = true);
    void CrossfadeTo(int index, float duration, bool loop = true);
    void Stop();
    void Update(float deltaTime);

    // State
    bool IsPlaying() const { return mPlaying; }
    bool IsBlending() const { return mBlending; }
    int GetCurrentClip() const { return mCurrentClip; }
    int GetClipCount() const { return static_cast<int>(mClips.size()); }
    const std::string& GetClipName(int index) const { return mClips[index].name; }
    float GetCurrentTime() const { return mCurrentTime; }

    // Frame events — fired events are buffered here each Update, cleared next Update
    void AddFrameEvent(int clipIndex, float time, const std::string& name);
    const std::vector<std::string>& GetFiredEvents() const { return mFiredEvents; }

    // Result: array of bone transforms to upload to shader
    const std::vector<glm::mat4>& GetFinalBoneMatrices() const { return mFinalBoneMatrices; }
    bool HasBones() const { return mBoneCount > 0; }

private:
    void CalculateBoneTransform(const SkeletonNode& node, const glm::mat4& parentTransform,
                                int clipIndex, float animTime);

    // Interpolation helpers
    glm::vec3 InterpolatePosition(const BoneAnimation& ba, float animTime);
    glm::quat InterpolateRotation(const BoneAnimation& ba, float animTime);
    glm::vec3 InterpolateScale(const BoneAnimation& ba, float animTime);

    void CheckFrameEvents(int clipIndex, float prevTime, float currTime);

    SkeletonNode mRootNode;
    std::unordered_map<std::string, BoneInfo> mBoneInfoMap;
    std::vector<AnimationClip> mClips;
    std::vector<glm::mat4> mFinalBoneMatrices;

    int mBoneCount = 0;
    int mCurrentClip = -1;
    float mCurrentTime = 0.0f;
    bool mPlaying = false;
    bool mLoop = true;

    // Crossfade blending
    bool mBlending = false;
    int mBlendFromClip = -1;
    float mBlendFromTime = 0.0f;
    bool mBlendFromLoop = true;
    float mBlendWeight = 0.0f;
    float mBlendDuration = 0.3f;
    std::vector<glm::mat4> mBlendFromMatrices;

    // Frame events buffer
    std::vector<std::string> mFiredEvents;
};

} // namespace anim
