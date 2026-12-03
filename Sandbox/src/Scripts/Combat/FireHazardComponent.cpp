#include "Scripts/Combat/FireHazardComponent.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>

#include <cmath>

namespace Sandbox {

void FireHazardComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    m_TickTimer += deltaTime;
    if (m_TickTimer < TickInterval) {
        return;
    }
    const float tickDt = m_TickTimer;
    m_TickTimer = 0.0f;

    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene || !scene->HasActiveFire()) {
        return;
    }

    for (Engine::GameObject* enemy : scene->GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
        if (!scene->IsBurningAtXZ(ePos.x, ePos.z)) {
            continue;
        }

        DamageEvent evt;
        evt.Amount = FireDPS * tickDt;
        evt.Source = go;
        evt.IsFire = true;
        evt.BypassInvuln = true;
        StatusApplication status;
        status.BurnDurationSec = BurnDurationSec;
        status.BurnDPS = BurnSpreadDPS;
        Sandbox::CombatDamage::Apply(enemy, evt, status);
    }
}

} // namespace Sandbox
