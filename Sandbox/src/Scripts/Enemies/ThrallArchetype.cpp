#include "Scripts/Enemies/ThrallArchetype.h"

#include "Scripts/Enemies/CombatFrameCache.h"

#include <Engine/Scene/ECS/GameObject.h>

namespace Sandbox {

const char* ThrallArchetype::GetTexturePath() const noexcept {
    return "assets/diorama/thrall.png";
}

Engine::GameObject* ThrallArchetype::SelectTarget(Engine::Scene& scene,
                                                  const glm::vec3& selfPos) const {
    const auto& cache = CombatFrameCache::Get(scene);
    Engine::GameObject* closestStruct = nullptr;
    float bestDistSq = 4.5f * 4.5f;
    for (const auto& [go, posXZ] : cache.Structures) {
        if (!go || go->IsPendingDestroy()) {
            continue;
        }
        const float dx = posXZ.x - selfPos.x;
        const float dz = posXZ.y - selfPos.z;
        const float dSq = dx * dx + dz * dz;
        if (dSq < bestDistSq) {
            bestDistSq = dSq;
            closestStruct = go;
        }
    }
    return closestStruct ? closestStruct : cache.Player;
}

} // namespace Sandbox
