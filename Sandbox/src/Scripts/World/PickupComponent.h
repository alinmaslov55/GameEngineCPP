#ifndef SANDBOX_PICKUP_COMPONENT_H
#define SANDBOX_PICKUP_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/glm.hpp>

#include <cstdint>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

enum class PickupKind : uint8_t {
    WoodLog = 0,
    AshEmber = 1,
    CrimsonBerry = 2
};

class PickupComponent;
class PlayerStatsComponent;

struct PickupSpec {
    PickupKind Kind = PickupKind::WoodLog;
    const char* Name = "WoodLogPickup";
    const char* PoolName = "pool_pickup_wood";
    const char* TexturePath = "assets/diorama/wood_log.png";
    const char* SfxPath = "assets/audio/sfx_pickup_wood.wav";
    glm::vec4 Tint = { 0.58f, 0.38f, 0.20f, 1.0f };
    glm::vec3 Scale = { 0.42f, 0.42f, 1.0f };
    float Emissive = 0.0f;
    int DefaultAmount = 1;
    int DefaultSecondaryAmount = 0;
    float DefaultHealAmount = 0.0f;
    bool MagnetizeToPlayer = false;
    void (*ApplyEffect)(Engine::GameObject& player, PlayerStatsComponent& stats, const PickupComponent& pickup) = nullptr;
};

class PickupComponent final : public Engine::Component {
public:
    PickupKind Kind = PickupKind::WoodLog;
    int Amount = 1;
    int SecondaryAmount = 5; // Used by AshEmber for RunAshes alongside XP
    float HealAmount = 20.0f;
    float MagnetDelay = 0.25f;
    float MagnetAcceleration = 32.0f;
    float MaxMagnetSpeed = 14.0f;

    [[nodiscard]] static const Sandbox::PickupSpec& GetSpec(PickupKind kind) noexcept;

    static Engine::GameObject* SpawnPickup(Engine::Scene& scene,
                                           PickupKind kind,
                                           const glm::vec3& originPos,
                                           const glm::vec2& scatterVelXZ,
                                           float launchVerticalVel);

    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void Update(float deltaTime) override;
    void OnTriggerEnter2D(Engine::GameObject* other) override;

private:
    float m_Age = 0.0f;
    bool m_Collected = false;
};

} // namespace Sandbox

#endif // SANDBOX_PICKUP_COMPONENT_H
