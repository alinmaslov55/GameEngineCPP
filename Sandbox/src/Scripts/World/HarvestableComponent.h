#ifndef SANDBOX_HARVESTABLE_COMPONENT_H
#define SANDBOX_HARVESTABLE_COMPONENT_H

#include <Engine/Scene/ECS/Component.h>
#include <glm/vec3.hpp>

namespace Sandbox {

class HarvestableComponent final : public Engine::Component {
public:
    float DefaultTreeHealth = 60.0f;
    float DefaultPropHealth = 30.0f;
    float DissolveDuration = 0.25f;
    int MinDrops = 2;
    int MaxDrops = 4;

    void Awake() override;
    void Start() override;
    void OnPoolAcquire() override;
    void OnPoolRelease() override;
    void Update(float deltaTime) override;

    [[nodiscard]] bool IsFelled() const noexcept;

private:
    void BindCombatTarget();
    void HandleDamagedFeedback();
    void HandleFelled();

    bool m_Bound = false;
    bool m_Felled = false;
    float m_DissolveTimer = 0.0f;
    glm::vec3 m_InitialScale{ 1.0f };
};

} // namespace Sandbox

#endif // SANDBOX_HARVESTABLE_COMPONENT_H
