#include "Scripts/UI/Overlays/SimulationPauseStack.h"

#include <Engine/Core/Time.h>

namespace Sandbox::UI {

int SimulationPauseStack::s_Depth = 0;
float SimulationPauseStack::s_SavedBaseTimeScale = 1.0f;

void SimulationPauseStack::Acquire() noexcept {
    if (s_Depth == 0) {
        s_SavedBaseTimeScale = Engine::Time::GetBaseTimeScale();
        Engine::Time::SetTimeScale(0.0f);
    }
    ++s_Depth;
}

void SimulationPauseStack::Release() noexcept {
    if (s_Depth <= 0) {
        return;
    }
    --s_Depth;
    if (s_Depth == 0) {
        Engine::Time::SetTimeScale(s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f);
    }
}

void SimulationPauseStack::Reset() noexcept {
    if (s_Depth > 0) {
        Engine::Time::SetTimeScale(s_SavedBaseTimeScale > 0.0f ? s_SavedBaseTimeScale : 1.0f);
    }
    s_Depth = 0;
}

int SimulationPauseStack::GetDepth() noexcept {
    return s_Depth;
}

} // namespace Sandbox::UI
