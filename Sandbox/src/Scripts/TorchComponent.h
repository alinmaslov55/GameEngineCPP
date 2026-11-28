#ifndef SANDBOX_TORCH_COMPONENT_H
#define SANDBOX_TORCH_COMPONENT_H

#include <Engine/Scene/Component.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

namespace Engine {
class AudioClip;
class GameObject;
class PointLightComponent;
class Scene;
} // namespace Engine

namespace Sandbox {

class TorchComponent final : public Engine::Component {
public:
    [[nodiscard]] static TorchComponent* FindOnEntityOrChildren(Engine::GameObject* entity) noexcept;

    // Fuel & burn parameters
    float MaxFuel = 100.0f;
    float Fuel = 100.0f;
    float BaseBurnRate = 2.2f;       // Fuel units per second
    float BurnRateMultiplier = 1.0f; // Modified by Slow Burn Root

    // Dynamic light curve
    float MinRadius = 2.5f;
    float MaxRadius = 9.5f;
    float DreadRadius = 1.8f;
    float MinIntensity = 0.6f;
    float MaxIntensity = 2.2f;
    float DreadIntensity = 0.25f;

    // Searing Rim (outer 25% of torch radius)
    float AuraDamage = 12.0f; // Radiant DPS before LightVulnerability
    float SearingTickInterval = 0.25f;

    // Stoke Torch
    int StokeWoodCost = 2;
    float StokeFuelRestore = 25.0f;
    float StokeIgniteRadius = 2.2f;
    float DashIgniteRadius = 1.2f;
    std::shared_ptr<Engine::AudioClip> StokeClip;

    // Ash Frenzy (Fuel <= 20%)
    float AshFrenzyThreshold = 0.20f;
    float AshFrenzySpeedBonus = 0.20f; // +20% move & attack speed

    // Darkness Dread (Fuel <= 0%)
    float DreadDamagePerSec = 6.0f;

    void Awake() override;

    [[nodiscard]] float GetFuel01() const noexcept {
        return (MaxFuel > 1e-4f) ? std::clamp(Fuel / MaxFuel, 0.0f, 1.0f) : 0.0f;
    }

    [[nodiscard]] bool IsAshFrenzy() const noexcept {
        return Fuel > 0.0f && GetFuel01() <= AshFrenzyThreshold;
    }

    [[nodiscard]] bool IsDarknessDread() const noexcept {
        return Fuel <= 0.0f;
    }

    [[nodiscard]] float GetCurrentRadius() const noexcept {
        return m_CurrentRadius;
    }

    bool StokeTorch();
    void Update(float deltaTime) override;
    void OnDestroy() override;

private:
    [[nodiscard]] Engine::GameObject* ResolvePlayer() const noexcept;
    [[nodiscard]] Engine::PointLightComponent* ResolveTorchLight(Engine::GameObject* player) const noexcept;
    uint32_t UpdateSearingRim(Engine::Scene& scene, const glm::vec3& torchPos, float deltaTime);
    void UpdateAshFrenzyVignette(Engine::Scene& scene, bool frenzyActive, float deltaTime);
    [[nodiscard]] bool IsShelteredBySafeLifeline(Engine::Scene& scene, Engine::GameObject* player) const noexcept;

    float m_CurrentRadius = 9.5f;
    float m_FlarePulse = 0.0f;
    float m_SearingTimer = 0.0f;
    float m_FrenzyPulseTime = 0.0f;
    bool m_SavedBaselineVignette = false;
    bool m_BaselineVignetteEnabled = false;
    glm::vec3 m_BaselineVignetteColor{ 0.06f, 0.04f, 0.10f };
    float m_BaselineVignetteIntensity = 0.36f;
    std::vector<Engine::GameObject*> m_EnemyScratch;
};

} // namespace Sandbox

#endif // SANDBOX_TORCH_COMPONENT_H
