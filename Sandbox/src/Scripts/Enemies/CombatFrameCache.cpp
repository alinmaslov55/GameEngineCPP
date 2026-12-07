#include "Scripts/Enemies/CombatFrameCache.h"

#include <Engine/Core/Time.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

#include <cmath>

namespace Sandbox {

CombatFrameCache& CombatFrameCache::Get(const Engine::Scene& scene) {
    thread_local CombatFrameCache s_Cache;
    s_Cache.RefreshIfNeeded(scene);
    return s_Cache;
}

void CombatFrameCache::QueryNearbyEnemies(const Engine::GameObject* self,
                                            const glm::vec2& selfXZ,
                                            float radius,
                                            std::vector<glm::vec2>& outNeighbors) const {
    const float rSq = radius * radius;
    const int32_t minCX = static_cast<int32_t>(std::floor((selfXZ.x - radius) / kCellSize));
    const int32_t maxCX = static_cast<int32_t>(std::floor((selfXZ.x + radius) / kCellSize));
    const int32_t minCZ = static_cast<int32_t>(std::floor((selfXZ.y - radius) / kCellSize));
    const int32_t maxCZ = static_cast<int32_t>(std::floor((selfXZ.y + radius) / kCellSize));

    for (int32_t cz = minCZ; cz <= maxCZ; ++cz) {
        for (int32_t cx = minCX; cx <= maxCX; ++cx) {
            const auto it = EnemyGrid.find(Engine::Scene::GetCellKey(cx, cz));
            if (it == EnemyGrid.end()) {
                continue;
            }
            for (uint32_t idx : it->second) {
                const auto& [go, posXZ] = Enemies[idx];
                if (go == self) {
                    continue;
                }
                const glm::vec2 d = posXZ - selfXZ;
                if (glm::dot(d, d) <= rSq) {
                    outNeighbors.push_back(posXZ);
                }
            }
        }
    }
}

void CombatFrameCache::RefreshIfNeeded(const Engine::Scene& scene) {
    const uint64_t sceneId = scene.GetInstanceId();
    const uint64_t tick = scene.GetFrameTick();
    const uint64_t timeFrame = Engine::Time::GetFrameCount();
    const size_t entityCount = scene.GetGameObjects().size();
    if (m_LastScene == &scene &&
        m_LastSceneInstanceId == sceneId &&
        m_LastFrameTick == tick &&
        m_LastTimeFrame == timeFrame &&
        m_LastEntityCount == entityCount) {
        return;
    }
    m_LastScene = &scene;
    m_LastSceneInstanceId = sceneId;
    m_LastFrameTick = tick;
    m_LastTimeFrame = timeFrame;
    m_LastEntityCount = entityCount;

    const auto players = scene.GetActiveEntitiesWithTag(Engine::EntityTag::Player);
    Player = players.empty() ? nullptr : players.front();

    Structures.clear();
    auto appendTag = [&](Engine::EntityTag tag) {
        for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(tag)) {
            if (go && !go->IsPendingDestroy() && go->GetTransform()) {
                const glm::vec3 p = go->GetTransform()->GetWorldPosition();
                Structures.emplace_back(go, glm::vec2(p.x, p.z));
            }
        }
    };
    appendTag(Engine::EntityTag::TacticalStructure);
    appendTag(Engine::EntityTag::SafeZoneBrazier);

    Enemies.clear();
    for (auto& [key, bucket] : EnemyGrid) {
        (void)key;
        bucket.clear();
    }
    for (Engine::GameObject* go : scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
        if (!go || go->IsPendingDestroy() || !go->GetTransform()) {
            continue;
        }
        const glm::vec3 p = go->GetTransform()->GetWorldPosition();
        const glm::vec2 posXZ(p.x, p.z);
        const uint32_t idx = static_cast<uint32_t>(Enemies.size());
        Enemies.emplace_back(go, posXZ);
        const int32_t cx = static_cast<int32_t>(std::floor(posXZ.x / kCellSize));
        const int32_t cz = static_cast<int32_t>(std::floor(posXZ.y / kCellSize));
        EnemyGrid[Engine::Scene::GetCellKey(cx, cz)].push_back(idx);
    }
}

} // namespace Sandbox
