#include "Scripts/Enemies/WendigoArchetype.h"

#include "Scripts/Combat/CombatMath.h"
#include "Scripts/World/PickupComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Utils/Logger.h>

#include <cmath>

namespace Sandbox {

const char* WendigoArchetype::GetTexturePath() const noexcept {
    return "assets/diorama/wendigo.png";
}

EnemyWindupSpec WendigoArchetype::GetWindupSpec() const noexcept {
    return { 0.45f, Engine::SpriteRenderer::FlashMode::CrimsonImpact };
}

bool WendigoArchetype::ShouldStartSpecial(float dist, float specialCooldown) const noexcept {
    return specialCooldown <= 0.0f && dist <= 5.0f && dist >= 1.6f;
}

glm::vec2 WendigoArchetype::ModifyChaseTarget(Engine::Scene& scene,
                                              const glm::vec2& selfXZ,
                                              const glm::vec2& targetXZ,
                                              float dist) const {
    if (dist <= 2.2f) {
        return targetXZ;
    }
    const auto illum = scene.EvaluateIlluminationAtXZ(selfXZ);
    if (!illum.IsInSafeLight(0.15f)) {
        return targetXZ;
    }
    const glm::vec2 toTarget = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
    const glm::vec2 perp{ -toTarget.y, toTarget.x };
    const glm::vec2 probeA = selfXZ + perp * 3.0f;
    const glm::vec2 probeB = selfXZ - perp * 3.0f;
    const float lumA = scene.EvaluateIlluminationAtXZ(probeA).SafeIntensity;
    const float lumB = scene.EvaluateIlluminationAtXZ(probeB).SafeIntensity;
    return (lumA <= lumB) ? probeA : probeB;
}

void WendigoArchetype::OnEnterAttack(EnemyAttackContext& ctx,
                                     Engine::GameObject* target,
                                     const glm::vec2& selfXZ,
                                     const glm::vec2& targetXZ) const {
    ENGINE_TRACE_FUNC();
    const glm::vec2 dir = Sandbox::SafeNormalizeXZ(targetXZ - selfXZ);
    ctx.StateTimer = 0.30f;
    ctx.SpecialCooldown = ctx.LungeCooldown;
    if (ctx.Rb) {
        ctx.Rb->SetVelocityXZ(dir * 14.0f);
    } else {
        ENGINE_WARN("Wendigo '{}' missing Rigidbody2D during lunge", ctx.Self.GetName());
    }
    ENGINE_DEBUG("Wendigo '{}' lunge attack toward ({:.2f}, {:.2f})",
                 ctx.Self.GetName(), targetXZ.x, targetXZ.y);
    ctx.ApplyHit(target, false, false);
}

void WendigoArchetype::OnKilled(Engine::Scene& scene, const glm::vec3& origin) const {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("Wendigo defeated! Spawning jackpot drops (5x AshEmber, 1x CrimsonBerry) at ({:.2f}, {:.2f}, {:.2f})",
                origin.x, origin.y, origin.z);
    for (int i = 0; i < 5; ++i) {
        const float angle = 1.256637f * static_cast<float>(i);
        PickupComponent::SpawnPickup(
            scene, PickupKind::AshEmber, origin, { std::cos(angle) * 2.4f, std::sin(angle) * 2.4f }, 5.5f);
    }
    PickupComponent::SpawnPickup(scene, PickupKind::CrimsonBerry, origin, { 0.0f, 1.8f }, 6.0f);
}

} // namespace Sandbox
