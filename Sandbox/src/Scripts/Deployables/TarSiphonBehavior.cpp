#include "Scripts/Deployables/TarSiphonBehavior.h"

#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/World/PickupComponent.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

namespace Sandbox {

void TarSiphonBehavior::OnConfigure(Engine::GameObject& go, HealthComponent& /*health*/) {
    go.SetTag(Engine::EntityTag::TacticalStructure);
    if (!go.GetComponent<Engine::BoxCollider2D>()) {
        auto* col = go.AddComponent<Engine::BoxCollider2D>();
        col->size = { 0.75f, 0.75f };
        col->CategoryBits = Engine::PhysicsLayer::Environment;
    }
}

void TarSiphonBehavior::OnStart(Engine::GameObject& go) {
    PaintTarPool(go);
    m_TarPainted = true;
}

void TarSiphonBehavior::OnUpdate(Engine::GameObject& go, float dt) {
    CycleTimer += dt;
    if (CycleTimer >= CycleInterval) {
        CycleTimer -= CycleInterval;
        if (!m_TarPainted) {
            PaintTarPool(go);
            m_TarPainted = true;
        }
        if (auto* scene = go.GetScene()) {
            const glm::vec3 pos = go.GetTransform()->GetWorldPosition();
            PickupComponent::SpawnPickup(*scene, PickupKind::AshEmber, pos, { 1.2f, 0.6f }, 5.0f);
        }
    }
}

void TarSiphonBehavior::PaintTarPool(Engine::GameObject& go) const {
    if (auto* scene = go.GetScene()) {
        const glm::vec3 pos = go.GetTransform()->GetWorldPosition();
        scene->PaintMaterialWorld({ pos.x, pos.z }, 2u, TarRadius, 1.0f);
    }
}

} // namespace Sandbox
