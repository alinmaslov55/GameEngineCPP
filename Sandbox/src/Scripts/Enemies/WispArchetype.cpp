#include "Scripts/Enemies/WispArchetype.h"

#include "Scripts/Combat/CombatMath.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

const char* WispArchetype::GetTexturePath() const noexcept {
    return "assets/diorama/blight_wisp.png";
}

EnemyWindupSpec WispArchetype::GetWindupSpec() const noexcept {
    return { 0.22f, Engine::SpriteRenderer::FlashMode::PureWhite };
}

float WispArchetype::GetOrbitRadius() const noexcept {
    return 5.5f;
}

bool WispArchetype::ShouldStartSpecial(float dist, float specialCooldown) const noexcept {
    return specialCooldown <= 0.0f && dist <= 7.0f;
}

void WispArchetype::OnEnterAttack(EnemyAttackContext& ctx,
                                  Engine::GameObject* target,
                                  const glm::vec2& selfXZ,
                                  const glm::vec2& targetXZ) const {
    ENGINE_TRACE_FUNC();
    const glm::vec2 dir = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
    ctx.StateTimer = 0.35f;
    ctx.SpecialCooldown = ctx.WispDartCooldown;
    if (ctx.Rb) {
        ctx.Rb->SetVelocityXZ(dir * (ctx.Stats.MoveSpeed * 1.85f));
    } else {
        ENGINE_WARN("Wisp '{}' missing Rigidbody2D during dart attack", ctx.Self.GetName());
    }
    ENGINE_DEBUG("Wisp '{}' dart attack toward ({:.2f}, {:.2f}) (siphonFuel=true)",
                 ctx.Self.GetName(), targetXZ.x, targetXZ.y);
    ctx.ApplyHit(target, true, false);
}

} // namespace Sandbox
