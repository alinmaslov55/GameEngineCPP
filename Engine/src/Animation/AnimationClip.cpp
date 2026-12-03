#include "Engine/Animation/AnimationClip.h"
#include <algorithm>
#include <cstddef>
#include <utility>

namespace Engine {

AnimationClip::AnimationClip(const std::string& clipName, float duration, bool isLooping)
    : name(clipName), frameDuration(duration), loop(isLooping) {
}

void AnimationClip::AddFrame(const std::shared_ptr<SubTexture2D>& frame, float customDuration) {
    frames.push_back(frame);
    AnimationFrame af;
    af.SubTex = frame;
    af.DurationSeconds = (customDuration > 0.0f) ? customDuration : frameDuration;
    Frames.push_back(std::move(af));
}

void AnimationClip::AddFrame(const AnimationFrame& frame) {
    frames.push_back(frame.SubTex);
    Frames.push_back(frame);
}

void AnimationClip::AddEvent(const AnimationEvent& ev) {
    Events.push_back(ev);
}

void AnimationClip::AddEvent(uint32_t frameIndex, std::string_view eventID, const glm::vec2& socketOffset) {
    AnimationEvent ev;
    ev.FrameIndex = frameIndex;
    ev.EventID = std::string(eventID);
    ev.SocketOffset = socketOffset;
    Events.push_back(std::move(ev));
}

const std::vector<AnimationEvent>& AnimationClip::GetEvents() const noexcept {
    return Events;
}

std::vector<AnimationEvent>& AnimationClip::GetEventsMutable() noexcept {
    return Events;
}

bool AnimationClip::RemoveEvent(size_t index) {
    if (index < Events.size()) {
        Events.erase(Events.begin() + static_cast<ptrdiff_t>(index));
        return true;
    }
    return false;
}

void AnimationClip::ClearEvents() noexcept {
    Events.clear();
}

void AnimationClip::SetUniformFrameDuration(float durationSeconds) noexcept {
    frameDuration = std::max(0.001f, durationSeconds);
    for (auto& f : Frames) {
        f.DurationSeconds = frameDuration;
    }
}

size_t AnimationClip::GetFrameCount() const noexcept {
    return !Frames.empty() ? Frames.size() : frames.size();
}

float AnimationClip::GetTotalDuration() const noexcept {
    float total = 0.0f;
    if (!Frames.empty()) {
        for (const auto& f : Frames) {
            total += f.DurationSeconds;
        }
    } else {
        total = static_cast<float>(frames.size()) * frameDuration;
    }
    return total;
}

} // namespace Engine
