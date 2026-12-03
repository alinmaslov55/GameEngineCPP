#ifndef ANIMATION_ANIMATIONCLIP_H
#define ANIMATION_ANIMATIONCLIP_H

#include "Engine/Renderer/Textures/SubTexture2D.h"
#include <glm/vec2.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <memory>
#include <string>
#include <string_view>

namespace Engine {

struct AnimationEvent {
    uint32_t FrameIndex = 0;
    std::string EventID;            // e.g., "HitboxActive", "HitboxEnd", "Footstep", "ChopImpact", "Slam"
    glm::vec2 SocketOffset{ 0.0f }; // Local spawn offset (meters) relative to sprite root/pivot
};

struct AnimationFrame {
    std::shared_ptr<SubTexture2D> SubTex = nullptr;
    float DurationSeconds = 0.0833f; // Supports variable hold frames
};

enum class DirectionalScheme : uint8_t {
    Omni_1Way = 0,      // Death disintegration, Wisps
    FrontBack_2Way = 1, // Wendigo ("Front", "Back" + auto FlipX for East/West)
    Cardinal_4Way = 2   // Hero & Jiangshi ("Down", "Side" + auto FlipX, "Up", "Diag")
};

enum class FacingDirection : uint8_t {
    None = 0,
    Down = 1,
    Side = 2,
    Up = 3,
    Diag = 4,
    Front = Down,
    Back = Up
};

struct AnimationClip {
    std::string name;
    std::vector<AnimationFrame> Frames;
    /// @deprecated Prefer Frames; retained only for legacy compatibility.
    std::vector<std::shared_ptr<SubTexture2D>> frames;
    float frameDuration = 0.1f; // Default time per frame in seconds
    bool loop = true;

    // Events associated with this clip
    std::vector<AnimationEvent> Events;

    AnimationClip(const std::string& clipName, float duration, bool isLooping = true);

    void AddFrame(const std::shared_ptr<SubTexture2D>& frame, float customDuration = -1.0f);
    void AddFrame(const AnimationFrame& frame);

    void AddEvent(const AnimationEvent& ev);
    void AddEvent(uint32_t frameIndex, std::string_view eventID, const glm::vec2& socketOffset = { 0.0f, 0.0f });

    [[nodiscard]] const std::vector<AnimationEvent>& GetEvents() const noexcept;
    [[nodiscard]] std::vector<AnimationEvent>& GetEventsMutable() noexcept;

    bool RemoveEvent(size_t index);
    void ClearEvents() noexcept;

    void SetUniformFrameDuration(float durationSeconds) noexcept;

    [[nodiscard]] size_t GetFrameCount() const noexcept;
    [[nodiscard]] float GetTotalDuration() const noexcept;
};

} // namespace Engine

#endif // ANIMATION_ANIMATIONCLIP_H
