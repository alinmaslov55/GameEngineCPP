#ifndef SANDBOX_PLAYER_INTERACTION_SENSOR_H
#define SANDBOX_PLAYER_INTERACTION_SENSOR_H

#include <glm/vec2.hpp>

#include <limits>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

class SanctuaryStationComponent;

struct NearestInteractableResult {
    SanctuaryStationComponent* Station = nullptr;
    const char* PromptText = "";
    float DistanceSq = std::numeric_limits<float>::max();
};

class PlayerInteractionSensor {
public:
    [[nodiscard]] static NearestInteractableResult FindNearest(Engine::Scene& scene,
                                                               const glm::vec2& playerPos,
                                                               Engine::GameObject* player = nullptr);
};

} // namespace Sandbox

#endif // SANDBOX_PLAYER_INTERACTION_SENSOR_H
