#include "Scripts/Player/PlayerStatsComponent.h"

#include <algorithm>
#include <cmath>

namespace Sandbox {

void StatAccumulator::AddLayer(StatLayer layer, float delta) noexcept {
    if (!std::isfinite(delta)) {
        return;
    }
    if (layer == StatLayer::Permanent) {
        PermanentAdditive += delta;
    } else if (layer == StatLayer::Run) {
        RunAdditive += delta;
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
    }
}

void PlayerStatsComponent::AddXP(int amount) noexcept {
    if (amount > 0) {
        XP += amount;
    }
}

void PlayerStatsComponent::AddRunAshes(int amount) noexcept {
    if (amount > 0) {
        RunAshes += amount;
    }
}

void PlayerStatsComponent::Heal(float amount) noexcept {
    if (std::isfinite(amount) && amount > 0.0f) {
        HP = std::min(MaxHP, HP + amount);
    }
}

void PlayerStatsComponent::TakeDamage(float amount) noexcept {
    if (std::isfinite(amount) && amount > 0.0f) {
        HP = std::max(0.0f, HP - amount);
    }
}

} // namespace Sandbox
