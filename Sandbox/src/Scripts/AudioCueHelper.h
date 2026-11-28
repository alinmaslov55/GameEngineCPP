#ifndef SANDBOX_AUDIO_CUE_HELPER_H
#define SANDBOX_AUDIO_CUE_HELPER_H

#include <Engine/Audio/AudioClip.h>
#include <Engine/Audio/AudioManager.h>
#include <Engine/Core/ResourceManager.h>
#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>

namespace Sandbox {

namespace detail {
inline std::unordered_map<std::string, std::shared_ptr<Engine::AudioClip>>& AudioClipCache() {
    static std::unordered_map<std::string, std::shared_ptr<Engine::AudioClip>> cache;
    return cache;
}
} // namespace detail

/// @brief Returns a cached AudioClip handle for assetRelPath, loading via ResourceManager at most once.
[[nodiscard]] inline std::shared_ptr<Engine::AudioClip> GetCachedAudioClip(const char* assetRelPath) {
    if (!assetRelPath || assetRelPath[0] == '\0') {
        return nullptr;
    }
    auto& cache = detail::AudioClipCache();
    auto it = cache.find(assetRelPath);
    if (it != cache.end()) {
        return it->second;
    }
    auto clip = Engine::ResourceManager::Load<Engine::AudioClip>(assetRelPath);
    if (clip) {
        cache.emplace(assetRelPath, clip);
    }
    return clip;
}

inline void ClearAudioCueCache() noexcept {
    detail::AudioClipCache().clear();
}

[[nodiscard]] inline size_t GetCachedAudioClipCount() noexcept {
    return detail::AudioClipCache().size();
}

/// @brief Plays a one-shot audio cue by relative asset path using cached clip handles.
inline void PlaySfxCue(const char* assetRelPath, const Engine::SoundPlayParams& params = {}) {
    if (!assetRelPath || !Engine::AudioManager::IsInitialized()) {
        return;
    }
    if (auto clip = GetCachedAudioClip(assetRelPath)) {
        Engine::AudioManager::PlayOneShot(clip, params);
    }
}

/// @brief Plays a spatialized 2.5D XZ one-shot audio cue at worldPos using cached clip handles.
inline void PlaySpatialSfx(const char* assetRelPath,
                           const glm::vec3& worldPos,
                           float volume = 1.0f,
                           float minDistance = 3.0f,
                           float maxDistance = 24.0f) {
    Engine::SoundPlayParams params;
    params.Bus = Engine::AudioBus::SFX;
    params.Volume = volume;
    params.SpatializedXZ = true;
    params.WorldPos = worldPos;
    params.MinDistance = minDistance;
    params.MaxDistance = maxDistance;
    PlaySfxCue(assetRelPath, params);
}

} // namespace Sandbox

#endif // SANDBOX_AUDIO_CUE_HELPER_H
