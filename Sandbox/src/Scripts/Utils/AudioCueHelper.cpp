#include "Scripts/Utils/AudioCueHelper.h"

#include <Engine/Audio/AudioClip.h>
#include <Engine/Core/Assets/ResourceManager.h>

#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Sandbox {

namespace {

struct TransparentStringHash {
    using is_transparent = void;
    [[nodiscard]] size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
};

using AudioClipMap = std::unordered_map<std::string, std::shared_ptr<Engine::AudioClip>, TransparentStringHash, std::equal_to<>>;

AudioClipMap& AudioClipCache() {
    static AudioClipMap cache;
    return cache;
}

} // namespace

std::shared_ptr<Engine::AudioClip> GetCachedAudioClip(const char* assetRelPath) {
    if (!assetRelPath || assetRelPath[0] == '\0') {
        return nullptr;
    }
    const std::string_view key(assetRelPath);
    auto& cache = AudioClipCache();
    auto it = cache.find(key);
    if (it != cache.end()) {
        return it->second;
    }
    auto clip = Engine::ResourceManager::Load<Engine::AudioClip>(assetRelPath);
    if (clip) {
        cache.emplace(std::string(key), clip);
    }
    return clip;
}

void ClearAudioCueCache() noexcept {
    AudioClipCache().clear();
}

size_t GetCachedAudioClipCount() noexcept {
    return AudioClipCache().size();
}

void PlaySfxCue(const char* assetRelPath, const Engine::SoundPlayParams& params) {
    if (!assetRelPath || !Engine::AudioManager::IsInitialized()) {
        return;
    }
    if (auto clip = GetCachedAudioClip(assetRelPath)) {
        Engine::AudioManager::PlayOneShot(clip, params);
    }
}

void PlaySpatialSfx(const char* assetRelPath,
                    const glm::vec3& worldPos,
                    float volume,
                    float minDistance,
                    float maxDistance) {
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
