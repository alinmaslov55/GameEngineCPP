#ifndef SANDBOX_I_RUNE_STRATEGY_H
#define SANDBOX_I_RUNE_STRATEGY_H

#include <glm/vec3.hpp>

namespace Engine {
class GameObject;
struct RuneDefinition;
class Scene;
} // namespace Engine

namespace Sandbox {

struct RuneCastContext {
    Engine::Scene& Scene;
    Engine::GameObject& Caster;
    const Engine::RuneDefinition& Rune;
    const glm::vec3& Origin;
};

/// @brief Non-Component strategy interface for active Rune spells (0 ComponentMask128 bits).
class IRuneStrategy {
public:
    virtual ~IRuneStrategy() = default;
    virtual void Cast(const RuneCastContext& ctx) const = 0;
};

} // namespace Sandbox

#endif // SANDBOX_I_RUNE_STRATEGY_H
