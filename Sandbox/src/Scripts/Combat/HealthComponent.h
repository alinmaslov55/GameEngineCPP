#ifndef SANDBOX_HEALTH_COMPONENT_H
#define SANDBOX_HEALTH_COMPONENT_H

#include "Scripts/Combat/CombatTypes.h"

#include <Engine/Scene/ECS/Component.h>

#include <functional>
#include <memory>
#include <string>

namespace Engine {
class AudioClip;
} // namespace Engine

namespace Sandbox {

class HealthComponent final : public Engine::Component {
public:
    static constexpr float kFlashDecayDuration = 0.12f;

    float MaxHP = 100.0f;
    float CurrentHP = 100.0f;
    float DamageReduction = 0.0f;     // [0.0, 0.90]
    float KnockbackResistance = 0.0f; // [0.0, 1.0]
    float LightVulnerability = 1.0f;  // Searing Rim radiant multiplier
    float InvulnOnHitDuration = 0.0f;
    float DissolveDuration = 0.35f;
    bool DestroyOnDeath = true;
    std::string PoolKey;

    std::shared_ptr<Engine::AudioClip> HitClip;
    std::shared_ptr<Engine::AudioClip> DeathClip;

    std::function<void(const DamageEvent&, float finalDamage)> OnDamaged;
    std::function<void(const DamageEvent&)> OnKilled;

    void ResetHealth(float maxHp) noexcept;
    void OnPoolAcquire() override;
    void OnPoolRelease() override;

    [[nodiscard]] bool IsAlive() const noexcept;
    [[nodiscard]] bool IsDying() const noexcept;

    bool ApplyDamage(const DamageEvent& evt);
    void Update(float deltaTime) override;

private:
    void BeginDeathSequence(const DamageEvent& evt);
    void FinishDeath();

    float m_FlashTimer = 0.0f;
    bool m_Dying = false;
    float m_DissolveTimer = 0.0f;
};

} // namespace Sandbox

#endif // SANDBOX_HEALTH_COMPONENT_H
