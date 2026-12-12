#include "Scripts/Runes/ConsecrationZoneComponent.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Utils/SceneContext.h"

#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <cmath>

namespace Sandbox {

void ConsecrationZoneComponent::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    m_Elapsed = 0.0f;
    ENGINE_DEBUG("ConsecrationZone: Acquired from pool (radius={:.2f}, duration={:.2f}s)", Radius, DurationSec);
}

void ConsecrationZoneComponent::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    m_Elapsed = 0.0f;
    ENGINE_DEBUG("ConsecrationZone: Released to pool");
}

void ConsecrationZoneComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    m_Elapsed += deltaTime;
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        return;
    }

    if (m_Elapsed >= DurationSec) {
        ENGINE_DEBUG("ConsecrationZone: Duration {:.2f}s expired; releasing to pool", DurationSec);
        scene->ReleaseToPool(go);
        return;
    }

    const glm::vec3 center = go->GetTransform()->GetWorldPosition();
    const float rSq = Radius * Radius;

    // Gentle continuous heal for Player inside the hallowed circle
    if (auto* player = Sandbox::SceneContext::GetPlayer(*scene)) {
        const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
        const float dx = pPos.x - center.x;
        const float dz = pPos.z - center.z;
        if ((dx * dx + dz * dz) <= rSq) {
            Sandbox::HealPlayerOrTarget(player, PlayerHealPerSec * deltaTime);
        }
    }

    // Periodic radiant burn + outward repulsion on Enemies
    m_TickTimer += deltaTime;
    if (m_TickTimer >= TickInterval) {
        const float tickDt = m_TickTimer;
        m_TickTimer = 0.0f;

        for (Engine::GameObject* enemy : scene->GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
            if (!enemy || enemy->IsPendingDestroy()) {
                continue;
            }
            const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
            const glm::vec2 delta{ ePos.x - center.x, ePos.z - center.z };
            const float distSq = glm::dot(delta, delta);
            if (distSq > rSq) {
                continue;
            }

            const glm::vec2 outDir = Sandbox::CombatMath::SafeNormalizeXZ(delta);

            DamageEvent evt;
            evt.Amount = EnemyBurnDPS * tickDt;
            evt.Source = go;
            evt.ImpulseXZ = outDir * (RepelImpulse * tickDt * 4.0f);
            evt.IsFire = true;
            evt.IsRadiant = true;
            evt.BypassInvuln = true;
            Sandbox::CombatDamage::Apply(enemy, evt);
        }
    }
}

} // namespace Sandbox
