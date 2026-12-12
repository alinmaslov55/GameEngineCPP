#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void StatusEffectsComponent::ResetAll() noexcept {
    ENGINE_TRACE_FUNC();
    InvulnTimer = 0.0f;
    BurnTimer = 0.0f;
    BurnDPS = 0.0f;
    BlindTimer = 0.0f;
    StunTimer = 0.0f;
    StasisTimer = 0.0f;
    m_PendingBurnDamage = 0.0f;
    m_AccumulatedBurnDamage = 0.0f;
    m_BurnTickTimer = 0.0f;
    m_SpreadTimer = 0.0f;
    ApplyStasisVisuals(false);
}

void StatusEffectsComponent::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    ResetAll();
}

void StatusEffectsComponent::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    ResetAll();
}

void StatusEffectsComponent::OnDestroy() {
    ENGINE_TRACE_FUNC();
    if (StasisTimer > 0.0f) {
        ENGINE_DEBUG("StatusEffectsComponent::OnDestroy clearing active stasis on '{}'",
                     GetGameObject() ? GetGameObject()->GetName() : "<null>");
        ApplyStasisVisuals(false);
        StasisTimer = 0.0f;
    }
}

void StatusEffectsComponent::SetInvulnerable(float durationSec) noexcept {
    ENGINE_TRACE_FUNC();
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        InvulnTimer = std::max(InvulnTimer, durationSec);
        ENGINE_DEBUG("Applied invulnerability ({:.2f}s, timer={:.2f}s) to '{}'",
                     durationSec, InvulnTimer, GetGameObject() ? GetGameObject()->GetName() : "<null>");
    } else {
        ENGINE_WARN("SetInvulnerable ignored invalid duration={:.2f}", durationSec);
    }
}

void StatusEffectsComponent::ApplyBurn(float durationSec, float dps) noexcept {
    ENGINE_TRACE_FUNC();
    if (std::isfinite(durationSec) && durationSec > 0.0f && std::isfinite(dps) && dps > 0.0f) {
        BurnTimer = std::max(BurnTimer, durationSec);
        BurnDPS = std::max(BurnDPS, dps);
        ENGINE_DEBUG("Applied burn ({:.2f}s @ {:.1f} DPS) to '{}'",
                     BurnTimer, BurnDPS, GetGameObject() ? GetGameObject()->GetName() : "<null>");
    } else {
        ENGINE_WARN("ApplyBurn ignored invalid duration={:.2f} or dps={:.2f}", durationSec, dps);
    }
}

void StatusEffectsComponent::ApplyBlind(float durationSec) noexcept {
    ENGINE_TRACE_FUNC();
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        BlindTimer = std::max(BlindTimer, durationSec);
        ENGINE_DEBUG("Applied blind ({:.2f}s, timer={:.2f}s) to '{}'",
                     durationSec, BlindTimer, GetGameObject() ? GetGameObject()->GetName() : "<null>");
    } else {
        ENGINE_WARN("ApplyBlind ignored invalid duration={:.2f}", durationSec);
    }
}

void StatusEffectsComponent::ApplyStun(float durationSec) noexcept {
    ENGINE_TRACE_FUNC();
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        StunTimer = std::max(StunTimer, durationSec);
        ENGINE_DEBUG("Applied stun ({:.2f}s, timer={:.2f}s) to '{}'",
                     durationSec, StunTimer, GetGameObject() ? GetGameObject()->GetName() : "<null>");
    } else {
        ENGINE_WARN("ApplyStun ignored invalid duration={:.2f}", durationSec);
    }
}

void StatusEffectsComponent::ApplyStasis(float durationSec) noexcept {
    ENGINE_TRACE_FUNC();
    if (!std::isfinite(durationSec) || durationSec <= 0.0f) {
        ENGINE_WARN("ApplyStasis ignored invalid duration={:.2f}", durationSec);
        return;
    }
    StasisTimer = (StasisTimer > 0.0f) ? std::max(StasisTimer, durationSec) : durationSec;
    ApplyStasisVisuals(true);
    ENGINE_DEBUG("Applied stasis ({:.2f}s, timer={:.2f}s) to '{}'",
                 durationSec, StasisTimer, GetGameObject() ? GetGameObject()->GetName() : "<null>");
}

bool StatusEffectsComponent::IsInvulnerable() const noexcept {
    return InvulnTimer > 0.0f;
}

bool StatusEffectsComponent::IsBurning() const noexcept {
    return BurnTimer > 0.0f && BurnDPS > 0.0f;
}

bool StatusEffectsComponent::IsBlinded() const noexcept {
    return BlindTimer > 0.0f;
}

bool StatusEffectsComponent::IsStunned() const noexcept {
    return StunTimer > 0.0f;
}

bool StatusEffectsComponent::IsStasisFrozen() const noexcept {
    return StasisTimer > 0.0f;
}

float StatusEffectsComponent::ConsumePendingBurnDamage() noexcept {
    const float dmg = m_PendingBurnDamage;
    m_PendingBurnDamage = 0.0f;
    return dmg;
}

void StatusEffectsComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("StatusEffectsComponent::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f) {
        return;
    }
    if (InvulnTimer > 0.0f) {
        InvulnTimer = std::max(0.0f, InvulnTimer - deltaTime);
        if (InvulnTimer <= 0.0f) {
            ENGINE_DEBUG("Invulnerability expired on '{}'", GetGameObject() ? GetGameObject()->GetName() : "<null>");
        }
    }
    if (BlindTimer > 0.0f) {
        BlindTimer = std::max(0.0f, BlindTimer - deltaTime);
        if (BlindTimer <= 0.0f) {
            ENGINE_DEBUG("Blind expired on '{}'", GetGameObject() ? GetGameObject()->GetName() : "<null>");
        }
    }
    if (StunTimer > 0.0f) {
        StunTimer = std::max(0.0f, StunTimer - deltaTime);
        if (StunTimer <= 0.0f) {
            ENGINE_DEBUG("Stun expired on '{}'", GetGameObject() ? GetGameObject()->GetName() : "<null>");
        }
    }
    if (StasisTimer > 0.0f) {
        StasisTimer = std::max(0.0f, StasisTimer - deltaTime);
        if (StasisTimer <= 0.0f) {
            ReleaseStasis();
        }
    }
    if (BurnTimer > 0.0f) {
        const float activeDt = std::min(deltaTime, BurnTimer);
        BurnTimer = std::max(0.0f, BurnTimer - deltaTime);
        if (BurnDPS > 0.0f) {
            m_AccumulatedBurnDamage += BurnDPS * activeDt;
            m_BurnTickTimer += activeDt;
            if (m_BurnTickTimer >= BurnTickInterval) {
                m_BurnTickTimer -= BurnTickInterval;
                m_PendingBurnDamage += m_AccumulatedBurnDamage;
                m_AccumulatedBurnDamage = 0.0f;
            }
        }
        if (BurnTimer <= 0.0f) {
            if (m_AccumulatedBurnDamage > 0.0f) {
                m_PendingBurnDamage += m_AccumulatedBurnDamage;
                m_AccumulatedBurnDamage = 0.0f;
            }
            m_BurnTickTimer = 0.0f;
            BurnDPS = 0.0f;
            m_SpreadTimer = 0.0f;
            ENGINE_DEBUG("Burn expired on '{}'", GetGameObject() ? GetGameObject()->GetName() : "<null>");
        } else {
            m_SpreadTimer += deltaTime;
            if (m_SpreadTimer >= BurnSpreadInterval) {
                m_SpreadTimer = 0.0f;
                if (auto* go = GetGameObject()) {
                    if (auto* scene = go->GetScene()) {
                        const glm::vec3 pos = go->GetTransform()->GetWorldPosition();
                        scene->IgniteAtXZ({ pos.x, pos.z }, BurnSpreadRadius);
                    }
                }
            }
        }
    }
}

void StatusEffectsComponent::ApplyStasisVisuals(bool frozen) noexcept {
    auto* go = GetGameObject();
    if (!go) {
        if (frozen) {
            ENGINE_WARN("ApplyStasisVisuals missing owner GameObject");
        }
        return;
    }
    if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
        rb->SetStasisFrozen(frozen);
    }
    if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
        if (frozen) {
            sr->SetFlashMode(Engine::SpriteRenderer::FlashMode::SpectralBlue);
            sr->SetFlashAmount(0.75f);
        } else {
            sr->SetFlashAmount(0.0f);
        }
    }
}

void StatusEffectsComponent::ReleaseStasis() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go) {
        ENGINE_WARN("ReleaseStasis aborted: missing owner GameObject");
        return;
    }
    glm::vec2 queuedImpulse{ 0.0f };
    if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
        queuedImpulse = rb->GetQueuedStasisImpulseXZ();
        rb->SetStasisFrozen(false);
    }
    if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
        sr->SetFlashAmount(0.0f);
    }
    ENGINE_DEBUG("Released stasis on '{}' (queuedImpulse=({:.2f}, {:.2f}))",
                 go->GetName(), queuedImpulse.x, queuedImpulse.y);
    if (glm::length(queuedImpulse) >= StasisBowlingThreshold && OnStasisBurst) {
        ENGINE_INFO("Stasis burst triggered on '{}' (impulseMag={:.2f})",
                    go->GetName(), glm::length(queuedImpulse));
        OnStasisBurst(*go, queuedImpulse);
    }
}

} // namespace Sandbox
