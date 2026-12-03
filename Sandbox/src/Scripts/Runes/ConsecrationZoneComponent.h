#ifndef SANDBOX_CONSECRATION_ZONE_COMPONENT_H
#define SANDBOX_CONSECRATION_ZONE_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>

namespace Sandbox {

/// @brief 6s hallowed SafeLifeline circle spawned by Rune of Consecration: heals Player & burns/repels enemies.
class ConsecrationZoneComponent final : public Engine::Component {
public:
    float Radius = 8.0f;
    float DurationSec = 6.0f;
    float PlayerHealPerSec = 4.0f;
    float EnemyBurnDPS = 10.0f;
    float RepelImpulse = 8.0f;
    float TickInterval = 0.25f;

    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void Update(float deltaTime) override;

private:
    float m_Elapsed = 0.0f;
    float m_TickTimer = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_CONSECRATION_ZONE_COMPONENT_H
