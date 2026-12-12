#include "Scripts/Utils/AudioCueHelper.h"

#include <Engine/Audio/AudioClip.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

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

uint32_t& UIFoleyPlayCountStorage() noexcept {
    static uint32_t count = 0;
    return count;
}

UIFoleyCue& LastUIFoleyCueStorage() noexcept {
    static UIFoleyCue lastCue = UIFoleyCue::FocusChanged;
    return lastCue;
}

struct UIFoleySpec {
    const char* CacheKey;
    const char* OverrideRelPath;
    float FreqStartHz;
    float FreqEndHz;
    float DurationSec;
    float Volume;
};

constexpr std::array<UIFoleySpec, 4> kUIFoleySpecs = {{
    { "__ui_foley_focus",   "assets/audio/sfx_ui_focus.wav",   640.0f, 820.0f, 0.035f, 0.35f },
    { "__ui_foley_confirm", "assets/audio/sfx_ui_confirm.wav", 523.0f, 784.0f, 0.075f, 0.55f },
    { "__ui_foley_cancel",  "assets/audio/sfx_ui_cancel.wav",  480.0f, 300.0f, 0.065f, 0.48f },
    { "__ui_foley_blocked", "assets/audio/sfx_ui_blocked.wav", 190.0f, 130.0f, 0.085f, 0.50f },
}};

[[nodiscard]] std::vector<uint8_t> SynthesizeSweepWavPCM16(float freqStartHz,
                                                           float freqEndHz,
                                                           float durationSec,
                                                           float amplitude = 0.50f) {
    constexpr uint32_t kSampleRate = 44100u;
    constexpr uint16_t kChannels = 1u;
    constexpr uint16_t kBitsPerSample = 16u;
    constexpr uint16_t kBlockAlign = kChannels * (kBitsPerSample / 8u);
    constexpr uint32_t kByteRate = kSampleRate * kBlockAlign;
    constexpr float kTwoPi = 6.28318530717958647692f;

    const uint32_t numFrames = std::max(1u, static_cast<uint32_t>(std::lround(durationSec * static_cast<float>(kSampleRate))));
    const uint32_t dataSize = numFrames * kBlockAlign;
    const uint32_t riffChunkSize = 36u + dataSize;

    std::vector<uint8_t> wav(44u + dataSize, 0u);
    auto writeU16 = [&](size_t off, uint16_t v) {
        wav[off + 0] = static_cast<uint8_t>(v & 0xFFu);
        wav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    };
    auto writeU32 = [&](size_t off, uint32_t v) {
        wav[off + 0] = static_cast<uint8_t>(v & 0xFFu);
        wav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        wav[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
        wav[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    };

    std::memcpy(wav.data() + 0, "RIFF", 4);
    writeU32(4, riffChunkSize);
    std::memcpy(wav.data() + 8, "WAVE", 4);
    std::memcpy(wav.data() + 12, "fmt ", 4);
    writeU32(16, 16u);
    writeU16(20, 1u);
    writeU16(22, kChannels);
    writeU32(24, kSampleRate);
    writeU32(28, kByteRate);
    writeU16(32, kBlockAlign);
    writeU16(34, kBitsPerSample);
    std::memcpy(wav.data() + 36, "data", 4);
    writeU32(40, dataSize);

    auto* pcm = reinterpret_cast<int16_t*>(wav.data() + 44u);
    const float invFrames = (numFrames > 1u) ? (1.0f / static_cast<float>(numFrames - 1u)) : 1.0f;
    float phase = 0.0f;
    for (uint32_t i = 0; i < numFrames; ++i) {
        const float u = static_cast<float>(i) * invFrames;
        const float freq = freqStartHz + (freqEndHz - freqStartHz) * u;
        phase += kTwoPi * freq / static_cast<float>(kSampleRate);
        const float fadeIn = std::min(1.0f, u / 0.08f);
        const float fadeOut = std::pow(std::max(0.0f, 1.0f - u), 1.4f);
        const float sampleFloat = std::sin(phase) * amplitude * fadeIn * fadeOut;
        pcm[i] = static_cast<int16_t>(std::clamp(sampleFloat, -1.0f, 1.0f) * 32767.0f);
    }
    return wav;
}

[[nodiscard]] bool AssetFileExists(const char* relPath) {
    if (!relPath || relPath[0] == '\0') {
        return false;
    }
    const std::filesystem::path rel(relPath);
    if (std::filesystem::exists(rel)) {
        return true;
    }
    const std::filesystem::path rootPath = Engine::ResourceManager::GetAssetRoot() / rel;
    return std::filesystem::exists(rootPath);
}

[[nodiscard]] std::shared_ptr<Engine::AudioClip> GetOrBuildUIFoleyClip(UIFoleyCue cue, float& outVolume) {
    const size_t idx = std::min(static_cast<size_t>(cue), kUIFoleySpecs.size() - 1u);
    const UIFoleySpec& spec = kUIFoleySpecs[idx];
    outVolume = spec.Volume;

    auto& cache = AudioClipCache();
    if (auto it = cache.find(spec.CacheKey); it != cache.end()) {
        return it->second;
    }

    if (AssetFileExists(spec.OverrideRelPath)) {
        if (auto diskClip = GetCachedAudioClip(spec.OverrideRelPath)) {
            cache.emplace(spec.CacheKey, diskClip);
            ENGINE_DEBUG("AudioCueHelper: Using disk override '{}' for UI foley cue {}",
                         spec.OverrideRelPath, static_cast<int>(cue));
            return diskClip;
        }
        ENGINE_WARN("AudioCueHelper: Disk override '{}' failed to load for UI foley cue {}; falling back to synth",
                    spec.OverrideRelPath, static_cast<int>(cue));
    }

    const auto wavBytes = SynthesizeSweepWavPCM16(spec.FreqStartHz, spec.FreqEndHz, spec.DurationSec);
    auto synthClip = Engine::AudioClip::CreateFromMemory(wavBytes, spec.CacheKey);
    if (synthClip) {
        cache.emplace(spec.CacheKey, synthClip);
        ENGINE_DEBUG("AudioCueHelper: Synthesized procedural UI foley '{}' for cue {}",
                     spec.CacheKey, static_cast<int>(cue));
    } else {
        ENGINE_ERROR("AudioCueHelper: Failed to synthesize procedural UI foley '{}' for cue {}",
                     spec.CacheKey, static_cast<int>(cue));
    }
    return synthClip;
}

} // namespace

std::shared_ptr<Engine::AudioClip> GetCachedAudioClip(const char* assetRelPath) {
    ENGINE_TRACE_FUNC();
    if (!assetRelPath || assetRelPath[0] == '\0') {
        ENGINE_WARN("AudioCueHelper::GetCachedAudioClip called with empty path");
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
        ENGINE_DEBUG("AudioCueHelper: Cached audio clip '{}'", assetRelPath);
    } else {
        ENGINE_ERROR("AudioCueHelper: Failed to load audio clip '{}' from disk", assetRelPath);
    }
    return clip;
}

void ClearAudioCueCache() noexcept {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("AudioCueHelper: Clearing {} cached audio clip(s)", AudioClipCache().size());
    AudioClipCache().clear();
}

size_t GetCachedAudioClipCount() noexcept {
    return AudioClipCache().size();
}

void PlaySfxCue(const char* assetRelPath, const Engine::SoundPlayParams& params) {
    ENGINE_TRACE_FUNC();
    if (!assetRelPath) {
        ENGINE_WARN("AudioCueHelper::PlaySfxCue called with null asset path");
        return;
    }
    if (!Engine::AudioManager::IsInitialized()) {
        ENGINE_DEBUG("AudioCueHelper::PlaySfxCue('{}') skipped: AudioManager not initialized", assetRelPath);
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
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("AudioCueHelper: Playing spatial SFX '{}' at ({:.2f}, {:.2f}, {:.2f}) vol={:.2f}",
                 assetRelPath ? assetRelPath : "<null>", worldPos.x, worldPos.y, worldPos.z, volume);
    Engine::SoundPlayParams params;
    params.Bus = Engine::AudioBus::SFX;
    params.Volume = volume;
    params.SpatializedXZ = true;
    params.WorldPos = worldPos;
    params.MinDistance = minDistance;
    params.MaxDistance = maxDistance;
    PlaySfxCue(assetRelPath, params);
}

void PlayUICue(UIFoleyCue cue) {
    ENGINE_TRACE_FUNC();
    ++UIFoleyPlayCountStorage();
    LastUIFoleyCueStorage() = cue;

    if (!Engine::AudioManager::IsInitialized()) {
        ENGINE_DEBUG("AudioCueHelper::PlayUICue({}) skipped: AudioManager not initialized", static_cast<int>(cue));
        return;
    }

    float volume = 0.5f;
    auto clip = GetOrBuildUIFoleyClip(cue, volume);
    if (!clip) {
        ENGINE_ERROR("AudioCueHelper::PlayUICue({}) failed to acquire foley clip", static_cast<int>(cue));
        return;
    }

    Engine::SoundPlayParams params;
    params.Bus = Engine::AudioBus::UI;
    params.Volume = volume;
    params.PitchMin = 0.98f;
    params.PitchMax = 1.02f;
    params.Priority = 255;
    Engine::AudioManager::PlayOneShot(clip, params);
    ENGINE_DEBUG("AudioCueHelper: Played UI foley cue {} (vol={:.2f})", static_cast<int>(cue), volume);
}

void RegisterUIButtonSounds() {
    ENGINE_TRACE_FUNC();
    Engine::UIButtonComponent::SoundHooks hooks;
    hooks.OnFocusChanged = []() { PlayUICue(UIFoleyCue::FocusChanged); };
    hooks.OnConfirm = []() { PlayUICue(UIFoleyCue::Confirm); };
    hooks.OnBlocked = []() { PlayUICue(UIFoleyCue::Blocked); };
    Engine::UIButtonComponent::SetSoundHooks(std::move(hooks));
    ENGINE_INFO("AudioCueHelper: Registered UI button sound hooks");
}

uint32_t GetUIFoleyPlayCountForTesting() noexcept {
    return UIFoleyPlayCountStorage();
}

UIFoleyCue GetLastUIFoleyCueForTesting() noexcept {
    return LastUIFoleyCueStorage();
}

void ResetUIFoleyMetricsForTesting() noexcept {
    UIFoleyPlayCountStorage() = 0u;
    LastUIFoleyCueStorage() = UIFoleyCue::FocusChanged;
}

} // namespace Sandbox
