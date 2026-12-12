#include "Scripts/Sanctuary/RootAltarBehavior.h"

#include "Scripts/Progression/RunSessionManager.h"

#include <Engine/Utils/Logger.h>

namespace Sandbox {

RootAltarBehavior::RootAltarBehavior(std::string* activeRootId) : m_ActiveRootId(activeRootId) {}

const char* RootAltarBehavior::GetPromptText() const noexcept {
    return "[E] Upgrade Root";
}

bool RootAltarBehavior::Interact(Engine::Scene& /*scene*/, Engine::GameObject& /*player*/) {
    ENGINE_TRACE_FUNC();
    if (!m_ActiveRootId) {
        ENGINE_ERROR("RootAltarBehavior::Interact: ActiveRootId pointer is null");
        return false;
    }
    const bool purchased = RunSessionManager::Get().PurchaseRootRank(*m_ActiveRootId);
    if (purchased) {
        ENGINE_INFO("RootAltar: Upgraded root '{}'", *m_ActiveRootId);
    } else {
        ENGINE_DEBUG("RootAltar: Root '{}' upgrade skipped (max rank or insufficient ashes)", *m_ActiveRootId);
    }
    return purchased;
}

} // namespace Sandbox
