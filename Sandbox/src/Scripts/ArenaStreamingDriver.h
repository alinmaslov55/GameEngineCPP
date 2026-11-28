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

/// @brief Attaches HarvestableComponent to any HarvestableTree or DestructibleProp in the scene.
inline void BindHarvestableProps(Engine::Scene& scene) {
    for (const auto& goPtr : scene.GetGameObjects()) {
        if (!goPtr || goPtr->IsPendingDestroy()) {
            continue;
        }
        const auto tag = goPtr->GetTag();
        if (tag == Engine::EntityTag::HarvestableTree || tag == Engine::EntityTag::DestructibleProp) {
            if (!goPtr->GetComponent<HarvestableComponent>()) {
                goPtr->AddComponent<HarvestableComponent>();
            }
        }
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
            chunkMgr->UpdateStreaming(owner->GetTransform()->GetWorldPosition());
            const size_t totalChunks = chunkMgr->GetTotalChunkCount();
            if (!m_InitialHarvestablesBound || totalChunks != m_LastChunkCount || chunkMgr->GetLastFrameUploadCount() > 0u) {
                m_InitialHarvestablesBound = true;
                m_LastChunkCount = totalChunks;
                BindHarvestableProps(*scene);
            }
        } else if (!m_InitialHarvestablesBound) {
            m_InitialHarvestablesBound = true;
            BindHarvestableProps(*scene);
        }

        // Tick FireHazard damage (14 DPS) for enemies crossing active TerrainFireGrid cells
        if (std::isfinite(deltaTime) && deltaTime > 0.0f) {
            m_FireTickTimer += deltaTime;
            if (m_FireTickTimer >= 0.25f) {
                const float tickDt = m_FireTickTimer;
                m_FireTickTimer = 0.0f;
                m_EnemyScratch.clear();
                scene->FindGameObjectsWithTag(Engine::EntityTag::Enemy, m_EnemyScratch);
                for (Engine::GameObject* enemy : m_EnemyScratch) {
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
        }
    }

private:
    float m_FireTickTimer = 0.0f;
    bool m_InitialHarvestablesBound = false;
    size_t m_LastChunkCount = 0;
    std::vector<Engine::GameObject*> m_EnemyScratch;
};

} // namespace Sandbox

#endif // SANDBOX_ARENASTREAMINGDRIVER_H
