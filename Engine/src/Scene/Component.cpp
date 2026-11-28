#include "Engine/Scene/Component.h"
#include "Engine/Scene/GameObject.h"

namespace Engine {

void Component::SetEnabled(bool enabled) noexcept {
    if (IsEnabled() == enabled) return;
    if (enabled) {
        m_Flags |= kFlagEnabled;
    } else {
        m_Flags &= static_cast<uint8_t>(~kFlagEnabled);
    }
    if (m_GameObject && m_GameObject->IsActiveInHierarchy()) {
        if (enabled) {
            OnEnable();
        } else {
            OnDisable();
        }
    }
    if (m_GameObject) {
        m_GameObject->SyncComponentPhaseRegistration(this);
    }
}

} // namespace Engine
