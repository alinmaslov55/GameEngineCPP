#ifndef SANDBOX_SPLINTER_PROJECTILE_COMPONENT_H
#define SANDBOX_SPLINTER_PROJECTILE_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

class SplinterProjectileComponent final : public Engine::Component {
public:
    glm::vec2 DirectionXZ{ 1.0f, 0.0f };
    float Speed = 14.0f;
    float Damage = 18.0f;
    float KnockbackImpulse = 6.0f;
    float Lifetime = 0.65f;
    int RemainingPierces = 3;

    static void SpawnBurst(Engine::Scene& scene,
                           const glm::vec3& origin,
                           const glm::vec2& impactDir,
                           int count = 6,
                           float spreadRad = 0.65f);

    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void OnTriggerEnter2D(Engine::GameObject* other) override;
    void Update(float deltaTime) override;

private:
    void ResetForSpawn(const glm::vec2& dir) noexcept;
    static void ReleaseOrDestroy(Engine::Scene& scene, Engine::GameObject& go);
    void HandleHit(Engine::GameObject* other);

    std::array<uint64_t, 4> m_HitUUIDs{};
    uint8_t m_HitCount = 0;
};

} // namespace Sandbox

#endif // SANDBOX_SPLINTER_PROJECTILE_COMPONENT_H
