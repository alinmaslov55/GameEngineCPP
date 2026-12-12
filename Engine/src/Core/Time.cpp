#include "Engine/Core/Time.h"
#include "Engine/Utils/Logger.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace Engine {

float Time::s_DeltaTime = 0.0f;
float Time::s_UnscaledDeltaTime = 0.0f;
float Time::s_TotalTime = 0.0f;
float Time::s_UnscaledTotalTime = 0.0f;
float Time::s_TimeScale = 1.0f;
float Time::s_FixedDeltaTime = 1.0f / 60.0f;

float Time::s_HitStopTimer = 0.0f;
float Time::s_HitStopTimeScale = 0.02f;
float Time::s_PreHitStopTimeScale = 1.0f;

float Time::s_MockDeltaTime = 0.0f;
bool Time::s_UseMockDeltaTime = false;
uint64_t Time::s_LastFrameTime = 0;
uint64_t Time::s_FrameCount = 0;
double Time::s_InvPerfFreq = 0.0;

void Time::Init() {
    ENGINE_CORE_TRACE_FUNC();
    const uint64_t freq = SDL_GetPerformanceFrequency();
    if (freq == 0) {
        ENGINE_CORE_WARN("Time::Init: SDL_GetPerformanceFrequency returned 0");
    }
    s_InvPerfFreq = (freq > 0) ? (1.0 / static_cast<double>(freq)) : 0.0;
    s_LastFrameTime = SDL_GetPerformanceCounter();
    s_DeltaTime = 0.0f;
    s_UnscaledDeltaTime = 0.0f;
    s_TotalTime = 0.0f;
    s_UnscaledTotalTime = 0.0f;
    s_TimeScale = 1.0f;
    s_FixedDeltaTime = 1.0f / 60.0f;
    s_HitStopTimer = 0.0f;
    s_HitStopTimeScale = 0.02f;
    s_PreHitStopTimeScale = 1.0f;
    s_MockDeltaTime = 0.0f;
    s_UseMockDeltaTime = false;
    s_FrameCount = 0;
    ENGINE_CORE_INFO("Time system initialized");
}

float Time::GetDeltaTime() noexcept {
    return s_DeltaTime;
}

float Time::GetUnscaledDeltaTime() noexcept {
    return s_UnscaledDeltaTime;
}

float Time::GetTotalTime() noexcept {
    return s_TotalTime;
}

float Time::GetUnscaledTotalTime() noexcept {
    return s_UnscaledTotalTime;
}

uint64_t Time::GetFrameCount() noexcept {
    return s_FrameCount;
}

void Time::SetTimeScale(float scale) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(scale)) {
        ENGINE_CORE_WARN("Time::SetTimeScale ignored non-finite scale {}", scale);
        return;
    }
    const float clamped = std::clamp(scale, 0.0f, 4.0f);
    if (clamped != scale) {
        ENGINE_CORE_WARN("Time::SetTimeScale clamped {} -> {}", scale, clamped);
    } else {
        ENGINE_CORE_DEBUG("Time::SetTimeScale set to {:.3f}", clamped);
    }
    s_TimeScale = clamped;
    if (clamped > 0.0f) {
        s_PreHitStopTimeScale = clamped;
    }
}

float Time::GetTimeScale() noexcept {
    if (s_TimeScale == 0.0f) {
        return 0.0f;
    }
    return (s_HitStopTimer > 0.0f) ? s_HitStopTimeScale : s_TimeScale;
}

float Time::GetBaseTimeScale() noexcept {
    return s_TimeScale;
}

void Time::SetFixedDeltaTime(float fixedDt) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(fixedDt) || fixedDt <= 0.0001f) {
        ENGINE_CORE_WARN("Time::SetFixedDeltaTime ignored invalid value {}", fixedDt);
        return;
    }
    s_FixedDeltaTime = fixedDt;
    ENGINE_CORE_DEBUG("Time::SetFixedDeltaTime set to {:.5f}s", fixedDt);
}

float Time::GetFixedDeltaTime() noexcept {
    return s_FixedDeltaTime;
}

void Time::TriggerHitStop(float unscaledDurationSeconds, float hitScale) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(unscaledDurationSeconds) || !std::isfinite(hitScale) || unscaledDurationSeconds <= 0.0f) {
        ENGINE_CORE_WARN("Time::TriggerHitStop ignored non-positive or invalid duration/scale {} / {}",
                         unscaledDurationSeconds, hitScale);
        return;
    }
    const float validHitScale = std::clamp(hitScale, 0.0f, 4.0f);
    if (s_HitStopTimer <= 0.0f) {
        if (s_TimeScale > 0.0f) {
            s_PreHitStopTimeScale = s_TimeScale;
        }
        s_HitStopTimer = unscaledDurationSeconds;
        s_HitStopTimeScale = validHitScale;
    } else {
        // Extend duration if new request is longer; apply strongest freeze scale
        s_HitStopTimer = std::max(s_HitStopTimer, unscaledDurationSeconds);
        s_HitStopTimeScale = std::min(s_HitStopTimeScale, validHitScale);
    }
    ENGINE_CORE_DEBUG("Time::TriggerHitStop active for {:.3f}s at scale {:.3f}",
                      s_HitStopTimer, s_HitStopTimeScale);
}

bool Time::IsInHitStop() noexcept {
    return s_HitStopTimer > 0.0f;
}

void Time::SetMockDeltaTime(float dt) noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(dt) || dt < 0.0f) {
        s_MockDeltaTime = 0.0f;
        s_UseMockDeltaTime = false;
        ENGINE_CORE_WARN("Time::SetMockDeltaTime disabled with invalid dt {}", dt);
        return;
    }
    s_MockDeltaTime = dt;
    s_UseMockDeltaTime = true;
    ENGINE_CORE_DEBUG("Time::SetMockDeltaTime enabled={} (dt={:.5f}s)", s_UseMockDeltaTime, dt);
}

void Time::Reset() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    s_DeltaTime = 0.0f;
    s_UnscaledDeltaTime = 0.0f;
    s_TotalTime = 0.0f;
    s_UnscaledTotalTime = 0.0f;
    s_TimeScale = 1.0f;
    s_FixedDeltaTime = 1.0f / 60.0f;
    s_HitStopTimer = 0.0f;
    s_HitStopTimeScale = 0.02f;
    s_PreHitStopTimeScale = 1.0f;
    s_MockDeltaTime = 0.0f;
    s_UseMockDeltaTime = false;
    s_LastFrameTime = SDL_GetPerformanceCounter();
    s_FrameCount = 0;
    ENGINE_CORE_DEBUG("Time system reset");
}

void Time::Update() {
    ++s_FrameCount;
    float rawDelta = 0.0f;
    if (s_UseMockDeltaTime) {
        rawDelta = s_MockDeltaTime;
    } else {
        uint64_t currentFrameTime = SDL_GetPerformanceCounter();
        if (s_InvPerfFreq <= 0.0) {
            const uint64_t freq = SDL_GetPerformanceFrequency();
            s_InvPerfFreq = (freq > 0) ? (1.0 / static_cast<double>(freq)) : 0.0;
        }
        rawDelta = static_cast<float>(static_cast<double>(currentFrameTime - s_LastFrameTime) * s_InvPerfFreq);
        s_LastFrameTime = currentFrameTime;
    }

    // Clamp frame delta to [0.0s, 0.10s] to prevent spiral-of-death on extreme hitches and reject invalid values
    if (!std::isfinite(rawDelta) || rawDelta < 0.0f) {
        ENGINE_CORE_WARN("Time::Update: Invalid rawDelta ({}), clamping to 0.0", rawDelta);
        rawDelta = 0.0f;
    } else if (rawDelta > 0.10f) {
        ENGINE_CORE_TRACE("Time::Update clamped rawDelta {:.4f}s -> 0.1000s", rawDelta);
        rawDelta = 0.10f;
    }
    s_UnscaledDeltaTime = rawDelta;
    s_UnscaledTotalTime += rawDelta;

    // Decay hit-stop if active using unscaled delta time (only when not paused)
    float effectiveTimeScale = s_TimeScale;
    if (s_HitStopTimer > 0.0f) {
        if (s_TimeScale == 0.0f) {
            effectiveTimeScale = 0.0f;
            // Freeze hit-stop timer while paused
        } else {
            effectiveTimeScale = s_HitStopTimeScale;
            s_HitStopTimer -= rawDelta;
            if (s_HitStopTimer <= 0.0f) {
                s_HitStopTimer = 0.0f;
                // Restore previous time scale
                s_TimeScale = s_PreHitStopTimeScale;
                ENGINE_CORE_DEBUG("Time: Hit-stop expired; restored timeScale to {:.3f}", s_TimeScale);
            }
        }
    }

    s_DeltaTime = s_UnscaledDeltaTime * effectiveTimeScale;
    s_TotalTime += s_DeltaTime;
}

} // namespace Engine
