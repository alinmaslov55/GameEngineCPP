#ifndef SANDBOX_COMBAT_DAMAGE_HELPER_H
#define SANDBOX_COMBAT_DAMAGE_HELPER_H

#include "Scripts/Combat/CombatTypes.h"

#include <glm/vec2.hpp>

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

struct CombatDamage {
    /// @brief Unified damage & status facade targeting HealthComponent (and syncing PlayerStatsComponent).
    static bool Apply(Engine::GameObject* target,
                      const DamageEvent& evt,
                      const StatusApplication& status = {},
                      bool flashOnFallback = false);
};

/// @brief Applies impact damage through CombatDamage::Apply.
bool ApplyImpactDamage(Engine::GameObject* target,
                       Engine::GameObject* source,
                       float amount,
                       float stunDuration = 0.0f,
                       const glm::vec2& impulseXZ = { 0.0f, 0.0f },
                       bool flashOnFallback = true);

/// @brief Applies damage through HealthComponent (syncing PlayerStatsComponent if present) or falls back to PlayerStatsComponent.
bool ApplyPlayerOrTargetDamage(Engine::GameObject* target,
                                 Engine::GameObject* source,
                                 float amount,
                                 bool bypassInvuln = false);

/// @brief Heals through HealthComponent (syncing PlayerStatsComponent if present) or falls back to PlayerStatsComponent.
void HealPlayerOrTarget(Engine::GameObject* target, float amount);

} // namespace Sandbox

#endif // SANDBOX_COMBAT_DAMAGE_HELPER_H
