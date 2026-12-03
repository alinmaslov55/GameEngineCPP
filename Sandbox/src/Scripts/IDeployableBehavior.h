#ifndef SANDBOX_I_DEPLOYABLE_BEHAVIOR_H
#define SANDBOX_I_DEPLOYABLE_BEHAVIOR_H

namespace Engine {
struct Collision2DInfo;
class GameObject;
} // namespace Engine

namespace Sandbox {

class HealthComponent;

/// @brief Non-Component strategy interface for tactical deployable structures (0 extra ComponentMask128 bits).
class IDeployableBehavior {
public:
    virtual ~IDeployableBehavior() = default;
    virtual void OnConfigure(Engine::GameObject& go, HealthComponent& health) = 0;
    virtual void OnStart(Engine::GameObject& go);
    virtual void OnUpdate(Engine::GameObject& go, float dt);
    virtual void OnTriggerEnter2D(Engine::GameObject& go, Engine::GameObject* other);
    virtual void OnCollisionEnter2D(Engine::GameObject& go, const Engine::Collision2DInfo& info);
};

} // namespace Sandbox

#endif // SANDBOX_I_DEPLOYABLE_BEHAVIOR_H
