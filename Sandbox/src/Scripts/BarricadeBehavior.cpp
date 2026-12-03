#include "Scripts/BarricadeBehavior.h"

#include "Scripts/CombatDamageHelper.h"
#include "Scripts/HealthComponent.h"
#include "Scripts/SplinterProjectileComponent.h"

#include <Engine/Physics/Collision2DInfo.h>
#include <Engine/Physics/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/EntityTag.h>
#include <Engine/Scene/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/Transform.h>

namespace Sandbox {

void BarricadeBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& health) {
    go.SetTag(Engine::EntityTag::TacticalStructure);
    go.SetLayer(Engine::EntityLayer::LowObstacle);
    if (!go.GetComponent<Engine::BoxCollider2D>()) {
        auto* col = go.AddComponent<Engine::BoxCollider2D>();
        col->size = { 1.1f, 0.55f };
        col->CategoryBits = Engine::PhysicsLayer::LowObstacle;
    }
    Engine::GameObject* goPtr = &go;
    health.OnKilled = [this, goPtr](const DamageEvent& evt) {
        if (m_Shattered) {
            return;
        }
        m_Shattered = true;
        if (auto* scene = goPtr->GetScene()) {
            SplinterProjectileComponent::SpawnBurst(
                *scene, goPtr->GetTransform()->GetWorldPosition(), evt.ImpulseXZ, ShatterSplinterCount, 0.65f);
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
    CombatDamage::Apply(other, evt);
}

} // namespace Sandbox
