#ifndef SANDBOX_STATUS_EFFECTS_COMPONENT_H
#define SANDBOX_STATUS_EFFECTS_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/vec2.hpp>

#include <functional>

namespace Engine {
class GameObject;
} // namespace Engine

namespace Sandbox {

class StatusEffectsComponent final : public Engine::Component {
public:
    float InvulnTimer = 0.0f;
    float BurnTimer = 0.0f;
    float BurnDPS = 0.0f;
    float BlindTimer = 0.0f;
    float StunTimer = 0.0f;
    float StasisTimer = 0.0f;
    float StasisBowlingThreshold = 10.0f;
    float BurnSpreadRadius = 1.0f;
    float BurnSpreadInterval = 0.15f;
    static constexpr float BurnTickInterval = 0.25f;
    std::function<void(Engine::GameObject&, const glm::vec2&)> OnStasisBurst;

    void ResetAll() noexcept;
    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void OnDestroy() override;

    void SetInvulnerable(float durationSec) noexcept;
    void ApplyBurn(float durationSec, float dps) noexcept;
    void ApplyBlind(float durationSec) noexcept;
    void ApplyStun(float durationSec) noexcept;
    void ApplyStasis(float durationSec) noexcept;

    [[nodiscard]] bool IsInvulnerable() const noexcept;
    [[nodiscard]] bool IsBurning() const noexcept;
    [[nodiscard]] bool IsBlinded() const noexcept;
    [[nodiscard]] bool IsStunned() const noexcept;
    [[nodiscard]] bool IsStasisFrozen() const noexcept;

    [[nodiscard]] float ConsumePendingBurnDamage() noexcept;
    void Update(float deltaTime) override;

private:
    void ApplyStasisVisuals(bool frozen) noexcept;
    void ReleaseStasis();

    float m_PendingBurnDamage = 0.0f;
    float m_AccumulatedBurnDamage = 0.0f;
    float m_BurnTickTimer = 0.0f;
    float m_SpreadTimer = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_STATUS_EFFECTS_COMPONENT_H
