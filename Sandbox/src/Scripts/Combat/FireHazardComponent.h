#ifndef SANDBOX_FIRE_HAZARD_COMPONENT_H
#define SANDBOX_FIRE_HAZARD_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>

namespace Sandbox {

/// @brief Applies 14 DPS fire damage and burning-body ignition to enemies crossing active TerrainFireGrid cells.
class FireHazardComponent final : public Engine::Component {
public:
    float FireDPS = 14.0f;
    float BurnDurationSec = 2.5f;
    float BurnSpreadDPS = 6.0f;
    float TickInterval = 0.25f;

    void Update(float deltaTime) override;

private:
    float m_TickTimer = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_FIRE_HAZARD_COMPONENT_H
