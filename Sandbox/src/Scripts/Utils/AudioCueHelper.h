#ifndef SANDBOX_AUDIO_CUE_HELPER_H
#define SANDBOX_AUDIO_CUE_HELPER_H

#include <Engine/Audio/AudioManager.h>
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>

namespace Engine {
class AudioClip;
} // namespace Engine

namespace Sandbox {

enum class UIFoleyCue : uint8_t {
    FocusChanged = 0,
    Confirm,
    Cancel,
    Blocked
};

/// @brief Returns a cached AudioClip handle for assetRelPath, loading via ResourceManager at most once.
[[nodiscard]] std::shared_ptr<Engine::AudioClip> GetCachedAudioClip(const char* assetRelPath);

void ClearAudioCueCache() noexcept;

[[nodiscard]] size_t GetCachedAudioClipCount() noexcept;

/// @brief Plays a one-shot audio cue by relative asset path using cached clip handles.
void PlaySfxCue(const char* assetRelPath, const Engine::SoundPlayParams& params = {});

/// @brief Plays a spatialized 2.5D XZ one-shot audio cue at worldPos using cached clip handles.
void PlaySpatialSfx(const char* assetRelPath,
                    const glm::vec3& worldPos,
                    float volume = 1.0f,
                    float minDistance = 3.0f,
                    float maxDistance = 24.0f);

/// @brief Plays a UI feedback cue on AudioBus::UI with priority 255 (disk override or cached procedural WAV).
void PlayUICue(UIFoleyCue cue);

/// @brief Connects Engine::UIButtonComponent focus/confirm/blocked hooks to Sandbox::PlayUICue.
void RegisterUIButtonSounds();

[[nodiscard]] uint32_t GetUIFoleyPlayCountForTesting() noexcept;
[[nodiscard]] UIFoleyCue GetLastUIFoleyCueForTesting() noexcept;
void ResetUIFoleyMetricsForTesting() noexcept;

} // namespace Sandbox

#endif // SANDBOX_AUDIO_CUE_HELPER_H
