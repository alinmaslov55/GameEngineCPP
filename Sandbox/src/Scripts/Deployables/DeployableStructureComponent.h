#ifndef SANDBOX_DEPLOYABLE_STRUCTURE_COMPONENT_H
#define SANDBOX_DEPLOYABLE_STRUCTURE_COMPONENT_H

#include "Scripts/Deployables/IDeployableBehavior.h"

#include <Engine/Scene/ECS/Component.h>
#include <Engine/UI/Widgets/UIRadialWheelComponent.h>

#include <memory>

namespace Engine {
struct Collision2DInfo;
class GameObject;
} // namespace Engine

namespace Sandbox {

/// @brief Consolidated component for all tactical deployable structures, delegating to IDeployableBehavior.
class DeployableStructureComponent final : public Engine::Component {
public:
    void SetKind(Engine::RadialWheelItem kind);
    [[nodiscard]] Engine::RadialWheelItem GetKind() const noexcept;

    template<typename T>
    [[nodiscard]] T* GetBehavior() noexcept {
        return dynamic_cast<T*>(m_Behavior.get());
    }

    template<typename T>
    [[nodiscard]] const T* GetBehavior() const noexcept {
        return dynamic_cast<const T*>(m_Behavior.get());
    }

    void Awake() override;
    void Start() override;
    void Update(float deltaTime) override;
    void OnTriggerEnter2D(Engine::GameObject* other) override;
    void OnCollisionEnter2D(const Engine::Collision2DInfo& info) override;

private:
    void ConfigureIfAttached();

    Engine::RadialWheelItem m_Kind = Engine::RadialWheelItem::SplinterBarricade;
    Engine::RadialWheelItem m_ConfiguredKind = Engine::RadialWheelItem::None;
    std::unique_ptr<Sandbox::IDeployableBehavior> m_Behavior;
};

} // namespace Sandbox

#endif // SANDBOX_DEPLOYABLE_STRUCTURE_COMPONENT_H
