#include "Scripts/Deployables/ThumperBehavior.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Combat/KineticBowlingComponent.h"

#include <Engine/Particles/DecalManager.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>

namespace Sandbox {

void ThumperBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& /*health*/) {
    ENGINE_TRACE_FUNC();
    go.SetTag(Engine::EntityTag::TacticalStructure);
    if (!go.GetComponent<Engine::CircleCollider2D>()) {
        auto* col = go.AddComponent<Engine::CircleCollider2D>();
        col->Radius = 1.2f;
        col->IsSensor = true;
        col->CategoryBits = Engine::PhysicsLayer::LowObstacle;
        col->MaskBits = Engine::PhysicsLayer::Enemy;
    }
    if (!go.GetComponent<Engine::SquashStretchComponent>()) {
        go.AddComponent<Engine::SquashStretchComponent>();
    }
    ENGINE_DEBUG("Configured Thumper '{}' (blastRadius={:.2f}, cooldown={:.1f}s)",
                 go.GetName(), BlastRadius, ResetCooldown);
}

void ThumperBehavior::OnTriggerEnter2D(Engine::GameObject& go, Engine::GameObject* other) {
    if (CooldownTimer > 0.0f || !other || other->IsPendingDestroy()) {
        return;
    }
    if (other->GetTag() == Engine::EntityTag::Enemy) {
        TriggerBlast(go);
    }
}

void ThumperBehavior::OnUpdate(Engine::GameObject& /*go*/, float dt) {
    if (CooldownTimer > 0.0f) {
        CooldownTimer = std::max(0.0f, CooldownTimer - dt);
    }
}

void ThumperBehavior::TriggerBlast(Engine::GameObject& go) {
    ENGINE_TRACE_FUNC();
    auto* scene = go.GetScene();
    if (!scene) {
        ENGINE_ERROR("ThumperBehavior::TriggerBlast aborted on '{}': missing Scene", go.GetName());
        return;
    }
    if (CooldownTimer > 0.0f) {
        ENGINE_DEBUG("Thumper '{}' blast ignored: on cooldown ({:.2f}s)", go.GetName(), CooldownTimer);
        return;
    }

    CooldownTimer = ResetCooldown;
    const glm::vec3 center = go.GetTransform()->GetWorldPosition();
    const float rSq = BlastRadius * BlastRadius;
    uint32_t launchedCount = 0;

    for (Engine::GameObject* enemy : scene->GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
        const glm::vec2 delta{ ePos.x - center.x, ePos.z - center.z };
        if (glm::dot(delta, delta) > rSq) {
            continue;
        }

        const glm::vec2 dir = SafeNormalizeXZ(delta);
        if (auto* rb = enemy->GetComponent<Engine::Rigidbody2D>()) {
            rb->LaunchVertical(LaunchVerticalVel);
            rb->ApplyImpulseXZ(dir * LaunchImpulseXZ);
        }
        if (auto* bowling = enemy->GetComponent<KineticBowlingComponent>()) {
            bowling->Launch(0.6f);
        }
        ++launchedCount;
    }

    ENGINE_INFO("Thumper '{}' triggered shockwave blast: launched {} enemies within {:.2f}m at ({:.2f}, {:.2f})",
                go.GetName(), launchedCount, BlastRadius, center.x, center.z);

    if (auto* ss = go.GetComponent<Engine::SquashStretchComponent>()) {
        ss->TriggerImpulse(3.2f, 12.0f);
    }

    Engine::GroundDecal decal;
    decal.Position = { center.x, 0.0f, center.z };
    decal.SizeXZ = { BlastRadius * 1.4f, BlastRadius * 1.4f };
    decal.Color = { 0.35f, 0.30f, 0.25f, 0.70f };
    scene->GetDecalManager().SpawnDecal(decal);
}

} // namespace Sandbox
