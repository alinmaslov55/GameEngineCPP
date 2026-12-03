#ifndef SANDBOX_KINETIC_BOWLING_COMPONENT_H
#define SANDBOX_KINETIC_BOWLING_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/vec2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace Engine {
struct Collision2DInfo;
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

class KineticBowlingComponent final : public Engine::Component {
public:
    float LaunchSpeedThreshold = 5.5f;
    float MinApproachSpeed = 2.0f;
    float CollateralDamageFactor = 0.5f;
    float WallSlamBaseDamage = 20.0f;
    float WallSlamStunDuration = 0.6f;
    float BarricadeStructureDamage = 35.0f;
    int BarricadeSplinterCount = 6;

    void Launch(float durationSec = 0.6f) noexcept;
    [[nodiscard]] bool IsLaunched() const noexcept;
    void Update(float deltaTime) override;
    void OnCollisionEnter2D(const Engine::Collision2DInfo& info) override;

private:
    void TriggerPlayerMicroFeedback(Engine::Scene* scene, float trauma01, const glm::vec2& kickXZ);
    void HandleEnemyDomino(Engine::GameObject* self,
                           Engine::GameObject* other,
                           float selfMass,
                           const Engine::Collision2DInfo& info);
    void HandleWallSlam(Engine::GameObject* self,
                        Engine::GameObject* other,
                        const Engine::Collision2DInfo& info);
    void HandleBarricadeImpact(Engine::GameObject* self,
                               Engine::GameObject* barricade,
                               const Engine::Collision2DInfo& info);
    void SpawnBarricadeSplinters(Engine::GameObject* barricade, const Engine::Collision2DInfo& info);

    float m_LaunchedTimer = 0.0f;
    std::array<std::pair<uint64_t, float>, 6> m_HitCooldowns{};
    size_t m_HitCooldownCount = 0;
};

} // namespace Sandbox

#endif // SANDBOX_KINETIC_BOWLING_COMPONENT_H
