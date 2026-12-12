#include "Scripts/Deployables/BarricadeBehavior.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Combat/SplinterProjectileComponent.h"

#include <Engine/Physics/Collision2DInfo.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox {

void BarricadeBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& health) {
    ENGINE_TRACE_FUNC();
    go.SetTag(Engine::EntityTag::TacticalStructure);
    go.SetLayer(Engine::EntityLayer::LowObstacle);
    if (!go.GetComponent<Engine::BoxCollider2D>()) {
        auto* col = go.AddComponent<Engine::BoxCollider2D>();
        col->size = { 1.1f, 0.55f };
        col->CategoryBits = Engine::PhysicsLayer::LowObstacle;
    }
    ENGINE_DEBUG("Configured Barricade '{}' (HP={:.1f})", go.GetName(), health.MaxHP);
    Engine::GameObject* goPtr = &go;
    health.OnKilled = [this, goPtr](const DamageEvent& evt) {
        if (m_Shattered) {
            ENGINE_WARN("Barricade '{}' OnKilled invoked after already shattered", goPtr->GetName());
            return;
        }
        m_Shattered = true;
        if (auto* scene = goPtr->GetScene()) {
            ENGINE_INFO("Barricade '{}' shattered into {} splinters", goPtr->GetName(), ShatterSplinterCount);
            SplinterProjectileComponent::SpawnBurst(
                *scene, goPtr->GetTransform()->GetWorldPosition(), evt.ImpulseXZ, ShatterSplinterCount, 0.65f);
        } else {
            ENGINE_ERROR("Barricade '{}' shatter failed: missing Scene", goPtr->GetName());
        }
    };
}

void BarricadeBehavior::OnCollisionEnter2D(Engine::GameObject& go, const Engine::Collision2DInfo& info) {
    auto* other = info.Other;
    if (!other || other->IsPendingDestroy() || other->GetTag() != Engine::EntityTag::Enemy) {
        return;
    }
    DamageEvent evt;
    evt.Amount = ContactDamage;
    evt.Source = &go;
    evt.ImpulseXZ = -info.NormalXZ * 4.0f;
    ENGINE_DEBUG("Barricade '{}' dealing {:.1f} contact damage to '{}'",
                 go.GetName(), ContactDamage, other->GetName());
    CombatDamage::Apply(other, evt);
}

} // namespace Sandbox
