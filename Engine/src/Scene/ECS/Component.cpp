#include "Engine/Scene/ECS/Component.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

void Component::Awake() {}
void Component::OnEnable() {}
void Component::OnDisable() {}
void Component::Start() {}
void Component::Update(float /*deltaTime*/) {}
void Component::FixedUpdate(float /*fixedDeltaTime*/) {}
void Component::LateUpdate(float /*deltaTime*/) {}
void Component::OnDestroy() {}
void Component::OnPoolAcquire() {}
void Component::OnPoolRelease() {}
void Component::OnCollisionEnter2D(const Collision2DInfo& /*info*/) {}
void Component::OnCollisionExit2D(GameObject* /*other*/) {}
void Component::OnTriggerEnter2D(GameObject* /*other*/) {}
void Component::OnTriggerExit2D(GameObject* /*other*/) {}

void Component::SetEnabled(bool enabled) noexcept {
    if (IsEnabled() == enabled) return;
    if (enabled) {
        m_Flags |= kFlagEnabled;
    } else {
        m_Flags &= static_cast<uint8_t>(~kFlagEnabled);
    }
    ENGINE_CORE_TRACE("Component::SetEnabled: typeID={} enabled={} on '{}'",
                      m_TypeID, enabled, m_GameObject ? m_GameObject->GetName() : "<unattached>");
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

bool Component::IsEnabled() const noexcept {
    return (m_Flags & kFlagEnabled) != 0;
}

bool Component::HasStarted() const noexcept {
    return (m_Flags & kFlagHasStarted) != 0;
}

bool Component::IsPendingRemoval() const noexcept {
    return (m_Flags & kFlagPendingRemoval) != 0;
}

bool Component::HasOverriddenStart() const noexcept {
    return (m_Flags & kFlagOverriddenStart) != 0;
}

bool Component::HasOverriddenUpdate() const noexcept {
    return (m_Flags & kFlagOverriddenUpdate) != 0;
}

bool Component::HasOverriddenFixedUpdate() const noexcept {
    return (m_Flags & kFlagOverriddenFixedUpdate) != 0;
}

bool Component::HasOverriddenLateUpdate() const noexcept {
    return (m_Flags & kFlagOverriddenLateUpdate) != 0;
}

uint16_t Component::GetTypeID() const noexcept {
    return m_TypeID;
}

uint16_t Component::GetBaseTypeID() const noexcept {
    return m_BaseTypeID;
}

GameObject* Component::GetGameObject() const noexcept {
    return m_GameObject;
}

void Component::SetStarted(bool started) noexcept {
    if (started) {
        m_Flags |= kFlagHasStarted;
    } else {
        m_Flags &= static_cast<uint8_t>(~kFlagHasStarted);
    }
}

} // namespace Engine
