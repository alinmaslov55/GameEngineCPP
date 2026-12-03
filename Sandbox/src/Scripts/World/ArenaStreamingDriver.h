#ifndef SANDBOX_ARENASTREAMINGDRIVER_H
#define SANDBOX_ARENASTREAMINGDRIVER_H

#include "Engine/Scene/ECS/Component.h"

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

/// @brief Attaches HarvestableComponent to a newly spawned HarvestableTree or DestructibleProp.
void BindHarvestableProp(Engine::GameObject& go);

/// @brief Attaches HarvestableComponent to any HarvestableTree or DestructibleProp in the scene.
void BindHarvestableProps(Engine::Scene& scene);

/// @brief Drives TerrainChunkManager streaming from the Player's world XZ position each frame.
class ArenaStreamingDriver final : public Engine::Component {
public:
    void Update(float deltaTime) override;

private:
    float m_FireTickTimer = 0.0f;
    bool m_CallbackBound = false;
};

} // namespace Sandbox

#endif // SANDBOX_ARENASTREAMINGDRIVER_H
