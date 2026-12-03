#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void StatusEffectsComponent::ResetAll() noexcept {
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
    ResetAll();
}

void StatusEffectsComponent::OnPoolRelease() {
    ResetAll();
}

void StatusEffectsComponent::OnDestroy() {
    if (StasisTimer > 0.0f) {
        ApplyStasisVisuals(false);
        StasisTimer = 0.0f;
    }
}

void StatusEffectsComponent::SetInvulnerable(float durationSec) noexcept {
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        InvulnTimer = std::max(InvulnTimer, durationSec);
    }
}

void StatusEffectsComponent::ApplyBurn(float durationSec, float dps) noexcept {
    if (std::isfinite(durationSec) && durationSec > 0.0f && std::isfinite(dps) && dps > 0.0f) {
        BurnTimer = std::max(BurnTimer, durationSec);
        BurnDPS = std::max(BurnDPS, dps);
    }
}

void StatusEffectsComponent::ApplyBlind(float durationSec) noexcept {
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        BlindTimer = std::max(BlindTimer, durationSec);
    }
}

void StatusEffectsComponent::ApplyStun(float durationSec) noexcept {
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        StunTimer = std::max(StunTimer, durationSec);
    }
}

void StatusEffectsComponent::ApplyStasis(float durationSec) noexcept {
    if (!std::isfinite(durationSec) || durationSec <= 0.0f) {
        return;
    }
    StasisTimer = (StasisTimer > 0.0f) ? std::max(StasisTimer, durationSec) : durationSec;
    ApplyStasisVisuals(true);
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
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    if (InvulnTimer > 0.0f) {
        InvulnTimer = std::max(0.0f, InvulnTimer - deltaTime);
    }
    if (BlindTimer > 0.0f) {
        BlindTimer = std::max(0.0f, BlindTimer - deltaTime);
    }
    if (StunTimer > 0.0f) {
        StunTimer = std::max(0.0f, StunTimer - deltaTime);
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
    auto* go = GetGameObject();
    if (!go) {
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
    if (glm::length(queuedImpulse) >= StasisBowlingThreshold && OnStasisBurst) {
        OnStasisBurst(*go, queuedImpulse);
    }
}

} // namespace Sandbox
