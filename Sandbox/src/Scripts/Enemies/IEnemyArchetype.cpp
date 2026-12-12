#include "Scripts/Enemies/IEnemyArchetype.h"

#include "Scripts/Enemies/CombatFrameCache.h"
#include "Scripts/World/PickupComponent.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void EnemyAttackContext::ApplyHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) const {
    if (Callbacks.ApplyHit) Callbacks.ApplyHit(Callbacks.UserData, target, siphonFuel, checkMeleeRange);
}

void EnemyAttackContext::SpawnLanding(const glm::vec2& spotXZ) const {
    if (Callbacks.SpawnLanding) Callbacks.SpawnLanding(Callbacks.UserData, spotXZ);
}

void EnemyAttackContext::TransitionToChase() const {
    if (Callbacks.TransitionToChase) Callbacks.TransitionToChase(Callbacks.UserData);
}

EnemyWindupSpec IEnemyArchetype::GetWindupSpec() const noexcept {
    return {};
}

Engine::GameObject* IEnemyArchetype::SelectTarget(Engine::Scene& scene,
                                                  const glm::vec3& /*selfPos*/) const {
    return CombatFrameCache::Get(scene).Player;
}

float IEnemyArchetype::GetOrbitRadius() const noexcept {
    return 0.0f;
}

bool IEnemyArchetype::ShouldStartSpecial(float /*dist*/, float /*specialCooldown*/) const noexcept {
    return false;
}

glm::vec2 IEnemyArchetype::ModifyChaseTarget(Engine::Scene& /*scene*/,
                                             const glm::vec2& /*selfXZ*/,
                                             const glm::vec2& targetXZ,
                                             float /*dist*/) const {
    return targetXZ;
}

void IEnemyArchetype::OnEnterAttack(EnemyAttackContext& ctx,
                                    Engine::GameObject* target,
                                    const glm::vec2& /*selfXZ*/,
                                    const glm::vec2& /*targetXZ*/) const {
    ENGINE_TRACE_FUNC();
    ctx.StateTimer = 0.20f;
    ctx.AttackCooldown = 1.0f;
    ENGINE_DEBUG("IEnemyArchetype::OnEnterAttack '{}' -> '{}'",
                 ctx.Self.GetName(), target ? target->GetName() : "<null>");
    ctx.ApplyHit(target, false, true);
}

void IEnemyArchetype::OnUpdateAttack(EnemyAttackContext& ctx, float /*dt*/) const {
    if (ctx.StateTimer <= 0.0f) {
        ctx.TransitionToChase();
    }
}

void IEnemyArchetype::OnKilled(Engine::Scene& scene, const glm::vec3& origin) const {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("IEnemyArchetype::OnKilled spawning AshEmber at ({:.2f}, {:.2f}, {:.2f})",
                 origin.x, origin.y, origin.z);
    PickupComponent::SpawnPickup(scene, PickupKind::AshEmber, origin, { 0.8f, 0.5f }, 4.8f);
}

} // namespace Sandbox
