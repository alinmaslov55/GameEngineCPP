#include "Scripts/Sanctuary/RootAltarBehavior.h"

#include "Scripts/Progression/RunSessionManager.h"

namespace Sandbox {

RootAltarBehavior::RootAltarBehavior(std::string* activeRootId) : m_ActiveRootId(activeRootId) {}

const char* RootAltarBehavior::GetPromptText() const noexcept {
    return "[E] Upgrade Root";
}

bool RootAltarBehavior::Interact(Engine::Scene& /*scene*/, Engine::GameObject& /*player*/) {
    if (!m_ActiveRootId) {
        return false;
    }
    return RunSessionManager::Get().PurchaseRootRank(*m_ActiveRootId);
}

} // namespace Sandbox
