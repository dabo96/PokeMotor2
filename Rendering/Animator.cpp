#include "Animator.h"
#include <algorithm>
#include <cmath>

namespace anim {

void Animator::PlayClip(int index, bool loop) {
    if (index < 0 || index >= static_cast<int>(mClips.size())) return;
    mCurrentClip = index;
    mCurrentTime = 0.0f;
    mPlaying = true;
    mLoop = loop;
    mBlending = false;
    mFinalBoneMatrices.resize(mBoneCount, glm::mat4(1.0f));
}

void Animator::CrossfadeTo(int index, float duration, bool loop) {
    if (index < 0 || index >= static_cast<int>(mClips.size())) return;
    if (!mPlaying || mCurrentClip < 0) {
        PlayClip(index, loop);
        return;
    }
    if (index == mCurrentClip && !mBlending) return;

    // Save current clip as "blend from"
    mBlendFromClip = mCurrentClip;
    mBlendFromTime = mCurrentTime;
    mBlendFromLoop = mLoop;
    mBlendFromMatrices = mFinalBoneMatrices;

    // Start new clip
    mCurrentClip = index;
    mCurrentTime = 0.0f;
    mLoop = loop;
    mBlendWeight = 0.0f;
    mBlendDuration = std::max(duration, 0.01f);
    mBlending = true;
}

void Animator::Stop() {
    mPlaying = false;
    mBlending = false;
}

void Animator::Update(float deltaTime) {
    if (!mPlaying || mCurrentClip < 0) return;

    mFiredEvents.clear();

    if (static_cast<int>(mFinalBoneMatrices.size()) != mBoneCount)
        mFinalBoneMatrices.resize(mBoneCount, glm::mat4(1.0f));

    // Advance "blend from" clip if crossfading
    if (mBlending && mBlendFromClip >= 0) {
        auto& fromClip = mClips[mBlendFromClip];
        float fromTps = fromClip.ticksPerSecond > 0.0f ? fromClip.ticksPerSecond : 25.0f;
        mBlendFromTime += deltaTime * fromTps;
        if (mBlendFromTime >= fromClip.duration) {
            if (mBlendFromLoop)
                mBlendFromTime = std::fmod(mBlendFromTime, fromClip.duration);
            else
                mBlendFromTime = fromClip.duration;
        }
        // Calculate "from" matrices
        mBlendFromMatrices.resize(mBoneCount, glm::mat4(1.0f));
        CalculateBoneTransform(mRootNode, glm::mat4(1.0f), mBlendFromClip, mBlendFromTime);
        mBlendFromMatrices = mFinalBoneMatrices;
    }

    // Advance current clip
    auto& clip = mClips[mCurrentClip];
    float tps = clip.ticksPerSecond > 0.0f ? clip.ticksPerSecond : 25.0f;
    float prevTime = mCurrentTime;
    mCurrentTime += deltaTime * tps;

    if (mCurrentTime >= clip.duration) {
        if (mLoop) {
            mCurrentTime = std::fmod(mCurrentTime, clip.duration);
        } else {
            mCurrentTime = clip.duration;
            mPlaying = false;
        }
    }

    // Check frame events on current clip
    CheckFrameEvents(mCurrentClip, prevTime, mCurrentTime);

    // Calculate current clip matrices
    CalculateBoneTransform(mRootNode, glm::mat4(1.0f), mCurrentClip, mCurrentTime);

    // Blend if crossfading
    if (mBlending) {
        mBlendWeight += deltaTime / mBlendDuration;
        if (mBlendWeight >= 1.0f) {
            mBlendWeight = 1.0f;
            mBlending = false;
        } else {
            // Lerp each bone matrix column-by-column
            for (int i = 0; i < mBoneCount; ++i) {
                for (int c = 0; c < 4; ++c)
                    mFinalBoneMatrices[i][c] = glm::mix(
                        mBlendFromMatrices[i][c], mFinalBoneMatrices[i][c], mBlendWeight);
            }
        }
    }
}

void Animator::CalculateBoneTransform(const SkeletonNode& node, const glm::mat4& parentTransform,
                                       int clipIndex, float animTime) {
    glm::mat4 nodeTransform = node.transform;

    if (clipIndex >= 0 && clipIndex < static_cast<int>(mClips.size())) {
        auto& clip = mClips[clipIndex];
        for (auto& channel : clip.channels) {
            if (channel.boneName == node.name) {
                glm::vec3 pos = InterpolatePosition(channel, animTime);
                glm::quat rot = InterpolateRotation(channel, animTime);
                glm::vec3 scl = InterpolateScale(channel, animTime);

                glm::mat4 translation = glm::translate(glm::mat4(1.0f), pos);
                glm::mat4 rotation = glm::mat4_cast(rot);
                glm::mat4 scale = glm::scale(glm::mat4(1.0f), scl);

                nodeTransform = translation * rotation * scale;
                break;
            }
        }
    }

    glm::mat4 globalTransform = parentTransform * nodeTransform;

    auto it = mBoneInfoMap.find(node.name);
    if (it != mBoneInfoMap.end()) {
        int boneIndex = it->second.id;
        if (boneIndex >= 0 && boneIndex < mBoneCount)
            mFinalBoneMatrices[boneIndex] = globalTransform * it->second.offset;
    }

    for (auto& child : node.children)
        CalculateBoneTransform(child, globalTransform, clipIndex, animTime);
}

void Animator::AddFrameEvent(int clipIndex, float time, const std::string& name) {
    if (clipIndex < 0 || clipIndex >= static_cast<int>(mClips.size())) return;
    mClips[clipIndex].events.push_back({time, name});
}

void Animator::CheckFrameEvents(int clipIndex, float prevTime, float currTime) {
    if (clipIndex < 0 || clipIndex >= static_cast<int>(mClips.size())) return;
    for (auto& evt : mClips[clipIndex].events) {
        bool crossed = (prevTime <= evt.time && currTime > evt.time) ||
                       (currTime < prevTime && (prevTime <= evt.time || currTime > evt.time));
        if (crossed)
            mFiredEvents.push_back(evt.name);
    }
}

// --- Interpolation helpers (unchanged) ---

glm::vec3 Animator::InterpolatePosition(const BoneAnimation& ba, float animTime) {
    if (ba.positions.empty()) return glm::vec3(0.0f);
    if (ba.positions.size() == 1) return ba.positions[0].position;

    int idx = 0;
    for (int i = 0; i < static_cast<int>(ba.positions.size()) - 1; i++) {
        if (animTime < ba.positions[i + 1].timeStamp) { idx = i; break; }
        idx = i;
    }
    int next = idx + 1;
    if (next >= static_cast<int>(ba.positions.size())) return ba.positions.back().position;

    float dt = ba.positions[next].timeStamp - ba.positions[idx].timeStamp;
    float factor = (dt > 0.0f) ? glm::clamp((animTime - ba.positions[idx].timeStamp) / dt, 0.0f, 1.0f) : 0.0f;
    return glm::mix(ba.positions[idx].position, ba.positions[next].position, factor);
}

glm::quat Animator::InterpolateRotation(const BoneAnimation& ba, float animTime) {
    if (ba.rotations.empty()) return glm::quat(1, 0, 0, 0);
    if (ba.rotations.size() == 1) return ba.rotations[0].orientation;

    int idx = 0;
    for (int i = 0; i < static_cast<int>(ba.rotations.size()) - 1; i++) {
        if (animTime < ba.rotations[i + 1].timeStamp) { idx = i; break; }
        idx = i;
    }
    int next = idx + 1;
    if (next >= static_cast<int>(ba.rotations.size())) return ba.rotations.back().orientation;

    float dt = ba.rotations[next].timeStamp - ba.rotations[idx].timeStamp;
    float factor = (dt > 0.0f) ? glm::clamp((animTime - ba.rotations[idx].timeStamp) / dt, 0.0f, 1.0f) : 0.0f;
    return glm::slerp(ba.rotations[idx].orientation, ba.rotations[next].orientation, factor);
}

glm::vec3 Animator::InterpolateScale(const BoneAnimation& ba, float animTime) {
    if (ba.scales.empty()) return glm::vec3(1.0f);
    if (ba.scales.size() == 1) return ba.scales[0].scale;

    int idx = 0;
    for (int i = 0; i < static_cast<int>(ba.scales.size()) - 1; i++) {
        if (animTime < ba.scales[i + 1].timeStamp) { idx = i; break; }
        idx = i;
    }
    int next = idx + 1;
    if (next >= static_cast<int>(ba.scales.size())) return ba.scales.back().scale;

    float dt = ba.scales[next].timeStamp - ba.scales[idx].timeStamp;
    float factor = (dt > 0.0f) ? glm::clamp((animTime - ba.scales[idx].timeStamp) / dt, 0.0f, 1.0f) : 0.0f;
    return glm::mix(ba.scales[idx].scale, ba.scales[next].scale, factor);
}

} // namespace anim
