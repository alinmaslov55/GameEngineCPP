#include "Engine/Audio/MusicDirector.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/AudioStreamTrack.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <mutex>

namespace Engine {

namespace {

struct MusicState {
    std::mutex Mutex;
    std::mutex StemPumpMutex;
    std::condition_variable StemRefillCV;

    MusicMode Mode = MusicMode::Stopped;
    CombatMusicTier CombatTier = CombatMusicTier::MediumTorchExploration;
    float TorchFuel = 1.0f;
    uint32_t NearbyEnemyCount = 0;

    float SlewRate = MusicDirector::kDefaultSlewRate;
    float CurrentTransitionSlewRate = MusicDirector::kDefaultSlewRate;
    bool InTransition = false;
    float MasterVolume = 1.0f;
    uint64_t LoadGeneration = 1;
    std::atomic<uint64_t> ActiveLoadGeneration{ 1 };
    std::atomic<bool> StemRefillPending{ false };

    // 3 Synchronized Stems
    std::array<std::shared_ptr<AudioStreamTrack>, MusicDirector::kNumStems> Stems;
    std::array<float, MusicDirector::kNumStems> StemWeights = { 0.0f, 0.0f, 0.0f };
    std::array<float, MusicDirector::kNumStems> StemTargetWeights = { 0.3f, 1.0f, 0.0f };

    // Single Track (Sanctuary Hub / Menu)
    std::unique_ptr<AudioStreamTrack> SingleTrack;
    float SingleTrackWeight = 0.0f;
    float SingleTrackTargetWeight = 0.0f;
};

MusicState& GetMusicState() {
    static MusicState state;
    return state;
}

void WaitForPendingStemRefill(MusicState& state) noexcept {
    if (!state.StemRefillPending.load(std::memory_order_acquire)) {
        return;
    }
    std::unique_lock pumpLock(state.StemPumpMutex);
    state.StemRefillCV.wait(pumpLock, [&state]() {
        return !state.StemRefillPending.load(std::memory_order_acquire);
    });
}

void EnsureInitializedLocked(MusicState& state) {
    for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
        if (!state.Stems[i]) {
            state.Stems[i] = std::make_shared<AudioStreamTrack>();
        }
    }
    if (!state.SingleTrack) {
        state.SingleTrack = std::make_unique<AudioStreamTrack>();
    }
}

CombatMusicTier EvaluateCombatTier(float torchFuel01, uint32_t nearbyEnemyCount) noexcept {
    if (torchFuel01 >= 0.80f || nearbyEnemyCount >= 6) {
        return CombatMusicTier::AshFrenzyCombat;
    }
    if (torchFuel01 < 0.25f) {
        return CombatMusicTier::PitchBlackAmbience;
    }
    return CombatMusicTier::MediumTorchExploration;
}

std::array<float, MusicDirector::kNumStems> GetTierTargetWeights(CombatMusicTier tier) noexcept {
    switch (tier) {
        case CombatMusicTier::PitchBlackAmbience:
            return { 1.0f, 0.15f, 0.0f };
        case CombatMusicTier::MediumTorchExploration:
            return { 0.3f, 1.0f, 0.0f };
        case CombatMusicTier::AshFrenzyCombat:
            return { 0.1f, 0.6f, 1.0f };
        default:
            return { 0.3f, 1.0f, 0.0f };
    }
}

void SlewWeightsInternal(MusicState& state, float unscaledDt) noexcept {
    const float rate = state.InTransition ? state.CurrentTransitionSlewRate : state.SlewRate;
    const float maxStep = rate * std::max(0.0f, unscaledDt);
    bool allTargetsReached = true;

    if (state.Mode == MusicMode::SynchronizedStems) {
        for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
            const float diff = state.StemTargetWeights[i] - state.StemWeights[i];
            if (std::abs(diff) <= maxStep) {
                state.StemWeights[i] = state.StemTargetWeights[i];
            } else if (diff > 0.0f) {
                state.StemWeights[i] += maxStep;
                allTargetsReached = false;
            } else {
                state.StemWeights[i] -= maxStep;
                allTargetsReached = false;
            }
            state.StemWeights[i] = std::clamp(state.StemWeights[i], 0.0f, 1.0f);
        }

        // Slew single track down to 0 if crossfading
        if (state.SingleTrackWeight > 0.0f) {
            state.SingleTrackWeight = std::max(0.0f, state.SingleTrackWeight - maxStep);
            if (state.SingleTrackWeight > 0.0f) {
                allTargetsReached = false;
            }
        }
        if (state.SingleTrackWeight == 0.0f && state.SingleTrack && state.SingleTrack->IsPlaying()) {
            state.SingleTrack->Pause();
        }
    } else if (state.Mode == MusicMode::SingleTrack) {
        const float diff = state.SingleTrackTargetWeight - state.SingleTrackWeight;
        if (std::abs(diff) <= maxStep) {
            state.SingleTrackWeight = state.SingleTrackTargetWeight;
        } else if (diff > 0.0f) {
            state.SingleTrackWeight += maxStep;
            allTargetsReached = false;
        } else {
            state.SingleTrackWeight -= maxStep;
            allTargetsReached = false;
        }
        state.SingleTrackWeight = std::clamp(state.SingleTrackWeight, 0.0f, 1.0f);

        for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
            if (state.StemWeights[i] > 0.0f) {
                state.StemWeights[i] = std::max(0.0f, state.StemWeights[i] - maxStep);
                if (state.StemWeights[i] > 0.0f) {
                    allTargetsReached = false;
                }
            }
            if (state.StemWeights[i] == 0.0f && state.Stems[i] && state.Stems[i]->IsPlaying()) {
                state.Stems[i]->Stop();
            }
        }
    } else if (state.Mode == MusicMode::Stopped) {
        for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
            state.StemWeights[i] = std::max(0.0f, state.StemWeights[i] - maxStep);
            if (state.StemWeights[i] > 0.0f) {
                allTargetsReached = false;
            }
            if (state.StemWeights[i] == 0.0f && state.Stems[i] && state.Stems[i]->IsPlaying()) {
                state.Stems[i]->Stop();
            }
        }
        if (state.SingleTrackWeight > 0.0f) {
            state.SingleTrackWeight = std::max(0.0f, state.SingleTrackWeight - maxStep);
            if (state.SingleTrackWeight > 0.0f) {
                allTargetsReached = false;
            }
        }
        if (state.SingleTrackWeight == 0.0f && state.SingleTrack && state.SingleTrack->IsPlaying()) {
            state.SingleTrack->Stop();
        }
    }

    if (state.InTransition && allTargetsReached) {
        state.InTransition = false;
        ENGINE_CORE_DEBUG("MusicDirector: Transition completed (mode={})", static_cast<int>(state.Mode));
    }
}

void ApplyGainsInternal(MusicState& state) noexcept {
    if (state.Mode == MusicMode::Stopped && !state.InTransition) {
        return;
    }

    const float baseGain = AudioManager::GetMusicBusGain() * state.MasterVolume;

    for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
        if (state.Stems[i] && state.Stems[i]->IsOpen()) {
            const float gain = baseGain * state.StemWeights[i];
            state.Stems[i]->SetGain(gain);
        }
    }

    if (state.SingleTrack && state.SingleTrack->IsOpen()) {
        const float gain = baseGain * state.SingleTrackWeight;
        state.SingleTrack->SetGain(gain);
    }
}

struct PendingStemRefillRequest {
    std::array<std::shared_ptr<AudioStreamTrack>, MusicDirector::kNumStems> Stems;
    uint32_t FramesToPump = 0;
    uint64_t LoadGeneration = 0;
    bool Valid = false;
};

PendingStemRefillRequest PrepareSynchronizedStemRefillLocked(MusicState& state) {
    PendingStemRefillRequest req;
    if (state.StemRefillPending.load(std::memory_order_acquire)) {
        return req;
    }

    // Keep refilling stems while all 3 are actively playing (including during crossfade/fade-out)
    for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
        if (!state.Stems[i] || !state.Stems[i]->IsOpen() || !state.Stems[i]->IsPlaying()) {
            return req;
        }
    }

    uint32_t minQueued = state.Stems[0]->GetQueuedFrames();
    for (size_t i = 1; i < MusicDirector::kNumStems; ++i) {
        minQueued = std::min(minQueued, state.Stems[i]->GetQueuedFrames());
    }

    constexpr uint32_t targetFrames = AudioStreamTrack::kDefaultTargetBufferedFrames;
    if (minQueued >= targetFrames) {
        return req;
    }

    bool expected = false;
    if (!state.StemRefillPending.compare_exchange_strong(expected, true, std::memory_order_acq_rel)) {
        return req;
    }

    const uint32_t need = targetFrames - minQueued;
    req.FramesToPump = ((need + AudioStreamTrack::kChunkFrames - 1) / AudioStreamTrack::kChunkFrames)
                       * AudioStreamTrack::kChunkFrames;
    req.Stems = state.Stems;
    req.LoadGeneration = state.LoadGeneration;
    req.Valid = true;
    return req;
}

void DispatchSynchronizedStemRefill(PendingStemRefillRequest req) {
    if (!req.Valid) {
        return;
    }

    // RAII token ensures StemRefillPending is ALWAYS cleared and StemRefillCV notified even if
    // AudioManager::Shutdown() discards queued tasks or EnqueueStreamingTask() throws.
    std::shared_ptr<MusicState> resetToken(
        &GetMusicState(),
        [](MusicState* st) noexcept {
            if (!st) return;
            {
                std::lock_guard lock(st->StemPumpMutex);
                st->StemRefillPending.store(false, std::memory_order_release);
            }
            st->StemRefillCV.notify_all();
        }
    );

    AudioManager::EnqueueStreamingTask([stems = std::move(req.Stems),
                                        framesToPump = req.FramesToPump,
                                        gen = req.LoadGeneration,
                                        resetToken = std::move(resetToken)]() {
        auto& s = GetMusicState();
        std::lock_guard pumpLock(s.StemPumpMutex);
        for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
            if (s.ActiveLoadGeneration.load(std::memory_order_acquire) != gen) {
                return;
            }
            if (!stems[i] || !stems[i]->IsOpen() || !stems[i]->IsPlaying()) {
                return;
            }
            stems[i]->PumpFrames(framesToPump);
        }
    });
}

void CommitSynchronizedStemsLocked(
    MusicState& state,
    std::array<std::shared_ptr<AudioStreamTrack>, MusicDirector::kNumStems>& stagedStems,
    float fadeInSec)
{
    ENGINE_CORE_TRACE_FUNC();
    for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
        if (state.Stems[i]) {
            state.Stems[i]->Close();
        }
        state.Stems[i] = std::move(stagedStems[i]);
    }

    state.CombatTier = EvaluateCombatTier(state.TorchFuel, state.NearbyEnemyCount);
    state.StemTargetWeights = GetTierTargetWeights(state.CombatTier);

    if (fadeInSec > 0.0f) {
        state.StemWeights.fill(0.0f);
        state.CurrentTransitionSlewRate = 1.0f / std::max(0.01f, fadeInSec);
        state.InTransition = true;
    } else {
        state.StemWeights = state.StemTargetWeights;
        if (state.SingleTrack && state.SingleTrack->IsPlaying()) {
            state.SingleTrack->Stop();
        }
        state.SingleTrackWeight = 0.0f;
        state.SingleTrackTargetWeight = 0.0f;
        state.InTransition = false;
    }

    state.Mode = MusicMode::SynchronizedStems;
    // Apply gains BEFORE Play() so streams never start at default gain 1.0 and pop
    ApplyGainsInternal(state);

    for (size_t i = 0; i < MusicDirector::kNumStems; ++i) {
        state.Stems[i]->Play();
    }
}

void CommitSingleTrackLocked(
    MusicState& state,
    std::unique_ptr<AudioStreamTrack>& stagedTrack,
    float crossfadeSec)
{
    ENGINE_CORE_TRACE_FUNC();
    if (state.SingleTrack) {
        state.SingleTrack->Close();
    }
    state.SingleTrack = std::move(stagedTrack);

    state.SingleTrackTargetWeight = 1.0f;
    if (crossfadeSec > 0.0f) {
        state.SingleTrackWeight = 0.0f;
        state.CurrentTransitionSlewRate = 1.0f / std::max(0.01f, crossfadeSec);
        state.InTransition = true;
    } else {
        state.SingleTrackWeight = 1.0f;
        for (auto& stem : state.Stems) {
            if (stem && stem->IsPlaying()) {
                stem->Stop();
            }
        }
        state.StemWeights.fill(0.0f);
        state.InTransition = false;
    }

    state.Mode = MusicMode::SingleTrack;
    // Apply gains BEFORE Play() so stream never starts at default gain 1.0 and pops
    ApplyGainsInternal(state);
    state.SingleTrack->Play();
}

} // namespace

void MusicDirector::PlaySynchronizedStems(const std::array<std::string, kNumStems>& oggFilepaths, float fadeInSec) {
    ENGINE_CORE_TRACE_FUNC();
    if (!AudioManager::IsInitialized()) {
        AudioManager::Init();
    }

    auto& state = GetMusicState();
    uint64_t loadGen = 0;
    SDL_AudioDeviceID deviceId = 0;
    {
        std::lock_guard lock(state.Mutex);
        EnsureInitializedLocked(state);
        loadGen = ++state.LoadGeneration;
        state.ActiveLoadGeneration.store(loadGen, std::memory_order_release);
        deviceId = AudioManager::GetPlaybackDevice();

        state.CombatTier = EvaluateCombatTier(state.TorchFuel, state.NearbyEnemyCount);
        state.StemTargetWeights = GetTierTargetWeights(state.CombatTier);
        if (fadeInSec > 0.0f) {
            state.StemWeights.fill(0.0f);
            state.CurrentTransitionSlewRate = 1.0f / std::max(0.01f, fadeInSec);
            state.InTransition = true;
        } else {
            state.StemWeights = state.StemTargetWeights;
            state.InTransition = false;
        }
        state.Mode = MusicMode::SynchronizedStems;
    }

    AudioManager::EnqueueStreamingTask([oggFilepaths, fadeInSec, loadGen, deviceId]() {
        std::array<std::shared_ptr<AudioStreamTrack>, kNumStems> staged;
        for (size_t i = 0; i < kNumStems; ++i) {
            if (GetMusicState().ActiveLoadGeneration.load(std::memory_order_acquire) != loadGen) {
                ENGINE_CORE_DEBUG("MusicDirector: Cancelled superseded stem load (gen={})", loadGen);
                return;
            }
            staged[i] = std::make_shared<AudioStreamTrack>();
            if (!staged[i]->OpenFile(oggFilepaths[i], /*loop=*/true)) {
                ENGINE_CORE_ERROR("MusicDirector: Failed to open stem {} ('{}')", i, oggFilepaths[i]);
                return;
            }
            staged[i]->SetAutoUpdate(false);
            if (deviceId != 0) {
                staged[i]->AttachDevice(deviceId);
            }
            staged[i]->SeekToStart();
            staged[i]->PumpFrames(AudioStreamTrack::kDefaultTargetBufferedFrames);
        }

        auto& s = GetMusicState();
        std::lock_guard lock(s.Mutex);
        if (s.LoadGeneration != loadGen) {
            ENGINE_CORE_DEBUG("MusicDirector: Discarded superseded stem load before commit (gen={})", loadGen);
            return;
        }
        CommitSynchronizedStemsLocked(s, staged, fadeInSec);
        ENGINE_CORE_INFO("MusicDirector: Started 3 synchronized stems in tier {}", static_cast<int>(s.CombatTier));
    });
}

void MusicDirector::PlaySynchronizedStemsFromMemory(
    const std::array<std::span<const uint8_t>, kNumStems>& oggBuffers,
    float fadeInSec,
    const std::array<std::string, kNumStems>& debugNames)
{
    ENGINE_CORE_TRACE_FUNC();
    if (!AudioManager::IsInitialized()) {
        AudioManager::Init();
    }

    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    ++state.LoadGeneration;
    state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
    EnsureInitializedLocked(state);
    const SDL_AudioDeviceID deviceId = AudioManager::GetPlaybackDevice();

    std::array<std::shared_ptr<AudioStreamTrack>, kNumStems> staged;
    for (size_t i = 0; i < kNumStems; ++i) {
        staged[i] = std::make_shared<AudioStreamTrack>();
        if (!staged[i]->OpenMemory(oggBuffers[i], /*loop=*/true, debugNames[i])) {
            ENGINE_CORE_ERROR("MusicDirector: Failed to open stem {} from memory ('{}')", i, debugNames[i]);
            return;
        }
        staged[i]->SetAutoUpdate(false);
        if (deviceId != 0) {
            staged[i]->AttachDevice(deviceId);
        }
        staged[i]->SeekToStart();
        staged[i]->PumpFrames(AudioStreamTrack::kDefaultTargetBufferedFrames);
    }

    CommitSynchronizedStemsLocked(state, staged, fadeInSec);
    ENGINE_CORE_INFO("MusicDirector: Started 3 synchronized memory stems in tier {}", static_cast<int>(state.CombatTier));
}

void MusicDirector::PlaySingleTrack(const std::string& oggFilepath, float crossfadeSec) {
    ENGINE_CORE_TRACE_FUNC();
    if (!AudioManager::IsInitialized()) {
        AudioManager::Init();
    }

    auto& state = GetMusicState();
    uint64_t loadGen = 0;
    SDL_AudioDeviceID deviceId = 0;
    {
        std::lock_guard lock(state.Mutex);
        EnsureInitializedLocked(state);
        loadGen = ++state.LoadGeneration;
        state.ActiveLoadGeneration.store(loadGen, std::memory_order_release);
        deviceId = AudioManager::GetPlaybackDevice();

        state.SingleTrackTargetWeight = 1.0f;
        if (crossfadeSec > 0.0f) {
            state.SingleTrackWeight = 0.0f;
            state.CurrentTransitionSlewRate = 1.0f / std::max(0.01f, crossfadeSec);
            state.InTransition = true;
        } else {
            state.SingleTrackWeight = 1.0f;
            state.InTransition = false;
        }
        state.Mode = MusicMode::SingleTrack;
    }

    AudioManager::EnqueueStreamingTask([oggFilepath, crossfadeSec, loadGen, deviceId]() {
        auto staged = std::make_unique<AudioStreamTrack>();
        if (!staged->OpenFile(oggFilepath, /*loop=*/true)) {
            ENGINE_CORE_ERROR("MusicDirector: Failed to open single track '{}'", oggFilepath);
            return;
        }
        staged->SetAutoUpdate(true);
        if (deviceId != 0) {
            staged->AttachDevice(deviceId);
        }
        staged->SeekToStart();

        auto& s = GetMusicState();
        std::lock_guard lock(s.Mutex);
        if (s.LoadGeneration != loadGen) {
            ENGINE_CORE_DEBUG("MusicDirector: Discarded superseded single track '{}' before commit (gen={})",
                              oggFilepath, loadGen);
            return;
        }
        CommitSingleTrackLocked(s, staged, crossfadeSec);
        ENGINE_CORE_INFO("MusicDirector: Playing single track '{}'", oggFilepath);
    });
}

void MusicDirector::PlaySingleTrackFromMemory(std::span<const uint8_t> oggBuffer,
                                              float crossfadeSec,
                                              const std::string& debugName)
{
    ENGINE_CORE_TRACE_FUNC();
    if (!AudioManager::IsInitialized()) {
        AudioManager::Init();
    }

    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    ++state.LoadGeneration;
    state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
    EnsureInitializedLocked(state);
    const SDL_AudioDeviceID deviceId = AudioManager::GetPlaybackDevice();

    auto staged = std::make_unique<AudioStreamTrack>();
    if (!staged->OpenMemory(oggBuffer, /*loop=*/true, debugName)) {
        ENGINE_CORE_ERROR("MusicDirector: Failed to open single track from memory '{}'", debugName);
        return;
    }
    staged->SetAutoUpdate(true);
    if (deviceId != 0) {
        staged->AttachDevice(deviceId);
    }
    staged->SeekToStart();

    CommitSingleTrackLocked(state, staged, crossfadeSec);
    ENGINE_CORE_INFO("MusicDirector: Playing single memory track '{}'", debugName);
}

void MusicDirector::UpdateCombatState(float torchFuel01, uint32_t nearbyEnemyCount, float unscaledDt) {
    auto& state = GetMusicState();
    PendingStemRefillRequest refillReq;
    {
        std::lock_guard lock(state.Mutex);
        state.TorchFuel = std::clamp(torchFuel01, 0.0f, 1.0f);
        state.NearbyEnemyCount = nearbyEnemyCount;

#ifndef NDEBUG
        const CombatMusicTier prevTier = state.CombatTier;
#endif
        state.CombatTier = EvaluateCombatTier(state.TorchFuel, state.NearbyEnemyCount);
#ifndef NDEBUG
        if (state.CombatTier != prevTier) {
            ENGINE_CORE_DEBUG("MusicDirector: Combat tier transitioned {} -> {} (fuel={:.2f}, enemies={})",
                              static_cast<int>(prevTier), static_cast<int>(state.CombatTier),
                              state.TorchFuel, state.NearbyEnemyCount);
        }
#endif
        if (state.Mode == MusicMode::SynchronizedStems) {
            state.StemTargetWeights = GetTierTargetWeights(state.CombatTier);
        }

        SlewWeightsInternal(state, unscaledDt);
        ApplyGainsInternal(state);
        refillReq = PrepareSynchronizedStemRefillLocked(state);
    }
    DispatchSynchronizedStemRefill(std::move(refillReq));
}

void MusicDirector::Update(float unscaledDt) {
    auto& state = GetMusicState();
    PendingStemRefillRequest refillReq;
    {
        std::lock_guard lock(state.Mutex);
        SlewWeightsInternal(state, unscaledDt);
        ApplyGainsInternal(state);
        refillReq = PrepareSynchronizedStemRefillLocked(state);
    }
    DispatchSynchronizedStemRefill(std::move(refillReq));
}

void MusicDirector::Stop(float fadeOutSec) {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("MusicDirector: Stopping music (fadeOutSec={:.2f})", fadeOutSec);
    auto& state = GetMusicState();
    if (fadeOutSec <= 0.0f) {
        {
            std::lock_guard lock(state.Mutex);
            ++state.LoadGeneration;
            state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
        }
        WaitForPendingStemRefill(state);

        std::lock_guard lock(state.Mutex);
        ++state.LoadGeneration;
        state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
        state.StemWeights.fill(0.0f);
        state.StemTargetWeights.fill(0.0f);
        state.SingleTrackWeight = 0.0f;
        state.SingleTrackTargetWeight = 0.0f;
        for (auto& stem : state.Stems) {
            if (stem) {
                stem->Stop();
            }
        }
        if (state.SingleTrack) {
            state.SingleTrack->Stop();
        }
        state.InTransition = false;
        state.Mode = MusicMode::Stopped;
        ApplyGainsInternal(state);
        return;
    }

    std::lock_guard lock(state.Mutex);
    ++state.LoadGeneration;
    state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
    state.StemTargetWeights.fill(0.0f);
    state.SingleTrackTargetWeight = 0.0f;
    state.CurrentTransitionSlewRate = 1.0f / std::max(0.01f, fadeOutSec);
    state.InTransition = true;
    state.Mode = MusicMode::Stopped;
    ApplyGainsInternal(state);
}

void MusicDirector::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Shutting down MusicDirector...");
    auto& state = GetMusicState();
    {
        std::lock_guard lock(state.Mutex);
        ++state.LoadGeneration;
        state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
    }
    WaitForPendingStemRefill(state);

    std::lock_guard lock(state.Mutex);
    ++state.LoadGeneration;
    state.ActiveLoadGeneration.store(state.LoadGeneration, std::memory_order_release);
    for (auto& stem : state.Stems) {
        if (stem) {
            stem->Close();
            stem.reset();
        }
    }
    if (state.SingleTrack) {
        state.SingleTrack->Close();
        state.SingleTrack.reset();
    }

    state.Mode = MusicMode::Stopped;
    state.CombatTier = CombatMusicTier::MediumTorchExploration;
    state.StemWeights.fill(0.0f);
    state.StemTargetWeights.fill(0.0f);
    state.SingleTrackWeight = 0.0f;
    state.SingleTrackTargetWeight = 0.0f;
    state.TorchFuel = 1.0f;
    state.NearbyEnemyCount = 0;
    state.SlewRate = kDefaultSlewRate;
    state.CurrentTransitionSlewRate = kDefaultSlewRate;
    state.InTransition = false;
    state.MasterVolume = 1.0f;
    ENGINE_CORE_INFO("MusicDirector shut down");
}

MusicMode MusicDirector::GetMode() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.Mode;
}

CombatMusicTier MusicDirector::GetCombatTier() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.CombatTier;
}

float MusicDirector::GetTorchFuel() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.TorchFuel;
}

uint32_t MusicDirector::GetNearbyEnemyCount() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.NearbyEnemyCount;
}

float MusicDirector::GetStemWeight(size_t stemIndex) noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    if (stemIndex >= kNumStems) {
        return 0.0f;
    }
    return state.StemWeights[stemIndex];
}

float MusicDirector::GetStemTargetWeight(size_t stemIndex) noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    if (stemIndex >= kNumStems) {
        return 0.0f;
    }
    return state.StemTargetWeights[stemIndex];
}

float MusicDirector::GetStemGain(size_t stemIndex) noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    if (stemIndex >= kNumStems || !state.Stems[stemIndex]) {
        return 0.0f;
    }
    return state.Stems[stemIndex]->GetGain();
}

uint64_t MusicDirector::GetStemFrame(size_t stemIndex) noexcept {
    auto& state = GetMusicState();
    WaitForPendingStemRefill(state);
    std::lock_guard lock(state.Mutex);
    if (stemIndex >= kNumStems || !state.Stems[stemIndex]) {
        return 0u;
    }
    return state.Stems[stemIndex]->GetCurrentFrame();
}

float MusicDirector::GetSingleTrackWeight() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.SingleTrackWeight;
}

float MusicDirector::GetSingleTrackGain() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    if (!state.SingleTrack) {
        return 0.0f;
    }
    return state.SingleTrack->GetGain();
}

bool MusicDirector::IsPlayingStems() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.Mode == MusicMode::SynchronizedStems;
}

bool MusicDirector::IsPlayingSingleTrack() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.Mode == MusicMode::SingleTrack;
}

void MusicDirector::SetSlewRate(float rate) noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    state.SlewRate = std::max(0.01f, rate);
    ENGINE_CORE_DEBUG("MusicDirector: SlewRate set to {:.3f}", state.SlewRate);
}

float MusicDirector::GetSlewRate() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.SlewRate;
}

void MusicDirector::SetMasterMusicVolume(float volume01) noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    state.MasterVolume = std::clamp(volume01, 0.0f, 1.0f);
    ApplyGainsInternal(state);
    ENGINE_CORE_DEBUG("MusicDirector: MasterMusicVolume set to {:.3f}", state.MasterVolume);
}

float MusicDirector::GetMasterMusicVolume() noexcept {
    auto& state = GetMusicState();
    std::lock_guard lock(state.Mutex);
    return state.MasterVolume;
}

} // namespace Engine
