#include "Scripts/Sanctuary/UmbralGateBehavior.h"

#include "Scripts/Progression/RunTransitionService.h"

#include <Engine/Utils/Logger.h>

namespace Sandbox {

const char* UmbralGateBehavior::GetPromptText() const noexcept {
    return "[E] Enter the Dark";
}

bool UmbralGateBehavior::Interact(Engine::Scene& /*scene*/, Engine::GameObject& /*player*/) {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("UmbralGate: Entering the Dark (starting new run)");
    const bool started = RunTransitionService::StartNewRun(0.45f);
    if (!started) {
        ENGINE_ERROR("UmbralGate::Interact: Failed to transition into new run");
    }
    return started;
}

} // namespace Sandbox
