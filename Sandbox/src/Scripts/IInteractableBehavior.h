#ifndef SANDBOX_I_INTERACTABLE_BEHAVIOR_H
#define SANDBOX_I_INTERACTABLE_BEHAVIOR_H

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox {

/// @brief Non-Component strategy interface for world interactables (0 ComponentMask128 bits).
class IInteractableBehavior {
public:
    virtual ~IInteractableBehavior() = default;
    [[nodiscard]] virtual const char* GetPromptText() const noexcept = 0;
    [[nodiscard]] virtual bool CanInteract(Engine::Scene& scene, Engine::GameObject& player) const;
    virtual bool Interact(Engine::Scene& scene, Engine::GameObject& player) = 0;
};

} // namespace Sandbox

#endif // SANDBOX_I_INTERACTABLE_BEHAVIOR_H
