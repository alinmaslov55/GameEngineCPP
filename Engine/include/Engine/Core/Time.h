#ifndef CORE_TIME_H
#define CORE_TIME_H

#include <cstdint>

namespace Engine {
class Time {
public:
    static void Init();
    static void Update();

    [[nodiscard]] static float GetDeltaTime() noexcept;
    [[nodiscard]] static float GetUnscaledDeltaTime() noexcept;
    [[nodiscard]] static float GetTotalTime() noexcept;
    [[nodiscard]] static float GetUnscaledTotalTime() noexcept;
    [[nodiscard]] static uint64_t GetFrameCount() noexcept;

    static void SetTimeScale(float scale) noexcept;
    [[nodiscard]] static float GetTimeScale() noexcept;
    [[nodiscard]] static float GetBaseTimeScale() noexcept;

    static void SetFixedDeltaTime(float fixedDt) noexcept;
    [[nodiscard]] static float GetFixedDeltaTime() noexcept;

    static void TriggerHitStop(float unscaledDurationSeconds, float hitScale = 0.02f) noexcept;
    [[nodiscard]] static bool IsInHitStop() noexcept;

    // Testing helper for deterministic time simulation in test suites
    static void SetMockDeltaTime(float dt) noexcept;
    static void Reset() noexcept;

private:
    static float s_DeltaTime;
    static float s_UnscaledDeltaTime;
    static float s_TotalTime;
    static float s_UnscaledTotalTime;
    static float s_TimeScale;
    static float s_FixedDeltaTime;

    static float s_HitStopTimer;
    static float s_HitStopTimeScale;
    static float s_PreHitStopTimeScale;

    static float s_MockDeltaTime;
    static bool s_UseMockDeltaTime;
    static uint64_t s_LastFrameTime;
    static uint64_t s_FrameCount;
    static double s_InvPerfFreq;
};
} // namespace Engine

#endif // CORE_TIME_H
