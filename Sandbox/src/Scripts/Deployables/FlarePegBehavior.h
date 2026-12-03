#ifndef SANDBOX_FLARE_PEG_BEHAVIOR_H
#define SANDBOX_FLARE_PEG_BEHAVIOR_H

#include "Scripts/Deployables/IDeployableBehavior.h"

namespace Sandbox {

class FlarePegBehavior final : public IDeployableBehavior {
public:
    float LightRadius = 7.5f;
    float RemainingLifetime = 35.0f;

    void OnConfigure(Engine::GameObject& go, HealthComponent& health) override;
    void OnUpdate(Engine::GameObject& go, float dt) override;
};

} // namespace Sandbox

#endif // SANDBOX_FLARE_PEG_BEHAVIOR_H
