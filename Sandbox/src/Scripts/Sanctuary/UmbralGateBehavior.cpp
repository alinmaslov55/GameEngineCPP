#include "Scripts/Sanctuary/UmbralGateBehavior.h"

#include "Scripts/Progression/RunTransitionService.h"

namespace Sandbox {

const char* UmbralGateBehavior::GetPromptText() const noexcept {
    return "[E] Enter the Dark";
}

bool UmbralGateBehavior::Interact(Engine::Scene& /*scene*/, Engine::GameObject& /*player*/) {
    return RunTransitionService::StartNewRun(0.45f);
}

} // namespace Sandbox
