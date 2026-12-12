#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioStreamTrack.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

namespace Engine {

namespace {

std::atomic<bool> s_AudioInitialized{ false };
SDL_AudioDeviceID s_PlaybackDevice = 0;
std::mutex s_AudioLifecycleMutex;
std::mutex s_AudioMutex;

// Stream Tracks (SDOF-safe Meyer's singleton; ordered after s_MusicMutex and before m_TrackMutex)
struct TrackRegistryState {
    std::mutex Mutex;
    std::condition_variable TrackIdleCV;
    std::vector<AudioStreamTrack*> Tracks;
    AudioStreamTrack* UpdatingTrack{ nullptr };
    std::atomic<bool> Alive{ true };
    ~TrackRegistryState();
};

std::atomic<bool> s_TrackRegistryDestroyed{ false };

TrackRegistryState::~TrackRegistryState() {
    Alive.store(false, std::memory_order_release);
    s_TrackRegistryDestroyed.store(true, std::memory_order_release);
    TrackIdleCV.notify_all();
}

TrackRegistryState& GetTrackRegistry() {
    static TrackRegistryState instance;
    return instance;
}

// Audio Buses (lock-free atomic reads)
std::array<std::atomic<float>, static_cast<size_t>(AudioBus::Count)> s_BusVolumes = {
    1.0f, // Master
    1.0f, // Music
    1.0f, // SFX
    1.0f, // Ambience
    1.0f  // UI
};

std::array<std::atomic<bool>, static_cast<size_t>(AudioBus::Count)> s_BusPaused = {
    false, false, false, false, false
};

// Dedicated background streaming thread for OGG Vorbis open/prime/refill
std::thread s_StreamThread;
std::mutex s_StreamQueueMutex;
std::condition_variable s_StreamCV;
std::deque<std::function<void()>> s_StreamTasks;
std::atomic<bool> s_StreamThreadRunning{ false };

[[nodiscard]] float NextRandomUnitFloat() noexcept {
    thread_local uint64_t t_RngState = 0x9E3779B97F4A7C15ULL;
    t_RngState += 0x9E3779B97F4A7C15ULL;
    uint64_t z = t_RngState;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= (z >> 31);
    constexpr double kInv24 = 1.0 / 16777216.0;
    return static_cast<float>(static_cast<double>((z >> 40) & 0xFFFFFFULL) * kInv24);
}

[[nodiscard]] uint64_t NextRandomU64() noexcept {
    thread_local uint64_t t_RngState = 0xD1B54A32D192ED03ULL;
    t_RngState += 0x9E3779B97F4A7C15ULL;
    uint64_t z = t_RngState;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

// Handle representation: 12-bit slot index (up to 4096 voices), 20-bit generation
constexpr uint32_t kVoiceIndexBits = 12u;
constexpr uint32_t kVoiceIndexMask = (1u << kVoiceIndexBits) - 1u; // 0xFFF
constexpr uint32_t kVoiceGenerationBits = 20u;
constexpr uint32_t kVoiceGenerationMask = (1u << kVoiceGenerationBits) - 1u; // 0xFFFFF

void SetStreamPaused(SDL_AudioStream* stream, bool paused) noexcept {
    if (!stream || s_PlaybackDevice == 0) {
        return;
    }
    if (paused) {
        SDL_UnbindAudioStream(stream);
    } else if (SDL_GetAudioStreamDevice(stream) == 0) {
        SDL_BindAudioStream(s_PlaybackDevice, stream);
    }
}

// Listener State
glm::vec3 s_ListenerPos{ 0.0f, 0.0f, 0.0f };
glm::vec3 s_ListenerRight{ 1.0f, 0.0f, 0.0f };

// Voice Pool
constexpr size_t kSpatialChunkFrames = 2048u;
constexpr size_t kSpatialTargetBufferedFrames = 4096u;
constexpr uint32_t kInvalidActivePos = ~0u;

struct VoiceSlot {
    VoiceHandle Handle = kInvalidVoiceHandle;
    uint32_t Generation = 1;
    uint32_t ActiveListPos = kInvalidActivePos;
    SDL_AudioStream* Stream = nullptr;
    std::shared_ptr<AudioClip> Clip;
    SoundPlayParams Params;
    float EffectiveGain = 1.0f;
    float LastAppliedGain = -1.0f;
    float CalculatedAttenuation = 1.0f;
    float CalculatedPan = 0.0f;
    float PitchRatio = 1.0f;
    uint64_t StartTimeMs = 0;
    size_t CursorFrame = 0;
    bool Active = false;
    bool UserPaused = false;
    bool BusPaused = false;
};

[[nodiscard]] bool IsSlotPaused(const VoiceSlot& slot) noexcept {
    return slot.UserPaused || slot.BusPaused;
}

std::vector<VoiceSlot> s_VoicePool;
std::vector<uint32_t> s_ActiveVoiceIndices;
std::vector<uint32_t> s_FreeVoiceIndices;
std::vector<int16_t> s_PannedScratch;
std::atomic<uint64_t (*)() noexcept> s_TestClockMs{ nullptr };

void ActivateVoiceSlot(uint32_t slotIdx) {
    auto& slot = s_VoicePool[slotIdx];
    if (slot.ActiveListPos == kInvalidActivePos) {
        slot.ActiveListPos = static_cast<uint32_t>(s_ActiveVoiceIndices.size());
        s_ActiveVoiceIndices.push_back(slotIdx);
    }
    slot.Active = true;
}

void DeactivateVoiceSlot(uint32_t slotIdx) {
    auto& slot = s_VoicePool[slotIdx];
    if (slot.ActiveListPos != kInvalidActivePos && slot.ActiveListPos < s_ActiveVoiceIndices.size()) {
        const uint32_t pos = slot.ActiveListPos;
        const uint32_t backIdx = s_ActiveVoiceIndices.back();
        s_ActiveVoiceIndices[pos] = backIdx;
        s_VoicePool[backIdx].ActiveListPos = pos;
        s_ActiveVoiceIndices.pop_back();
    }
    slot.ActiveListPos = kInvalidActivePos;
    slot.Active = false;
    slot.UserPaused = false;
    slot.BusPaused = false;
    slot.CursorFrame = 0u;
    slot.Generation = (slot.Generation >= kVoiceGenerationMask) ? 1u : (slot.Generation + 1u);
    slot.Handle = kInvalidVoiceHandle;
    slot.Clip.reset();
    s_FreeVoiceIndices.push_back(slotIdx);
}

uint64_t GetCurrentTimeMs() {
    if (auto* testClock = s_TestClockMs.load(std::memory_order_acquire)) {
        return testClock();
    }
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count()
    );
}

float ComputeEffectiveGain(const SoundPlayParams& params, float attenuation) noexcept {
    const size_t masterIdx = static_cast<size_t>(AudioBus::Master);
    const size_t busIdx = static_cast<size_t>(params.Bus);
    const float masterVol = (masterIdx < s_BusVolumes.size()) ? s_BusVolumes[masterIdx].load(std::memory_order_relaxed) : 1.0f;
    const float busVol = (busIdx < s_BusVolumes.size()) ? s_BusVolumes[busIdx].load(std::memory_order_relaxed) : 1.0f;
    const float atten = params.SpatializedXZ ? attenuation : 1.0f;
    return std::clamp(masterVol * busVol * params.Volume * atten, 0.0f, 1.0f);
}

void ApplyGainIfChanged(VoiceSlot& slot) noexcept {
    if (slot.Stream && std::abs(slot.LastAppliedGain - slot.EffectiveGain) >= 1e-4f) {
        SDL_SetAudioStreamGain(slot.Stream, slot.EffectiveGain);
        slot.LastAppliedGain = slot.EffectiveGain;
    }
}

void ApplySpatialParamsToVoice(VoiceSlot& slot,
                               const glm::vec3& listenerPos,
                               const glm::vec3& listenerRight)
{
    if (!slot.Params.SpatializedXZ) {
        slot.CalculatedAttenuation = 1.0f;
        slot.CalculatedPan = 0.0f;
    } else {
        const glm::vec2 toSourceXZ(
            slot.Params.WorldPos.x - listenerPos.x,
            slot.Params.WorldPos.z - listenerPos.z
        );
        const float dist = glm::length(toSourceXZ);
        slot.CalculatedAttenuation = SpatialAudio::CalculateDistanceAttenuation(
            dist, slot.Params.MinDistance, slot.Params.MaxDistance
        );
        slot.CalculatedPan = SpatialAudio::CalculateStereoPan(
            toSourceXZ, glm::vec2(listenerRight.x, listenerRight.z)
        );
    }
    slot.EffectiveGain = ComputeEffectiveGain(slot.Params, slot.CalculatedAttenuation);
    ApplyGainIfChanged(slot);
}

void PumpSpatialVoiceChunks(VoiceSlot& slot) {
    if (!slot.Params.SpatializedXZ || !slot.Clip || !slot.Clip->IsValid() || !slot.Stream) {
        return;
    }

    const SDL_AudioSpec& clipSpec = slot.Clip->GetSpec();
    if (clipSpec.format != SDL_AUDIO_S16 || clipSpec.channels <= 0 || clipSpec.channels > 2) {
        return;
    }

    const uint8_t* clipBuffer = slot.Clip->GetBuffer();
    const uint32_t clipBytes = slot.Clip->GetLength();
    const size_t channels = static_cast<size_t>(clipSpec.channels);
    const size_t totalFrames = static_cast<size_t>(clipBytes) / (channels * sizeof(int16_t));
    if (totalFrames == 0u) {
        return;
    }

    const int queuedBytes = SDL_GetAudioStreamQueued(slot.Stream);
    size_t queuedFrames = (queuedBytes > 0) ? (static_cast<size_t>(queuedBytes) / (2u * sizeof(int16_t))) : 0u;
    if (queuedFrames >= kSpatialTargetBufferedFrames) {
        return;
    }

    const auto* srcSamples = reinterpret_cast<const int16_t*>(clipBuffer);
    const SpatialAudio::PanGains gains = SpatialAudio::CalculateConstantPowerGains(slot.CalculatedPan);

    while (queuedFrames < kSpatialTargetBufferedFrames) {
        if (slot.CursorFrame >= totalFrames) {
            if (slot.Params.Loop) {
                slot.CursorFrame = 0u;
            } else {
                break;
            }
        }

        const size_t framesToPush = std::min(kSpatialChunkFrames, totalFrames - slot.CursorFrame);
        s_PannedScratch.resize(framesToPush * 2u);

        if (channels == 1u) {
            for (size_t i = 0; i < framesToPush; ++i) {
                const float s = static_cast<float>(srcSamples[slot.CursorFrame + i]);
                const float left = std::clamp(s * gains.Left, -32768.0f, 32767.0f);
                const float right = std::clamp(s * gains.Right, -32768.0f, 32767.0f);
                s_PannedScratch[i * 2u + 0u] = static_cast<int16_t>(left);
                s_PannedScratch[i * 2u + 1u] = static_cast<int16_t>(right);
            }
        } else {
            constexpr float kSqrt2 = 1.41421356f;
            for (size_t i = 0; i < framesToPush; ++i) {
                const size_t srcIdx = (slot.CursorFrame + i) * 2u;
                const float sL = static_cast<float>(srcSamples[srcIdx + 0u]);
                const float sR = static_cast<float>(srcSamples[srcIdx + 1u]);
                const float left = std::clamp(sL * gains.Left * kSqrt2, -32768.0f, 32767.0f);
                const float right = std::clamp(sR * gains.Right * kSqrt2, -32768.0f, 32767.0f);
                s_PannedScratch[i * 2u + 0u] = static_cast<int16_t>(left);
                s_PannedScratch[i * 2u + 1u] = static_cast<int16_t>(right);
            }
        }

        SDL_PutAudioStreamData(
            slot.Stream,
            s_PannedScratch.data(),
            static_cast<int>(s_PannedScratch.size() * sizeof(int16_t))
        );
        slot.CursorFrame += framesToPush;
        queuedFrames += framesToPush;
    }
}

void PutVoiceData(VoiceSlot& slot,
                  const glm::vec3& listenerPos,
                  const glm::vec3& listenerRight)
{
    if (!slot.Clip || !slot.Clip->IsValid() || !slot.Stream) {
        ENGINE_CORE_WARN("AudioManager::PutVoiceData: Invalid clip or stream for voice handle=0x{:X}", slot.Handle);
        return;
    }

    slot.CursorFrame = 0u;
    ApplySpatialParamsToVoice(slot, listenerPos, listenerRight);

    // Apply pitch frequency ratio (lock-free SplitMix64)
    float pitchRatio = 1.0f;
    if (slot.Params.PitchMax > slot.Params.PitchMin) {
        const float t = NextRandomUnitFloat();
        pitchRatio = slot.Params.PitchMin + t * (slot.Params.PitchMax - slot.Params.PitchMin);
    } else {
        pitchRatio = slot.Params.PitchMin;
    }
    slot.PitchRatio = pitchRatio;
    SDL_SetAudioStreamFrequencyRatio(slot.Stream, pitchRatio);
    ENGINE_CORE_TRACE("AudioManager::PutVoiceData: handle=0x{:X}, spatial={}, pitch={:.3f}, gain={:.3f}",
                      slot.Handle, slot.Params.SpatializedXZ, slot.PitchRatio, slot.EffectiveGain);

    const SDL_AudioSpec& clipSpec = slot.Clip->GetSpec();
    const uint8_t* clipBuffer = slot.Clip->GetBuffer();
    const uint32_t clipBytes = slot.Clip->GetLength();

    // Bind active stream to playback device before setting format/pushing PCM so SDL3 has dst_spec
    SetStreamPaused(slot.Stream, IsSlotPaused(slot));

    if (slot.Params.SpatializedXZ) {
        if (clipSpec.format != SDL_AUDIO_S16 || clipSpec.channels <= 0 || clipSpec.channels > 2) {
            ENGINE_CORE_WARN("AudioManager::PutVoiceData: Non-S16 or unsupported channel count ({}) for spatialized voice. Falling back to non-spatialized stream.",
                             clipSpec.channels);
            SDL_SetAudioStreamFormat(slot.Stream, &clipSpec, s_PlaybackDevice != 0 ? nullptr : &clipSpec);
            SDL_PutAudioStreamData(slot.Stream, clipBuffer, static_cast<int>(clipBytes));
            return;
        }

        // Spatialized: Stream stereo PCM chunks with live constant-power L/R gains
        SDL_AudioSpec stereoSpec{};
        stereoSpec.format = SDL_AUDIO_S16;
        stereoSpec.channels = 2;
        stereoSpec.freq = clipSpec.freq;

        SDL_SetAudioStreamFormat(slot.Stream, &stereoSpec, s_PlaybackDevice != 0 ? nullptr : &stereoSpec);
        PumpSpatialVoiceChunks(slot);
    } else {
        SDL_SetAudioStreamFormat(slot.Stream, &clipSpec, s_PlaybackDevice != 0 ? nullptr : &clipSpec);
        SDL_PutAudioStreamData(slot.Stream, clipBuffer, static_cast<int>(clipBytes));
    }
}

void StreamThreadMain() {
    ENGINE_CORE_DEBUG("AudioManager: Background streaming thread started");
    std::vector<AudioStreamTrack*> trackSnapshot;
    for (;;) {
        std::function<void()> task;
        {
            std::unique_lock qlock(s_StreamQueueMutex);
            s_StreamCV.wait_for(qlock, std::chrono::milliseconds(10), []() {
                return !s_StreamThreadRunning.load(std::memory_order_acquire) || !s_StreamTasks.empty();
            });
            if (!s_StreamThreadRunning.load(std::memory_order_acquire)) {
                break;
            }
            if (!s_StreamTasks.empty()) {
                task = std::move(s_StreamTasks.front());
                s_StreamTasks.pop_front();
            }
        }

        if (task) {
            try {
                task();
            } catch (const std::exception& e) {
                ENGINE_CORE_ERROR("AudioManager: Unhandled exception in streaming task: {}", e.what());
            } catch (...) {
                ENGINE_CORE_ERROR("AudioManager: Unhandled unknown exception in streaming task");
            }
            continue;
        }

        if (!s_TrackRegistryDestroyed.load(std::memory_order_acquire)) {
            auto& registry = GetTrackRegistry();
            if (registry.Alive.load(std::memory_order_acquire)) {
                trackSnapshot.clear();
                {
                    std::lock_guard trackLock(registry.Mutex);
                    trackSnapshot.assign(registry.Tracks.begin(), registry.Tracks.end());
                }

                for (AudioStreamTrack* candidate : trackSnapshot) {
                    if (!s_StreamThreadRunning.load(std::memory_order_acquire) ||
                        s_TrackRegistryDestroyed.load(std::memory_order_acquire) ||
                        !registry.Alive.load(std::memory_order_acquire))
                    {
                        break;
                    }

                    AudioStreamTrack* claimedTrack = nullptr;
                    {
                        std::lock_guard trackLock(registry.Mutex);
                        if (std::find(registry.Tracks.begin(), registry.Tracks.end(), candidate) != registry.Tracks.end()) {
                            registry.UpdatingTrack = candidate;
                            claimedTrack = candidate;
                        }
                    }

                    if (claimedTrack) {
                        try {
                            if (claimedTrack->IsAutoUpdateEnabled()) {
                                claimedTrack->Update();
                            }
                        } catch (const std::exception& e) {
                            ENGINE_CORE_ERROR("AudioManager: Unhandled exception in AudioStreamTrack::Update(): {}", e.what());
                        } catch (...) {
                            ENGINE_CORE_ERROR("AudioManager: Unhandled unknown exception in AudioStreamTrack::Update()");
                        }

                        std::lock_guard trackLock(registry.Mutex);
                        registry.UpdatingTrack = nullptr;
                        registry.TrackIdleCV.notify_all();
                    }
                }
            }
        }
    }
    ENGINE_CORE_DEBUG("AudioManager: Background streaming thread exiting");
}

void UpdateInternal(const glm::vec3& listenerWorldPos, const glm::vec3& listenerRightXZ, bool overrideListener) {
    {
        std::lock_guard lock(s_AudioMutex);
        if (overrideListener) {
            s_ListenerPos = listenerWorldPos;
            s_ListenerRight = listenerRightXZ;
        }

        const uint64_t nowMs = GetCurrentTimeMs();

        size_t activeIdx = 0;
        while (activeIdx < s_ActiveVoiceIndices.size()) {
            const uint32_t slotIdx = s_ActiveVoiceIndices[activeIdx];
            auto& slot = s_VoicePool[slotIdx];

            bool voiceFinished = false;
            if (slot.Stream) {
                const bool useElapsedDuration =
                    (s_PlaybackDevice == 0) || (s_TestClockMs.load(std::memory_order_acquire) != nullptr);
                if (!useElapsedDuration) {
                    if (slot.Params.SpatializedXZ && slot.Clip && slot.Clip->IsValid() &&
                        slot.Clip->GetSpec().format == SDL_AUDIO_S16 &&
                        slot.Clip->GetSpec().channels > 0 && slot.Clip->GetSpec().channels <= 2)
                    {
                        const size_t totalFrames = static_cast<size_t>(slot.Clip->GetLength()) /
                            (static_cast<size_t>(slot.Clip->GetSpec().channels) * sizeof(int16_t));
                        voiceFinished = (!slot.Params.Loop && slot.CursorFrame >= totalFrames &&
                                         SDL_GetAudioStreamAvailable(slot.Stream) == 0);
                    } else {
                        voiceFinished = (SDL_GetAudioStreamAvailable(slot.Stream) == 0);
                    }
                } else if (!IsSlotPaused(slot) && !slot.Params.Loop && slot.Clip && slot.Clip->IsValid()) {
                    const uint64_t elapsedMs = (nowMs >= slot.StartTimeMs) ? (nowMs - slot.StartTimeMs) : 0u;
                    const uint32_t sampleRate = slot.Clip->GetSpec().freq > 0 ? static_cast<uint32_t>(slot.Clip->GetSpec().freq) : 44100u;
                    const uint32_t channels = slot.Clip->GetSpec().channels > 0 ? static_cast<uint32_t>(slot.Clip->GetSpec().channels) : 2u;
                    const uint32_t bytesPerSec = sampleRate * channels * sizeof(int16_t);
                    const uint64_t clipDurationMs = (bytesPerSec > 0) ? ((static_cast<uint64_t>(slot.Clip->GetLength()) * 1000u) / bytesPerSec) : 0u;
                    const float speed = std::max(0.1f, slot.PitchRatio);
                    const uint64_t scaledDurationMs = static_cast<uint64_t>(static_cast<float>(clipDurationMs) / speed);
                    if (elapsedMs >= scaledDurationMs) {
                        voiceFinished = true;
                    }
                }
            }

            if (voiceFinished) {
                if (slot.Params.Loop && slot.Clip && slot.Clip->IsValid()) {
                    PutVoiceData(slot, s_ListenerPos, s_ListenerRight);
                } else {
                    if (slot.Stream) {
                        SDL_ClearAudioStream(slot.Stream);
                        SetStreamPaused(slot.Stream, true);
                    }
                    DeactivateVoiceSlot(slotIdx);
                    continue; // swap-and-pop replaced activeIdx with back element
                }
            }

            if (slot.Params.SpatializedXZ) {
                ApplySpatialParamsToVoice(slot, s_ListenerPos, s_ListenerRight);
                PumpSpatialVoiceChunks(slot);
            }
            ++activeIdx;
        }
    }

    s_StreamCV.notify_one();
}

} // namespace

namespace SpatialAudio {

float CalculateDistanceAttenuation(
    float distanceXZ,
    float minDistance,
    float maxDistance) noexcept
{
    if (maxDistance <= minDistance) {
        return 0.0f;
    }
    if (distanceXZ <= minDistance) {
        return 1.0f;
    }
    if (distanceXZ >= maxDistance) {
        return 0.0f;
    }
    const float t = (distanceXZ - minDistance) / (maxDistance - minDistance);
    const float factor = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return factor * factor;
}

float CalculateStereoPan(
    const glm::vec2& toSourceXZ,
    const glm::vec2& listenerRightXZ) noexcept
{
    const float rightComponent = glm::dot(toSourceXZ, listenerRightXZ);
    return std::clamp(rightComponent / 10.0f, -0.85f, 0.85f);
}

PanGains CalculateConstantPowerGains(float pan) noexcept {
    const float clampedPan = std::clamp(pan, -1.0f, 1.0f);
    constexpr float kPiOver4 = 0.7853981633974483f; // pi / 4
    const float theta = (clampedPan + 1.0f) * kPiOver4;
    return PanGains{
        .Left = std::cos(theta),
        .Right = std::sin(theta)
    };
}

} // namespace SpatialAudio

void AudioManager::SetClockForTesting(uint64_t (*clockFn)() noexcept) noexcept {
    s_TestClockMs.store(clockFn, std::memory_order_release);
}

void AudioManager::Init(uint32_t maxVoices) {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lifecycleLock(s_AudioLifecycleMutex);
    if (s_AudioInitialized.load(std::memory_order_acquire)) {
        ENGINE_CORE_WARN("AudioManager::Init called while already initialized");
        return;
    }

    ENGINE_CORE_INFO("Initializing AudioManager (maxVoices={})...", maxVoices);
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        ENGINE_CORE_ERROR("Failed to initialize SDL Audio: {}", SDL_GetError());
        return;
    }

    {
        std::lock_guard lock(s_AudioMutex);
        s_PlaybackDevice = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
        if (s_PlaybackDevice == 0) {
            ENGINE_CORE_WARN("AudioManager::Init: No physical audio device opened (operating in virtualized headless mode): {}", SDL_GetError());
        } else {
            ENGINE_CORE_INFO("AudioManager opened logical playback device ID {}", s_PlaybackDevice);
        }

        for (auto& vol : s_BusVolumes) {
            vol.store(1.0f, std::memory_order_relaxed);
        }
        for (auto& paused : s_BusPaused) {
            paused.store(false, std::memory_order_release);
        }
        s_ListenerPos = glm::vec3(0.0f);
        s_ListenerRight = glm::vec3(1.0f, 0.0f, 0.0f);

        const uint32_t clampedVoices = std::clamp(maxVoices, 1u, kVoiceIndexMask + 1u);
        if (clampedVoices != maxVoices) {
            ENGINE_CORE_WARN("AudioManager::Init clamped maxVoices {} -> {}", maxVoices, clampedVoices);
        }
        s_VoicePool.resize(clampedVoices);
        s_ActiveVoiceIndices.clear();
        s_ActiveVoiceIndices.reserve(clampedVoices);
        s_FreeVoiceIndices.clear();
        s_FreeVoiceIndices.reserve(clampedVoices);

        SDL_AudioSpec defaultSpec{};
        defaultSpec.format = SDL_AUDIO_S16;
        defaultSpec.channels = 2;
        defaultSpec.freq = 44100;

        for (size_t i = 0; i < s_VoicePool.size(); ++i) {
            auto& slot = s_VoicePool[i];
            slot.Generation = 1;
            slot.ActiveListPos = kInvalidActivePos;
            slot.Handle = kInvalidVoiceHandle;
            slot.Active = false;
            slot.UserPaused = false;
            slot.BusPaused = false;
            slot.CursorFrame = 0u;
            slot.EffectiveGain = 1.0f;
            slot.LastAppliedGain = -1.0f;
            slot.CalculatedAttenuation = 1.0f;
            slot.CalculatedPan = 0.0f;
            slot.PitchRatio = 1.0f;
            slot.StartTimeMs = 0;

            // Leave pre-allocated voice streams unbound until PlayOneShot activates them
            slot.Stream = (s_PlaybackDevice != 0)
                ? SDL_CreateAudioStream(&defaultSpec, nullptr)
                : SDL_CreateAudioStream(&defaultSpec, &defaultSpec);
        }
        for (size_t i = s_VoicePool.size(); i > 0; --i) {
            s_FreeVoiceIndices.push_back(static_cast<uint32_t>(i - 1));
        }

        s_AudioInitialized.store(true, std::memory_order_release);
        ENGINE_CORE_INFO("AudioManager initialized successfully with {} voices", clampedVoices);
    }

    {
        std::lock_guard qlock(s_StreamQueueMutex);
        s_StreamTasks.clear();
        s_StreamThreadRunning.store(true, std::memory_order_release);
    }
    s_StreamThread = std::thread(StreamThreadMain);
}

void AudioManager::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard lifecycleLock(s_AudioLifecycleMutex);
    ENGINE_CORE_INFO("Shutting down AudioManager...");

    if (!s_AudioInitialized.exchange(false, std::memory_order_acq_rel)) {
        ENGINE_CORE_DEBUG("AudioManager::Shutdown called when not initialized");
        ENGINE_CORE_INFO("AudioManager shut down");
        return;
    }

    // Stop background streaming thread before tearing down tracks/streams/device
    {
        std::lock_guard qlock(s_StreamQueueMutex);
        s_StreamThreadRunning.store(false, std::memory_order_release);
        s_StreamTasks.clear();
    }
    s_StreamCV.notify_all();
    if (s_StreamThread.joinable()) {
        s_StreamThread.join();
    }
    {
        std::lock_guard qlock(s_StreamQueueMutex);
        s_StreamTasks.clear();
    }

    if (!s_TrackRegistryDestroyed.load(std::memory_order_acquire)) {
        auto& registry = GetTrackRegistry();
        if (registry.Alive.load(std::memory_order_acquire)) {
            std::lock_guard trackLock(registry.Mutex);
            for (AudioStreamTrack* track : registry.Tracks) {
                if (track) {
                    track->ReleaseAudioStream();
                }
            }
        }
    }

    {
        std::lock_guard lock(s_AudioMutex);
        for (auto& slot : s_VoicePool) {
            if (slot.Stream) {
                if (s_PlaybackDevice != 0) {
                    SDL_UnbindAudioStream(slot.Stream);
                }
                SDL_DestroyAudioStream(slot.Stream);
                slot.Stream = nullptr;
            }
            slot.Active = false;
            slot.ActiveListPos = kInvalidActivePos;
            slot.UserPaused = false;
            slot.BusPaused = false;
            slot.CursorFrame = 0u;
            slot.Clip.reset();
        }
        s_VoicePool.clear();
        s_ActiveVoiceIndices.clear();
        s_FreeVoiceIndices.clear();
        s_PannedScratch.clear();

        if (s_PlaybackDevice != 0) {
            SDL_CloseAudioDevice(s_PlaybackDevice);
            s_PlaybackDevice = 0;
        }
    }

    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    ENGINE_CORE_INFO("AudioManager shut down");
}

void AudioManager::Update() {
    if (!s_AudioInitialized.load(std::memory_order_acquire)) {
        return;
    }
    UpdateInternal({}, {}, false);
}

void AudioManager::Update(const glm::vec3& listenerWorldPos, const glm::vec3& listenerRightXZ) {
    if (!s_AudioInitialized.load(std::memory_order_acquire)) {
        return;
    }
    UpdateInternal(listenerWorldPos, listenerRightXZ, true);
}

bool AudioManager::IsInitialized() noexcept {
    return s_AudioInitialized.load(std::memory_order_acquire);
}

void AudioManager::SetBusVolume(AudioBus bus, float volume01) {
    ENGINE_CORE_TRACE_FUNC();
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= static_cast<size_t>(AudioBus::Count)) {
        ENGINE_CORE_WARN("AudioManager::SetBusVolume: Invalid bus index {}", static_cast<int>(bus));
        return;
    }

    const float clampedVol = std::clamp(volume01, 0.0f, 1.0f);
    std::lock_guard lock(s_AudioMutex);
    s_BusVolumes[busIdx].store(clampedVol, std::memory_order_relaxed);
    ENGINE_CORE_DEBUG("AudioManager: Bus {} volume set to {:.3f}", static_cast<int>(bus), clampedVol);

    for (uint32_t slotIdx : s_ActiveVoiceIndices) {
        auto& slot = s_VoicePool[slotIdx];
        if (bus == AudioBus::Master || slot.Params.Bus == bus) {
            slot.EffectiveGain = ComputeEffectiveGain(slot.Params, slot.CalculatedAttenuation);
            ApplyGainIfChanged(slot);
        }
    }
}

float AudioManager::GetBusVolume(AudioBus bus) noexcept {
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= static_cast<size_t>(AudioBus::Count)) {
        return 0.0f;
    }
    return s_BusVolumes[busIdx].load(std::memory_order_relaxed);
}

bool AudioManager::IsBusPaused(AudioBus bus) noexcept {
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= s_BusPaused.size()) {
        return false;
    }
    return s_BusPaused[busIdx].load(std::memory_order_acquire);
}

void AudioManager::StopBus(AudioBus bus) {
    ENGINE_CORE_TRACE_FUNC();
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= static_cast<size_t>(AudioBus::Count)) {
        ENGINE_CORE_WARN("AudioManager::StopBus: Invalid bus index {}", static_cast<int>(bus));
        return;
    }
    ENGINE_CORE_DEBUG("AudioManager: Stopping bus {}", static_cast<int>(bus));

    {
        std::lock_guard lock(s_AudioMutex);
        size_t activeIdx = 0;
        while (activeIdx < s_ActiveVoiceIndices.size()) {
            const uint32_t slotIdx = s_ActiveVoiceIndices[activeIdx];
            auto& slot = s_VoicePool[slotIdx];
            if (bus == AudioBus::Master || slot.Params.Bus == bus) {
                if (slot.Stream) {
                    SDL_ClearAudioStream(slot.Stream);
                    SetStreamPaused(slot.Stream, true);
                }
                DeactivateVoiceSlot(slotIdx);
                continue;
            }
            ++activeIdx;
        }
    }

    if ((bus == AudioBus::Master || bus == AudioBus::Music) &&
        !s_TrackRegistryDestroyed.load(std::memory_order_acquire))
    {
        auto& registry = GetTrackRegistry();
        if (registry.Alive.load(std::memory_order_acquire)) {
            std::lock_guard trackLock(registry.Mutex);
            for (AudioStreamTrack* track : registry.Tracks) {
                if (track) {
                    track->Stop();
                }
            }
        }
    }
}

void AudioManager::PauseBus(AudioBus bus) {
    ENGINE_CORE_TRACE_FUNC();
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= static_cast<size_t>(AudioBus::Count)) {
        ENGINE_CORE_WARN("AudioManager::PauseBus: Invalid bus index {}", static_cast<int>(bus));
        return;
    }
    ENGINE_CORE_DEBUG("AudioManager: Pausing bus {}", static_cast<int>(bus));

    {
        std::lock_guard lock(s_AudioMutex);
        s_BusPaused[busIdx].store(true, std::memory_order_release);
        for (uint32_t slotIdx : s_ActiveVoiceIndices) {
            auto& slot = s_VoicePool[slotIdx];
            if (bus == AudioBus::Master || slot.Params.Bus == bus) {
                slot.BusPaused = true;
                SetStreamPaused(slot.Stream, true);
            }
        }
    }

    if ((bus == AudioBus::Master || bus == AudioBus::Music) &&
        !s_TrackRegistryDestroyed.load(std::memory_order_acquire))
    {
        auto& registry = GetTrackRegistry();
        if (registry.Alive.load(std::memory_order_acquire)) {
            std::lock_guard trackLock(registry.Mutex);
            for (AudioStreamTrack* track : registry.Tracks) {
                if (track) {
                    track->SetBusPaused(true);
                }
            }
        }
    }
}

void AudioManager::ResumeBus(AudioBus bus) {
    ENGINE_CORE_TRACE_FUNC();
    const auto busIdx = static_cast<size_t>(bus);
    if (busIdx >= static_cast<size_t>(AudioBus::Count)) {
        ENGINE_CORE_WARN("AudioManager::ResumeBus: Invalid bus index {}", static_cast<int>(bus));
        return;
    }
    ENGINE_CORE_DEBUG("AudioManager: Resuming bus {}", static_cast<int>(bus));

    bool musicBusPaused = false;
    {
        std::lock_guard lock(s_AudioMutex);
        s_BusPaused[busIdx].store(false, std::memory_order_release);
        const bool masterPaused = s_BusPaused[static_cast<size_t>(AudioBus::Master)].load(std::memory_order_acquire);
        musicBusPaused = masterPaused || s_BusPaused[static_cast<size_t>(AudioBus::Music)].load(std::memory_order_acquire);
        for (uint32_t slotIdx : s_ActiveVoiceIndices) {
            auto& slot = s_VoicePool[slotIdx];
            if (bus == AudioBus::Master || slot.Params.Bus == bus) {
                const size_t slotBusIdx = static_cast<size_t>(slot.Params.Bus);
                const bool slotBusPaused = (slotBusIdx < s_BusPaused.size())
                    ? s_BusPaused[slotBusIdx].load(std::memory_order_acquire)
                    : false;
                slot.BusPaused = masterPaused || slotBusPaused;
                SetStreamPaused(slot.Stream, IsSlotPaused(slot));
            }
        }
    }

    if ((bus == AudioBus::Master || bus == AudioBus::Music) &&
        !s_TrackRegistryDestroyed.load(std::memory_order_acquire))
    {
        auto& registry = GetTrackRegistry();
        if (registry.Alive.load(std::memory_order_acquire)) {
            std::lock_guard trackLock(registry.Mutex);
            for (AudioStreamTrack* track : registry.Tracks) {
                if (track) {
                    track->SetBusPaused(musicBusPaused);
                }
            }
        }
    }
}

VoiceHandle AudioManager::PlayOneShot(const std::shared_ptr<AudioClip>& clip, const SoundPlayParams& params) {
    ENGINE_CORE_TRACE_FUNC();
    if (!clip || !clip->IsValid()) {
        ENGINE_CORE_WARN("AudioManager::PlayOneShot: invalid or null clip");
        return kInvalidVoiceHandle;
    }

    if (!s_AudioInitialized.load(std::memory_order_acquire)) {
        Init();
    }

    std::lock_guard lock(s_AudioMutex);
    if (s_VoicePool.empty()) {
        ENGINE_CORE_ERROR("AudioManager::PlayOneShot: Voice pool is empty");
        return kInvalidVoiceHandle;
    }

    // 1. O(1) acquire from freelist, or reclaim finished non-looping active voice
    int chosenIndex = -1;
    if (!s_FreeVoiceIndices.empty()) {
        chosenIndex = static_cast<int>(s_FreeVoiceIndices.back());
        s_FreeVoiceIndices.pop_back();
    } else {
        for (uint32_t slotIdx : s_ActiveVoiceIndices) {
            auto& slot = s_VoicePool[slotIdx];
            if (!slot.Stream || slot.Params.Loop || IsSlotPaused(slot)) {
                continue;
            }
            bool voiceFinished = false;
            if (slot.Params.SpatializedXZ && slot.Clip && slot.Clip->IsValid() &&
                slot.Clip->GetSpec().format == SDL_AUDIO_S16 &&
                slot.Clip->GetSpec().channels > 0 && slot.Clip->GetSpec().channels <= 2) {
                const size_t totalFrames = static_cast<size_t>(slot.Clip->GetLength()) /
                    (static_cast<size_t>(slot.Clip->GetSpec().channels) * sizeof(int16_t));
                voiceFinished = (slot.CursorFrame >= totalFrames &&
                                 SDL_GetAudioStreamAvailable(slot.Stream) == 0);
            } else {
                voiceFinished = (SDL_GetAudioStreamAvailable(slot.Stream) == 0);
            }
            if (voiceFinished) {
                SDL_ClearAudioStream(slot.Stream);
                SetStreamPaused(slot.Stream, true);
                DeactivateVoiceSlot(slotIdx);
                chosenIndex = static_cast<int>(s_FreeVoiceIndices.back());
                s_FreeVoiceIndices.pop_back();
                break;
            }
        }
    }

    // 2. If pool is saturated, perform priority-based voice stealing
    if (chosenIndex < 0) {
        float lowestScore = std::numeric_limits<float>::max();
        for (uint32_t slotIdx : s_ActiveVoiceIndices) {
            const auto& slot = s_VoicePool[slotIdx];
            if (slot.Params.Priority == 255) {
                continue; // Protected critical voice
            }
            const float priorityWeight = static_cast<float>(slot.Params.Priority);
            const float gainWeight = std::max(0.01f, slot.EffectiveGain);
            const float loopBonus = slot.Params.Loop ? 50.0f : 0.0f;
            const float score = priorityWeight * 10.0f + gainWeight * 100.0f + loopBonus;
            if (score < lowestScore) {
                lowestScore = score;
                chosenIndex = static_cast<int>(slotIdx);
            }
        }

        // Fallback: if all voices were 255, steal the first active slot
        if (chosenIndex < 0) {
            chosenIndex = !s_ActiveVoiceIndices.empty() ? static_cast<int>(s_ActiveVoiceIndices[0]) : 0;
        }

        auto& stolen = s_VoicePool[static_cast<size_t>(chosenIndex)];
        ENGINE_CORE_WARN("AudioManager::PlayOneShot: Voice pool saturated ({} active); stealing slot {} (handle=0x{:X})",
                         s_ActiveVoiceIndices.size(), chosenIndex, stolen.Handle);
        if (stolen.Stream) {
            SDL_ClearAudioStream(stolen.Stream);
            SetStreamPaused(stolen.Stream, true);
        }
        DeactivateVoiceSlot(static_cast<uint32_t>(chosenIndex));
        chosenIndex = static_cast<int>(s_FreeVoiceIndices.back());
        s_FreeVoiceIndices.pop_back();
    }

    auto& slot = s_VoicePool[static_cast<size_t>(chosenIndex)];
    slot.Generation = (slot.Generation >= kVoiceGenerationMask) ? 1u : (slot.Generation + 1u);
    slot.Handle = (slot.Generation << kVoiceIndexBits) | (static_cast<uint32_t>(chosenIndex) & kVoiceIndexMask);
    slot.Clip = clip;
    slot.Params = params;
    slot.StartTimeMs = GetCurrentTimeMs();
    ActivateVoiceSlot(static_cast<uint32_t>(chosenIndex));
    const size_t busIdx = static_cast<size_t>(params.Bus);
    const bool busIsPaused = (busIdx < s_BusPaused.size())
        ? s_BusPaused[busIdx].load(std::memory_order_acquire)
        : false;
    slot.UserPaused = false;
    slot.BusPaused = busIsPaused || s_BusPaused[static_cast<size_t>(AudioBus::Master)].load(std::memory_order_acquire);

    if (slot.Stream) {
        SDL_ClearAudioStream(slot.Stream);
    }
    PutVoiceData(slot, s_ListenerPos, s_ListenerRight);
    ENGINE_CORE_DEBUG("AudioManager::PlayOneShot: Started '{}' (handle=0x{:X}, bus={}, vol={:.2f}, loop={}, spatial={})",
                      clip->GetFilepath(), slot.Handle, static_cast<int>(params.Bus),
                      params.Volume, params.Loop, params.SpatializedXZ);
    return slot.Handle;
}

VoiceHandle AudioManager::PlayRandomVariation(std::span<const std::shared_ptr<AudioClip>> variations,
                                              const SoundPlayParams& params) {
    ENGINE_CORE_TRACE_FUNC();
    if (variations.empty()) {
        ENGINE_CORE_WARN("AudioManager::PlayRandomVariation: Empty variations span");
        return kInvalidVoiceHandle;
    }
    if (variations.size() == 1) {
        return PlayOneShot(variations[0], params);
    }

    std::array<size_t, 64> stackValid{};
    size_t validCount = 0;
    const size_t cap = std::min(variations.size(), stackValid.size());
    for (size_t i = 0; i < cap; ++i) {
        if (variations[i] && variations[i]->IsValid()) {
            stackValid[validCount++] = i;
        }
    }

    if (validCount == 0) {
        ENGINE_CORE_WARN("AudioManager::PlayRandomVariation: No valid clips in {} variations", variations.size());
        return kInvalidVoiceHandle;
    }

    thread_local size_t t_LastPicked = ~size_t(0);
    size_t picked = stackValid[static_cast<size_t>(NextRandomU64() % validCount)];
    if (validCount > 1 && picked == t_LastPicked) {
        picked = stackValid[static_cast<size_t>(NextRandomU64() % validCount)];
    }
    t_LastPicked = picked;
    return PlayOneShot(variations[picked], params);
}

void AudioManager::StopVoice(VoiceHandle handle) {
    ENGINE_CORE_TRACE_FUNC();
    if (handle == kInvalidVoiceHandle) {
        return;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        ENGINE_CORE_WARN("AudioManager::StopVoice: Out-of-range handle 0x{:X}", handle);
        return;
    }

    auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen) {
        ENGINE_CORE_DEBUG("AudioManager: Stopping voice handle=0x{:X}", handle);
        if (slot.Stream) {
            SDL_ClearAudioStream(slot.Stream);
            SetStreamPaused(slot.Stream, true);
        }
        DeactivateVoiceSlot(index);
    }
}

void AudioManager::PauseVoice(VoiceHandle handle) {
    ENGINE_CORE_TRACE_FUNC();
    if (handle == kInvalidVoiceHandle) {
        return;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        ENGINE_CORE_WARN("AudioManager::PauseVoice: Out-of-range handle 0x{:X}", handle);
        return;
    }

    auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen && !slot.UserPaused) {
        slot.UserPaused = true;
        SetStreamPaused(slot.Stream, true);
        ENGINE_CORE_DEBUG("AudioManager: Paused voice handle=0x{:X}", handle);
    }
}

void AudioManager::ResumeVoice(VoiceHandle handle) {
    ENGINE_CORE_TRACE_FUNC();
    if (handle == kInvalidVoiceHandle) {
        return;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        ENGINE_CORE_WARN("AudioManager::ResumeVoice: Out-of-range handle 0x{:X}", handle);
        return;
    }

    auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen && slot.UserPaused) {
        slot.UserPaused = false;
        SetStreamPaused(slot.Stream, IsSlotPaused(slot));
        ENGINE_CORE_DEBUG("AudioManager: Resumed voice handle=0x{:X}", handle);
    }
}

void AudioManager::SetVoiceWorldPosition(VoiceHandle handle, const glm::vec3& worldPos) {
    if (handle == kInvalidVoiceHandle) {
        return;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        ENGINE_CORE_WARN("AudioManager::SetVoiceWorldPosition: Out-of-range handle 0x{:X}", handle);
        return;
    }

    auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen) {
        slot.Params.WorldPos = worldPos;
        if (slot.Params.SpatializedXZ) {
            ApplySpatialParamsToVoice(slot, s_ListenerPos, s_ListenerRight);
        }
    }
}

bool AudioManager::IsVoicePlaying(VoiceHandle handle) noexcept {
    if (handle == kInvalidVoiceHandle) {
        return false;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        return false;
    }
    const auto& slot = s_VoicePool[index];
    return slot.Active && slot.Generation == gen && !IsSlotPaused(slot);
}

float AudioManager::GetVoiceEffectiveGain(VoiceHandle handle) noexcept {
    if (handle == kInvalidVoiceHandle) {
        return 0.0f;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        return 0.0f;
    }
    const auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen) {
        return slot.EffectiveGain;
    }
    return 0.0f;
}

float AudioManager::GetVoiceFrequencyRatio(VoiceHandle handle) noexcept {
    if (handle == kInvalidVoiceHandle) {
        return 1.0f;
    }
    std::lock_guard lock(s_AudioMutex);
    const uint32_t index = handle & kVoiceIndexMask;
    const uint32_t gen = handle >> kVoiceIndexBits;
    if (index >= s_VoicePool.size()) {
        return 1.0f;
    }
    const auto& slot = s_VoicePool[index];
    if (slot.Active && slot.Generation == gen) {
        return slot.PitchRatio;
    }
    return 1.0f;
}

uint32_t AudioManager::GetActiveVoiceCount() noexcept {
    std::lock_guard lock(s_AudioMutex);
    return static_cast<uint32_t>(s_ActiveVoiceIndices.size());
}

void AudioManager::SetListener(const glm::vec3& listenerWorldPos, const glm::vec3& listenerRightXZ) {
    std::lock_guard lock(s_AudioMutex);
    s_ListenerPos = listenerWorldPos;
    s_ListenerRight = listenerRightXZ;
}

glm::vec3 AudioManager::GetListenerPosition() noexcept {
    std::lock_guard lock(s_AudioMutex);
    return s_ListenerPos;
}

glm::vec3 AudioManager::GetListenerRight() noexcept {
    std::lock_guard lock(s_AudioMutex);
    return s_ListenerRight;
}

void AudioManager::RegisterStreamTrack(AudioStreamTrack* track) {
    ENGINE_CORE_TRACE_FUNC();
    if (!track || s_TrackRegistryDestroyed.load(std::memory_order_acquire)) {
        return;
    }
    auto& registry = GetTrackRegistry();
    if (!registry.Alive.load(std::memory_order_acquire)) {
        return;
    }
    const bool musicBusPaused =
        s_BusPaused[static_cast<size_t>(AudioBus::Master)].load(std::memory_order_acquire) ||
        s_BusPaused[static_cast<size_t>(AudioBus::Music)].load(std::memory_order_acquire);
    {
        std::lock_guard lock(registry.Mutex);
        if (std::find(registry.Tracks.begin(), registry.Tracks.end(), track) == registry.Tracks.end()) {
            registry.Tracks.push_back(track);
            ENGINE_CORE_DEBUG("AudioManager: Registered stream track (count={})", registry.Tracks.size());
        }
    }
    if (musicBusPaused) {
        track->SetBusPaused(true);
    }
}

void AudioManager::UnregisterStreamTrack(AudioStreamTrack* track) {
    ENGINE_CORE_TRACE_FUNC();
    if (!track || s_TrackRegistryDestroyed.load(std::memory_order_acquire)) {
        return;
    }
    auto& registry = GetTrackRegistry();
    if (!registry.Alive.load(std::memory_order_acquire)) {
        return;
    }
    std::unique_lock lock(registry.Mutex);
    while (registry.UpdatingTrack == track) {
        registry.TrackIdleCV.wait(lock);
    }
    registry.Tracks.erase(
        std::remove(registry.Tracks.begin(), registry.Tracks.end(), track),
        registry.Tracks.end()
    );
    ENGINE_CORE_DEBUG("AudioManager: Unregistered stream track (count={})", registry.Tracks.size());
}

SDL_AudioDeviceID AudioManager::GetPlaybackDevice() noexcept {
    std::lock_guard lock(s_AudioMutex);
    return s_PlaybackDevice;
}

float AudioManager::GetMusicBusGain() noexcept {
    return s_BusVolumes[static_cast<size_t>(AudioBus::Master)].load(std::memory_order_relaxed) *
           s_BusVolumes[static_cast<size_t>(AudioBus::Music)].load(std::memory_order_relaxed);
}

void AudioManager::EnqueueStreamingTask(std::function<void()> task) {
    if (!task) {
        ENGINE_CORE_WARN("AudioManager::EnqueueStreamingTask ignored empty task");
        return;
    }
    bool enqueued = false;
    {
        std::lock_guard qlock(s_StreamQueueMutex);
        if (s_StreamThreadRunning.load(std::memory_order_acquire)) {
            s_StreamTasks.push_back(std::move(task));
            enqueued = true;
        }
    }
    if (enqueued) {
        s_StreamCV.notify_one();
    } else {
        ENGINE_CORE_DEBUG("AudioManager::EnqueueStreamingTask executing task inline (streaming thread inactive)");
        try {
            task();
        } catch (const std::exception& e) {
            ENGINE_CORE_ERROR("AudioManager: Unhandled exception in inline streaming task: {}", e.what());
        } catch (...) {
            ENGINE_CORE_ERROR("AudioManager: Unhandled unknown exception in inline streaming task");
        }
    }
}

void AudioManager::NotifyStreamThread() noexcept {
    s_StreamCV.notify_one();
}

} // namespace Engine
