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
#include <glm/glm.hpp>

#include <algorithm>

namespace Sandbox {

void ThumperBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& /*health*/) {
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
    auto* scene = go.GetScene();
    if (!scene || CooldownTimer > 0.0f) {
        return;
    }

    CooldownTimer = ResetCooldown;
    const glm::vec3 center = go.GetTransform()->GetWorldPosition();
    const float rSq = BlastRadius * BlastRadius;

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
    }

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
