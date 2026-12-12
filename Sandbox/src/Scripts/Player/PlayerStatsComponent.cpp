#include "Scripts/Player/PlayerStatsComponent.h"

#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void StatAccumulator::AddLayer(StatLayer layer, float delta) noexcept {
    ENGINE_TRACE_FUNC();
    if (!std::isfinite(delta)) {
        ENGINE_WARN("StatAccumulator::AddLayer: Ignoring non-finite delta for layer {}", static_cast<int>(layer));
        return;
    }
    if (layer == StatLayer::Permanent) {
        PermanentAdditive += delta;
        ENGINE_DEBUG("StatAccumulator::AddLayer: Permanent +={:.3f} (total={:.3f})", delta, PermanentAdditive);
    } else if (layer == StatLayer::Run) {
        RunAdditive += delta;
        ENGINE_DEBUG("StatAccumulator::AddLayer: Run +={:.3f} (total={:.3f})", delta, RunAdditive);
    } else {
        ENGINE_WARN("StatAccumulator::AddLayer: Ignored unsupported additive layer {}", static_cast<int>(layer));
    }
}

void StatAccumulator::SetTransientMultiplier(float mult) noexcept {
    TransientMultiplier = (std::isfinite(mult) && mult > 0.0f) ? mult : 1.0f;
}

float StatAccumulator::Evaluate(float minValue) const noexcept {
    const float sum = Base + PermanentAdditive + RunAdditive;
    const float mult = (std::isfinite(TransientMultiplier) && TransientMultiplier > 0.0f) ? TransientMultiplier : 1.0f;
    return std::max(minValue, sum * mult);
}

float PlayerStatsComponent::GetEffectiveMoveSpeedMultiplier() const noexcept {
    const float legacy = (std::isfinite(MoveSpeedMultiplier) && MoveSpeedMultiplier > 0.0f) ? MoveSpeedMultiplier : 1.0f;
    return MoveSpeed.Evaluate() * legacy;
}

float PlayerStatsComponent::GetEffectiveAttackSpeedMultiplier() const noexcept {
    const float legacy = (std::isfinite(AttackSpeedMultiplier) && AttackSpeedMultiplier > 0.0f) ? AttackSpeedMultiplier : 1.0f;
    return AttackSpeed.Evaluate() * legacy;
}

void PlayerStatsComponent::AddWood(int amount) noexcept {
    if (amount > 0) {
        Wood += amount;
        ENGINE_DEBUG("PlayerStats: +{} Wood (total={})", amount, Wood);
    } else if (amount < 0) {
        ENGINE_WARN("PlayerStats::AddWood: Ignoring negative amount {}", amount);
    }
}

void PlayerStatsComponent::AddXP(int amount) noexcept {
    if (amount > 0) {
        XP += amount;
        ENGINE_DEBUG("PlayerStats: +{} XP (total={})", amount, XP);
    } else if (amount < 0) {
        ENGINE_WARN("PlayerStats::AddXP: Ignoring negative amount {}", amount);
    }
}

void PlayerStatsComponent::AddRunAshes(int amount) noexcept {
    if (amount > 0) {
        RunAshes += amount;
        ENGINE_DEBUG("PlayerStats: +{} RunAshes (total={})", amount, RunAshes);
    } else if (amount < 0) {
        ENGINE_WARN("PlayerStats::AddRunAshes: Ignoring negative amount {}", amount);
    }
}

void PlayerStatsComponent::Heal(float amount) noexcept {
    if (std::isfinite(amount) && amount > 0.0f) {
        HP = std::min(MaxHP, HP + amount);
    } else if (!std::isfinite(amount)) {
        ENGINE_WARN("PlayerStats::Heal: Ignoring non-finite amount");
    }
}

void PlayerStatsComponent::TakeDamage(float amount) noexcept {
    if (std::isfinite(amount) && amount > 0.0f) {
        HP = std::max(0.0f, HP - amount);
        ENGINE_DEBUG("PlayerStats: Took {:.1f} damage (HP={:.1f}/{:.1f})", amount, HP, MaxHP);
    } else if (!std::isfinite(amount)) {
        ENGINE_WARN("PlayerStats::TakeDamage: Ignoring non-finite amount");
    }
}

} // namespace Sandbox
