#include "Scripts/Combat/CombatDamageHelper.h"

#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

bool CombatDamage::Apply(Engine::GameObject* target,
                         const DamageEvent& evt,
                         const StatusApplication& status,
                         bool flashOnFallback) {
    if (!target || target->IsPendingDestroy()) {
        return false;
    }

    bool applied = false;
    if (auto* health = target->GetComponent<HealthComponent>()) {
        applied = health->ApplyDamage(evt);
        if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
            stats->HP = health->CurrentHP;
            stats->MaxHP = health->MaxHP;
        }
    } else {
        if (flashOnFallback) {
            if (auto* sr = target->GetComponent<Engine::SpriteRenderer>()) {
                sr->SetFlashMode(Engine::SpriteRenderer::FlashMode::PureWhite);
                sr->SetFlashAmount(1.0f);
            }
        }
        if (glm::dot(evt.ImpulseXZ, evt.ImpulseXZ) > 1e-6f) {
            if (auto* rb = target->GetComponent<Engine::Rigidbody2D>()) {
                rb->ApplyImpulseXZ(evt.ImpulseXZ);
            }
        }
    }

    if (auto* statusComp = target->GetComponent<StatusEffectsComponent>()) {
        if (status.BurnDurationSec > 0.0f && status.BurnDPS > 0.0f) {
            statusComp->ApplyBurn(status.BurnDurationSec, status.BurnDPS);
        }
        if (status.BlindDurationSec > 0.0f) {
            statusComp->ApplyBlind(status.BlindDurationSec);
        }
        if (status.StunDurationSec > 0.0f) {
            statusComp->ApplyStun(status.StunDurationSec);
        }
    }

    return applied;
}

bool ApplyImpactDamage(Engine::GameObject* target,
                       Engine::GameObject* source,
                       float amount,
                       float stunDuration,
                       const glm::vec2& impulseXZ,
                       bool flashOnFallback) {
    if (!target || target->IsPendingDestroy() || amount <= 0.0f) {
        return false;
    }
    DamageEvent evt;
    evt.Amount = amount;
    evt.Source = source;
    evt.StunDuration = stunDuration;
    evt.ImpulseXZ = impulseXZ;
    return CombatDamage::Apply(target, evt, {}, flashOnFallback);
}

bool ApplyPlayerOrTargetDamage(Engine::GameObject* target,
                                 Engine::GameObject* source,
                                 float amount,
                                 bool bypassInvuln) {
    if (!target || target->IsPendingDestroy() || !std::isfinite(amount) || amount <= 0.0f) {
        return false;
    }

    if (auto* health = target->GetComponent<HealthComponent>()) {
        DamageEvent evt;
        evt.Amount = amount;
        evt.Source = source;
        evt.BypassInvuln = bypassInvuln;
        const bool applied = health->ApplyDamage(evt);
        if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
            stats->HP = health->CurrentHP;
            stats->MaxHP = health->MaxHP;
        }
        return applied;
    }

    if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
        stats->TakeDamage(amount);
        return true;
    }
    return false;
}

void HealPlayerOrTarget(Engine::GameObject* target, float amount) {
    if (!target || target->IsPendingDestroy() || !std::isfinite(amount) || amount <= 0.0f) {
        return;
    }
    if (auto* health = target->GetComponent<HealthComponent>()) {
        health->CurrentHP = std::min(health->MaxHP, health->CurrentHP + amount);
        if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
            stats->HP = health->CurrentHP;
            stats->MaxHP = health->MaxHP;
        }
        return;
    }
    if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
        stats->Heal(amount);
    }
}

} // namespace Sandbox
