#include "Scripts/Enemies/JiangshiArchetype.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Enemies/CombatFrameCache.h"

#include <Engine/AI/Ballistics.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

const char* JiangshiArchetype::GetTexturePath() const noexcept {
    return "assets/diorama/jiangshi.png";
}

EnemyWindupSpec JiangshiArchetype::GetWindupSpec() const noexcept {
    return { 0.35f, Engine::SpriteRenderer::FlashMode::PureWhite };
}

bool JiangshiArchetype::ShouldStartSpecial(float dist, float specialCooldown) const noexcept {
    return specialCooldown <= 0.0f && dist <= 5.5f && dist >= 1.8f;
}

void JiangshiArchetype::OnEnterAttack(EnemyAttackContext& ctx,
                                      Engine::GameObject* target,
                                      const glm::vec2& selfXZ,
                                      const glm::vec2& targetXZ) const {
    ENGINE_TRACE_FUNC();
    glm::vec2 targetVel{ 0.0f };
    if (target) {
        if (auto* tRb = target->GetComponent<Engine::Rigidbody2D>()) {
            targetVel = tRb->GetVelocityXZ();
        }
    }
    const float flightDur = 0.65f;
    const float gravityY = ctx.Rb ? ctx.Rb->GravityY : -22.0f;
    const auto sol = Engine::Ballistics::SolveInterceptHopArc(
        selfXZ, targetXZ, targetVel, ctx.HopRange, flightDur, gravityY, 0.75f);

    ctx.LandingSpotXZ = sol.LandingSpotXZ;
    ctx.IsAirborneHop = true;
    ctx.StateTimer = flightDur;
    ctx.SpecialCooldown = ctx.HopCooldown;
    if (ctx.Rb) {
        ctx.Rb->LaunchVertical(sol.InitialVelocityY);
        ctx.Rb->SetVelocityXZ(sol.VelocityXZ);
    } else {
        ENGINE_WARN("Jiangshi '{}' missing Rigidbody2D during hop launch", ctx.Self.GetName());
    }
    ctx.SpawnLanding(sol.LandingSpotXZ);
    ENGINE_DEBUG("Jiangshi '{}' launched intercept hop toward ({:.2f}, {:.2f}), flight={:.2f}s, velY={:.2f}",
                 ctx.Self.GetName(), sol.LandingSpotXZ.x, sol.LandingSpotXZ.y, flightDur, sol.InitialVelocityY);
}

void JiangshiArchetype::OnUpdateAttack(EnemyAttackContext& ctx, float /*dt*/) const {
    if (ctx.IsAirborneHop) {
        if (ctx.StateTimer <= 0.0f ||
            (ctx.Rb && ctx.Rb->IsGrounded(ctx.Self.GetTransform()->position.y) && ctx.StateTimer < 0.50f)) {
            const glm::vec3 center = ctx.Self.GetTransform()->GetWorldPosition();
            ENGINE_DEBUG("Jiangshi '{}' hop landed at ({:.2f}, {:.2f})",
                         ctx.Self.GetName(), center.x, center.z);
            constexpr float kSlamRadiusSq = 1.8f * 1.8f;
            if (auto* player = CombatFrameCache::Get(ctx.Scene).Player) {
                const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
                const float dx = pPos.x - center.x;
                const float dz = pPos.z - center.z;
                if ((dx * dx + dz * dz) <= kSlamRadiusSq) {
                    ENGINE_DEBUG("Jiangshi '{}' hop slam hit player (dmg={:.1f})",
                                 ctx.Self.GetName(), ctx.Stats.Damage);
                    Sandbox::ApplyPlayerOrTargetDamage(player, &ctx.Self, ctx.Stats.Damage);
                }
            }
            ctx.TransitionToChase();
        }
        return;
    }
    if (ctx.StateTimer <= 0.0f) {
        ctx.TransitionToChase();
    }
}

} // namespace Sandbox
