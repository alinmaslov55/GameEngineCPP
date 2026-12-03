#ifndef SANDBOX_TAR_SIPHON_BEHAVIOR_H
#define SANDBOX_TAR_SIPHON_BEHAVIOR_H

#include "Scripts/Deployables/IDeployableBehavior.h"

namespace Sandbox {

class TarSiphonBehavior final : public IDeployableBehavior {
public:
    float TarRadius = 3.2f;
    float CycleInterval = 3.0f;
    float CycleTimer = 0.0f;

    void OnConfigure(Engine::GameObject& go, HealthComponent& health) override;
    void OnStart(Engine::GameObject& go) override;
    void OnUpdate(Engine::GameObject& go, float dt) override;

private:
    bool m_TarPainted = false;
    void PaintTarPool(Engine::GameObject& go) const;
};

} // namespace Sandbox

#endif // SANDBOX_TAR_SIPHON_BEHAVIOR_H
