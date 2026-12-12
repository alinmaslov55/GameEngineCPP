#include "Engine/Animation/AnimationClip.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <cstddef>
#include <utility>

namespace Engine {

AnimationClip::AnimationClip(const std::string& clipName, float duration, bool isLooping)
    : name(clipName), frameDuration(duration), loop(isLooping) {
    ENGINE_CORE_DEBUG("AnimationClip: Created '{}' (frameDuration={:.4f}s, loop={})", name, frameDuration, loop);
}

void AnimationClip::AddFrame(const std::shared_ptr<SubTexture2D>& frame, float customDuration) {
    if (!frame) {
        ENGINE_CORE_WARN("AnimationClip '{}': Adding null SubTexture2D frame", name);
    }
    frames.push_back(frame);
    AnimationFrame af;
    af.SubTex = frame;
    af.DurationSeconds = (customDuration > 0.0f) ? customDuration : frameDuration;
    ENGINE_CORE_TRACE("AnimationClip '{}': Added frame #{} (duration={:.4f}s)", name, Frames.size(), af.DurationSeconds);
    Frames.push_back(std::move(af));
}

void AnimationClip::AddFrame(const AnimationFrame& frame) {
    if (!frame.SubTex) {
        ENGINE_CORE_WARN("AnimationClip '{}': Adding AnimationFrame with null SubTexture2D", name);
    }
    frames.push_back(frame.SubTex);
    Frames.push_back(frame);
    ENGINE_CORE_TRACE("AnimationClip '{}': Added AnimationFrame #{} (duration={:.4f}s)", name, Frames.size() - 1, frame.DurationSeconds);
}

void AnimationClip::AddEvent(const AnimationEvent& ev) {
    if (ev.EventID.empty()) {
        ENGINE_CORE_WARN("AnimationClip '{}': Adding event with empty EventID at frame {}", name, ev.FrameIndex);
    }
    Events.push_back(ev);
    ENGINE_CORE_DEBUG("AnimationClip '{}': Added event '{}' at frame {}", name, ev.EventID, ev.FrameIndex);
}

void AnimationClip::AddEvent(uint32_t frameIndex, std::string_view eventID, const glm::vec2& socketOffset) {
    if (eventID.empty()) {
        ENGINE_CORE_WARN("AnimationClip '{}': Adding event with empty EventID at frame {}", name, frameIndex);
    }
    AnimationEvent ev;
    ev.FrameIndex = frameIndex;
    ev.EventID = std::string(eventID);
    ev.SocketOffset = socketOffset;
    Events.push_back(std::move(ev));
    ENGINE_CORE_DEBUG("AnimationClip '{}': Added event '{}' at frame {} (socketOffset=({:.2f}, {:.2f}))",
                      name, eventID, frameIndex, socketOffset.x, socketOffset.y);
}

const std::vector<AnimationEvent>& AnimationClip::GetEvents() const noexcept {
    return Events;
}

std::vector<AnimationEvent>& AnimationClip::GetEventsMutable() noexcept {
    return Events;
}

bool AnimationClip::RemoveEvent(size_t index) {
    ENGINE_CORE_TRACE_FUNC();
    if (index < Events.size()) {
        ENGINE_CORE_DEBUG("AnimationClip '{}': Removed event '{}' at index {}", name, Events[index].EventID, index);
        Events.erase(Events.begin() + static_cast<ptrdiff_t>(index));
        return true;
    }
    ENGINE_CORE_WARN("AnimationClip '{}': RemoveEvent index {} out of bounds (count={})", name, index, Events.size());
    return false;
}

void AnimationClip::ClearEvents() noexcept {
    if (!Events.empty()) {
        ENGINE_CORE_DEBUG("AnimationClip '{}': Clearing {} animation events", name, Events.size());
    }
    Events.clear();
}

void AnimationClip::SetUniformFrameDuration(float durationSeconds) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (durationSeconds < 0.001f) {
        ENGINE_CORE_WARN("AnimationClip '{}': Clamped uniform frame duration {:.4f}s -> 0.0010s", name, durationSeconds);
    }
    frameDuration = std::max(0.001f, durationSeconds);
    for (auto& f : Frames) {
        f.DurationSeconds = frameDuration;
    }
    ENGINE_CORE_DEBUG("AnimationClip '{}': Set uniform frame duration to {:.4f}s across {} frames",
                      name, frameDuration, Frames.size());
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
