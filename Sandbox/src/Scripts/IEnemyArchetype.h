#ifndef SANDBOX_I_ENEMY_ARCHETYPE_H
#define SANDBOX_I_ENEMY_ARCHETYPE_H

#include <Engine/Renderer/SpriteRenderer.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace Engine {
struct EnemyDefinition;
class GameObject;
class Rigidbody2D;
class Scene;
} // namespace Engine

namespace Sandbox {

struct EnemyWindupSpec {
    float DurationSec = 0.25f;
    Engine::SpriteRenderer::FlashMode Flash = Engine::SpriteRenderer::FlashMode::PureWhite;
};

struct EnemyAttackCallbacks {
    void* UserData = nullptr;
    void (*ApplyHit)(void* userData, Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) = nullptr;
    void (*SpawnLanding)(void* userData, const glm::vec2& spotXZ) = nullptr;
    void (*TransitionToChase)(void* userData) = nullptr;
};

struct EnemyAttackContext {
    Engine::GameObject& Self;
    Engine::Scene& Scene;
    Engine::Rigidbody2D* Rb = nullptr;
    const Engine::EnemyDefinition& Stats;

    float AttackRange = 1.45f;
    float HopRange = 5.5f;
    float LungeRange = 5.0f;
    float HopCooldown = 2.8f;
    float LungeCooldown = 3.5f;
    float WispDartCooldown = 3.2f;

    float& StateTimer;
    float& AttackCooldown;
    float& SpecialCooldown;
    bool& IsAirborneHop;
    glm::vec2& LandingSpotXZ;

    EnemyAttackCallbacks Callbacks{};

    void ApplyHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) const;
    void SpawnLanding(const glm::vec2& spotXZ) const;
    void TransitionToChase() const;
};

/// @brief Non-Component strategy interface encapsulating per-archetype enemy behaviors (0 ComponentMask128 bits).
class IEnemyArchetype {
public:
    virtual ~IEnemyArchetype() = default;

    [[nodiscard]] virtual const char* GetTexturePath() const noexcept = 0;
    [[nodiscard]] virtual EnemyWindupSpec GetWindupSpec() const noexcept;

    [[nodiscard]] virtual Engine::GameObject* SelectTarget(Engine::Scene& scene,
                                                           const glm::vec3& selfPos) const;

    [[nodiscard]] virtual float GetOrbitRadius() const noexcept;
    [[nodiscard]] virtual bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept;

    [[nodiscard]] virtual glm::vec2 ModifyChaseTarget(Engine::Scene& scene,
                                                      const glm::vec2& selfXZ,
                                                      const glm::vec2& targetXZ,
                                                      float dist) const;

    virtual void OnEnterAttack(EnemyAttackContext& ctx,
                               Engine::GameObject* target,
                               const glm::vec2& selfXZ,
                               const glm::vec2& targetXZ) const;

    virtual void OnUpdateAttack(EnemyAttackContext& ctx, float dt) const;

    virtual void OnKilled(Engine::Scene& scene, const glm::vec3& origin) const;
};

} // namespace Sandbox

#endif // SANDBOX_I_ENEMY_ARCHETYPE_H
