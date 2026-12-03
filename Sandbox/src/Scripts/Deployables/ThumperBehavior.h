#ifndef SANDBOX_THUMPER_BEHAVIOR_H
#define SANDBOX_THUMPER_BEHAVIOR_H

#include "Scripts/Deployables/IDeployableBehavior.h"

namespace Sandbox {

class ThumperBehavior final : public IDeployableBehavior {
public:
    float BlastRadius = 2.2f;
    float LaunchImpulseXZ = 24.0f;
    float LaunchVerticalVel = 6.0f;
    float ResetCooldown = 2.5f;
    float CooldownTimer = 0.0f;

    void OnConfigure(Engine::GameObject& go, HealthComponent& health) override;
    void OnTriggerEnter2D(Engine::GameObject& go, Engine::GameObject* other) override;
    void OnUpdate(Engine::GameObject& go, float dt) override;
    void TriggerBlast(Engine::GameObject& go);
};

} // namespace Sandbox

#endif // SANDBOX_THUMPER_BEHAVIOR_H
