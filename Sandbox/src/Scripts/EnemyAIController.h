#ifndef SANDBOX_ENEMY_AI_CONTROLLER_H
#define SANDBOX_ENEMY_AI_CONTROLLER_H

#include "Scripts/EnemyArchetypes.h"

#include <Engine/AI/StateMachine.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/Component.h>
#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

enum class EnemyAIState : int {
    Chase = 0,
    Windup = 1,
    Attack = 2,
    Stunned = 3,
    Dying = 4
};

class EnemyAIController final : public Engine::Component {
public:
    std::string EnemyId = "enemy_ghoul";
    float AttackRange = 1.45f;
    float HopRange = 5.5f;
    float LungeRange = 5.0f;
    float WispDartCooldown = 3.2f;
    float HopCooldown = 2.8f;
    float LungeCooldown = 3.5f;

    void Awake() override;
    void Start() override;
    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void OnDestroy() override;
    bool ConfigureArchetype(const std::string& enemyId);

    [[nodiscard]] const Engine::EnemyDefinition& GetStats() const noexcept { return m_Stats; }
    [[nodiscard]] const std::string& GetConfiguredId() const noexcept { return m_ConfiguredId; }
    [[nodiscard]] EnemyAIState GetCurrentState() const noexcept {
        return static_cast<EnemyAIState>(m_StateMachine.GetCurrentState());
    }
    [[nodiscard]] bool HasLandingIndicator() const noexcept { return m_LandingIndicator != nullptr; }
    [[nodiscard]] const glm::vec2& GetLastLandingSpotXZ() const noexcept { return m_LandingSpotXZ; }

    void Update(float deltaTime) override;

private:
    void Transition(EnemyAIState next);
    static Engine::EnemyDefinition ResolveEnemyDefinition(const std::string& id);
    static bool IsExternallyStunned(Engine::GameObject& go) noexcept;
    void RegisterStates();
    [[nodiscard]] const IEnemyArchetype& ActiveArchetype() const noexcept;
    void UpdateChase(float dt);
    void ResetSteeringCache(const Engine::GameObject* go) noexcept;
    EnemyAttackContext BuildAttackContext(Engine::GameObject& go, Engine::Scene& scene);
    void EnterAttack();
    void UpdateAttack(float dt);
    void ApplyAttackHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange = true);
    void SpawnLandingIndicator(Engine::Scene& scene, const glm::vec2& spotXZ);
    void CleanupLandingIndicator();
    void OnEnemyKilled();

    Engine::EnemyDefinition m_Stats{ "enemy_ghoul", "Flesheater Ghoul", "Swarm", 35.0f, 3.8f, 8.0f, 25.0f, 1.2f, "" };
    std::string m_ConfiguredId;
    const IEnemyArchetype* m_Archetype = nullptr;
    Engine::StateMachine<EnemyAIController*> m_StateMachine;
    bool m_StatesRegistered = false;
    Engine::GameObject* m_Target = nullptr;
    Engine::GameObject* m_LandingIndicator = nullptr;
    glm::vec2 m_LandingSpotXZ{ 0.0f };
    bool m_IsAirborneHop = false;
    bool m_JackpotDropped = false;
    float m_StateTimer = 0.0f;
    float m_AttackCooldown = 0.0f;
    float m_SpecialCooldown = 0.5f;
    glm::vec2 m_DesiredVelocityXZ{ 0.0f };
    float m_SteeringTimer = 0.0f;
    bool m_HasCachedSteering = false;
    std::vector<glm::vec2> m_NeighborScratch;
};

} // namespace Sandbox

#endif // SANDBOX_ENEMY_AI_CONTROLLER_H
