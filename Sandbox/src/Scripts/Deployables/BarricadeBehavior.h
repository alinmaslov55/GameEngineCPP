#ifndef SANDBOX_BARRICADE_BEHAVIOR_H
#define SANDBOX_BARRICADE_BEHAVIOR_H

#include "Scripts/Deployables/IDeployableBehavior.h"

namespace Sandbox {

class BarricadeBehavior final : public IDeployableBehavior {
public:
    float ContactDamage = 10.0f;
    int ShatterSplinterCount = 6;

    void OnConfigure(Engine::GameObject& go, HealthComponent& health) override;
    void OnCollisionEnter2D(Engine::GameObject& go, const Engine::Collision2DInfo& info) override;

private:
    bool m_Shattered = false;
};

} // namespace Sandbox

#endif // SANDBOX_BARRICADE_BEHAVIOR_H
