#ifndef SANDBOX_JIANGSHI_ARCHETYPE_H
#define SANDBOX_JIANGSHI_ARCHETYPE_H

#include "Scripts/Enemies/IEnemyArchetype.h"

namespace Sandbox {

class JiangshiArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override;
    [[nodiscard]] EnemyWindupSpec GetWindupSpec() const noexcept override;
    [[nodiscard]] bool ShouldStartSpecial(float dist, float specialCooldown) const noexcept override;

    void OnEnterAttack(EnemyAttackContext& ctx,
                       Engine::GameObject* target,
                       const glm::vec2& selfXZ,
                       const glm::vec2& targetXZ) const override;

    void OnUpdateAttack(EnemyAttackContext& ctx, float dt) const override;
};

} // namespace Sandbox

#endif // SANDBOX_JIANGSHI_ARCHETYPE_H
