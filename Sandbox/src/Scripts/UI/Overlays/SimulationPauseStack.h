#ifndef SANDBOX_SIMULATION_PAUSE_STACK_H
#define SANDBOX_SIMULATION_PAUSE_STACK_H

namespace Sandbox::UI {

/// @brief Ref-counted simulation pause stack preventing overlapping overlays from clobbering TimeScale.
class SimulationPauseStack {
public:
    static void Acquire() noexcept;
    static void Release() noexcept;
    static void Reset() noexcept;
    [[nodiscard]] static int GetDepth() noexcept;

private:
    static int s_Depth;
    static float s_SavedBaseTimeScale;
};

} // namespace Sandbox::UI

#endif // SANDBOX_SIMULATION_PAUSE_STACK_H
