#ifndef SANDBOX_THRALL_ARCHETYPE_H
#define SANDBOX_THRALL_ARCHETYPE_H

#include "Scripts/Enemies/IEnemyArchetype.h"

namespace Sandbox {

class ThrallArchetype final : public IEnemyArchetype {
public:
    [[nodiscard]] const char* GetTexturePath() const noexcept override;

    [[nodiscard]] Engine::GameObject* SelectTarget(Engine::Scene& scene,
                                                   const glm::vec3& selfPos) const override;
};

} // namespace Sandbox

#endif // SANDBOX_THRALL_ARCHETYPE_H
