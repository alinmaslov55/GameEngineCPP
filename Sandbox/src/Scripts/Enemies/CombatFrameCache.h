#ifndef SANDBOX_COMBAT_FRAME_CACHE_H
#define SANDBOX_COMBAT_FRAME_CACHE_H

#include <glm/vec2.hpp>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

struct CombatFrameCache {
    static constexpr float kCellSize = 2.0f;

    Engine::GameObject* Player = nullptr;
    std::vector<std::pair<Engine::GameObject*, glm::vec2>> Structures;
    std::vector<std::pair<Engine::GameObject*, glm::vec2>> Enemies;
    std::unordered_map<uint64_t, std::vector<uint32_t>> EnemyGrid;

    static CombatFrameCache& Get(const Engine::Scene& scene);

    void QueryNearbyEnemies(const Engine::GameObject* self,
                            const glm::vec2& selfXZ,
                            float radius,
                            std::vector<glm::vec2>& outNeighbors) const;

private:
    const Engine::Scene* m_LastScene = nullptr;
    uint64_t m_LastSceneInstanceId = 0;
    uint64_t m_LastFrameTick = ~0ULL;
    uint64_t m_LastTimeFrame = ~0ULL;
    size_t m_LastEntityCount = ~size_t(0);

    void RefreshIfNeeded(const Engine::Scene& scene);
};

} // namespace Sandbox

#endif // SANDBOX_COMBAT_FRAME_CACHE_H
