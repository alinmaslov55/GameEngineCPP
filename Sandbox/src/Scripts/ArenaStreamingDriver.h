#ifndef SANDBOX_ARENASTREAMINGDRIVER_H
#define SANDBOX_ARENASTREAMINGDRIVER_H

#include "Engine/Scene/Component.h"
#include "Engine/Scene/EntityTag.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Terrain/TerrainChunkManager.h"
#include "Scripts/CombatDamageHelper.h"
#include "Scripts/HarvestableComponent.h"
#include "Scripts/HealthComponent.h"
#include "Scripts/SceneContext.h"
#include "Scripts/StatusEffectsComponent.h"

#include <vector>

namespace Sandbox {

/// @brief Attaches HarvestableComponent to a newly spawned HarvestableTree or DestructibleProp.
inline void BindHarvestableProp(Engine::GameObject& go) {
    if (go.IsPendingDestroy()) {
        return;
    }
    const auto tag = go.GetTag();
    if (tag == Engine::EntityTag::HarvestableTree || tag == Engine::EntityTag::DestructibleProp) {
        if (!go.GetComponent<HarvestableComponent>()) {
            go.AddComponent<HarvestableComponent>();
        }
    }
}

/// @brief Attaches HarvestableComponent to any HarvestableTree or DestructibleProp in the scene.
inline void BindHarvestableProps(Engine::Scene& scene) {
    for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(Engine::EntityTag::HarvestableTree)) {
        if (go) BindHarvestableProp(*go);
    }
    for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(Engine::EntityTag::DestructibleProp)) {
        if (go) BindHarvestableProp(*go);
    }
}

/// @brief Drives TerrainChunkManager streaming from the Player's world XZ position each frame.
class ArenaStreamingDriver final : public Engine::Component {
public:
    void Update(float deltaTime) override {
        auto* owner = GetGameObject();
        if (!owner) {
            return;
        }
        auto* scene = owner->GetScene();
        if (!scene) {
            return;
        }
        auto* chunkMgr = Sandbox::SceneContext::GetTerrainChunkManager<Engine::TerrainChunkManager>(*scene);
        if (chunkMgr) {
            if (!m_CallbackBound) {
                m_CallbackBound = true;
                chunkMgr->SetOnPropSpawnedCallback([](Engine::GameObject& spawned) {
                    BindHarvestableProp(spawned);
                });
                BindHarvestableProps(*scene);
            }
            chunkMgr->UpdateStreaming(owner->GetTransform()->GetWorldPosition());
        } else if (!m_CallbackBound) {
            m_CallbackBound = true;
            BindHarvestableProps(*scene);
        }

        // Tick FireHazard damage (14 DPS) for enemies crossing active TerrainFireGrid cells
        if (std::isfinite(deltaTime) && deltaTime > 0.0f && scene->HasActiveFire()) {
            m_FireTickTimer += deltaTime;
            if (m_FireTickTimer >= 0.25f) {
                const float tickDt = m_FireTickTimer;
                m_FireTickTimer = 0.0f;
                for (Engine::GameObject* enemy : scene->GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
                    if (!enemy || enemy->IsPendingDestroy()) continue;
                    const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
                    if (!scene->IsBurningAtXZ(ePos.x, ePos.z)) continue;
                    DamageEvent evt;
                    evt.Amount = 14.0f * tickDt;
                    evt.Source = owner;
                    evt.IsFire = true;
                    evt.BypassInvuln = true;
                    StatusApplication status;
                    status.BurnDurationSec = 2.5f;
                    status.BurnDPS = 6.0f;
                    CombatDamage::Apply(enemy, evt, status);
                }
            }
        } else {
            m_FireTickTimer = 0.0f;
        }
    }

private:
    float m_FireTickTimer = 0.0f;
    bool m_CallbackBound = false;
};

} // namespace Sandbox

#endif // SANDBOX_ARENASTREAMINGDRIVER_H
