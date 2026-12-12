#ifndef SANDBOX_SIMULATION_PAUSE_STACK_H
#define SANDBOX_SIMULATION_PAUSE_STACK_H

namespace Sandbox::UI {

/// @brief Ref-counted simulation pause stack synchronizing TimeScale, Input gating, and Audio buses/ducking.
class SimulationPauseStack {
public:
    static constexpr float kPauseMusicDuckMultiplier = 0.45f;

    static void Acquire() noexcept;
    static void Release() noexcept;
    static void Reset() noexcept;
    [[nodiscard]] static int GetDepth() noexcept;

private:
    static int s_Depth;
    static float s_SavedBaseTimeScale;
    static float s_SavedMasterMusicVolume;
};

} // namespace Sandbox::UI

#endif // SANDBOX_SIMULATION_PAUSE_STACK_H
