#ifndef SANDBOX_SHOCKWAVE_RING_COMPONENT_H
#define SANDBOX_SHOCKWAVE_RING_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>

namespace Sandbox {

/// @brief Expanding flat-ground shockwave ring VFX (VFX-01) spawned by Rune of Shockwave.
class ShockwaveRingComponent final : public Engine::Component {
public:
    float MaxRadius = 6.0f;
    float DurationSec = 0.5f;

    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void Update(float deltaTime) override;

private:
    float m_Elapsed = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_SHOCKWAVE_RING_COMPONENT_H
