#ifndef SANDBOX_WENDIGO_ARCHETYPE_H
#define SANDBOX_WENDIGO_ARCHETYPE_H

#include "Scripts/Enemies/IEnemyArchetype.h"

namespace Sandbox {

class WendigoArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override;
    [[nodiscard]] EnemyWindupSpec GetWindupSpec() const noexcept override;
    [[nodiscard]] bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept override;

    [[nodiscard]] glm::vec2 ModifyChaseTarget(Engine::Scene& scene,
                                              const glm::vec2& selfXZ,
                                              const glm::vec2& targetXZ,
                                              float dist) const override;

    void OnEnterAttack(EnemyAttackContext& ctx,
                       Engine::GameObject* target,
                       const glm::vec2& selfXZ,
                       const glm::vec2& targetXZ) const override;

    void OnKilled(Engine::Scene& scene, const glm::vec3& origin) const override;
};

} // namespace Sandbox

#endif // SANDBOX_WENDIGO_ARCHETYPE_H
