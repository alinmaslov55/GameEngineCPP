#include "Scripts/IInteractableBehavior.h"

namespace Sandbox {

bool IInteractableBehavior::CanInteract(Engine::Scene& /*scene*/, Engine::GameObject& /*player*/) const {
    return true;
}

} // namespace Sandbox
