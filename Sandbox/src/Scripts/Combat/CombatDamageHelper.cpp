#include "Scripts/Combat/CombatDamageHelper.h"

#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

bool CombatDamage::Apply(Engine::GameObject* target,
                         const DamageEvent& evt,
                         const StatusApplication& status,
                         bool flashOnFallback) {
    ENGINE_TRACE_FUNC();
    if (!target) {
        ENGINE_WARN("CombatDamage::Apply skipped: null target");
        return false;
    }
    if (target->IsPendingDestroy()) {
        ENGINE_DEBUG("CombatDamage::Apply skipped: '{}' is pending destroy", target->GetName());
        return false;
    }

    bool applied = false;
    if (auto* health = target->GetComponent<HealthComponent>()) {
        applied = health->ApplyDamage(evt);
        if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
            stats->HP = health->CurrentHP;
            stats->MaxHP = health->MaxHP;
        }
        if (applied) {
            ENGINE_DEBUG("CombatDamage::Apply dealt {:.2f} dmg to '{}' (HP={:.1f}/{:.1f})",
                         evt.Amount, target->GetName(), health->CurrentHP, health->MaxHP);
        } else {
            ENGINE_DEBUG("CombatDamage::Apply blocked/ignored {:.2f} dmg on '{}'",
                         evt.Amount, target->GetName());
        }
    } else {
        ENGINE_DEBUG("CombatDamage::Apply fallback hit on '{}' (no HealthComponent, flash={}, impulse=({:.2f}, {:.2f}))",
                     target->GetName(), flashOnFallback, evt.ImpulseXZ.x, evt.ImpulseXZ.y);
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
    ENGINE_TRACE_FUNC();
    if (!target) {
        ENGINE_WARN("ApplyImpactDamage skipped: null target");
        return false;
    }
    if (target->IsPendingDestroy() || amount <= 0.0f) {
        ENGINE_DEBUG("ApplyImpactDamage ignored on '{}' (pendingDestroy={}, amount={:.2f})",
                     target->GetName(), target->IsPendingDestroy(), amount);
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
    ENGINE_TRACE_FUNC();
    if (!target) {
        ENGINE_WARN("ApplyPlayerOrTargetDamage skipped: null target");
        return false;
    }
    if (!std::isfinite(amount)) {
        ENGINE_ERROR("ApplyPlayerOrTargetDamage rejected non-finite amount on '{}'", target->GetName());
        return false;
    }
    if (target->IsPendingDestroy() || amount <= 0.0f) {
        ENGINE_DEBUG("ApplyPlayerOrTargetDamage ignored on '{}' (pendingDestroy={}, amount={:.2f})",
                     target->GetName(), target->IsPendingDestroy(), amount);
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
        if (applied) {
            ENGINE_DEBUG("ApplyPlayerOrTargetDamage dealt {:.2f} to '{}' (HP={:.1f}/{:.1f}, bypassInvuln={})",
                         amount, target->GetName(), health->CurrentHP, health->MaxHP, bypassInvuln);
        }
        return applied;
    }

    if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
        stats->TakeDamage(amount);
        ENGINE_DEBUG("ApplyPlayerOrTargetDamage fallback dealt {:.2f} via PlayerStatsComponent on '{}'",
                     amount, target->GetName());
        return true;
    }
    ENGINE_WARN("ApplyPlayerOrTargetDamage failed: '{}' lacks HealthComponent and PlayerStatsComponent",
                target->GetName());
    return false;
}

void HealPlayerOrTarget(Engine::GameObject* target, float amount) {
    ENGINE_TRACE_FUNC();
    if (!target) {
        ENGINE_WARN("HealPlayerOrTarget skipped: null target");
        return;
    }
    if (!std::isfinite(amount)) {
        ENGINE_ERROR("HealPlayerOrTarget rejected non-finite amount on '{}'", target->GetName());
        return;
    }
    if (target->IsPendingDestroy() || amount <= 0.0f) {
        ENGINE_DEBUG("HealPlayerOrTarget ignored on '{}' (pendingDestroy={}, amount={:.2f})",
                     target->GetName(), target->IsPendingDestroy(), amount);
        return;
    }
    if (auto* health = target->GetComponent<HealthComponent>()) {
        health->CurrentHP = std::min(health->MaxHP, health->CurrentHP + amount);
        if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
            stats->HP = health->CurrentHP;
            stats->MaxHP = health->MaxHP;
        }
        ENGINE_DEBUG("Healed '{}' by {:.2f} (HP={:.1f}/{:.1f})",
                     target->GetName(), amount, health->CurrentHP, health->MaxHP);
        return;
    }
    if (auto* stats = target->GetComponent<PlayerStatsComponent>()) {
        stats->Heal(amount);
        ENGINE_DEBUG("Healed '{}' by {:.2f} via PlayerStatsComponent (HP={:.1f}/{:.1f})",
                     target->GetName(), amount, stats->HP, stats->MaxHP);
        return;
    }
    ENGINE_WARN("HealPlayerOrTarget ignored: '{}' lacks HealthComponent and PlayerStatsComponent",
                target->GetName());
}

} // namespace Sandbox
