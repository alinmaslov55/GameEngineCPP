#ifndef SANDBOX_UMBRAL_GATE_BEHAVIOR_H
#define SANDBOX_UMBRAL_GATE_BEHAVIOR_H

#include "Scripts/Sanctuary/IInteractableBehavior.h"

namespace Sandbox {

class UmbralGateBehavior final : public IInteractableBehavior {
public:
    [[nodiscard]] const char* GetPromptText() const noexcept override;
    bool Interact(Engine::Scene& scene, Engine::GameObject& player) override;
};

} // namespace Sandbox

#endif // SANDBOX_UMBRAL_GATE_BEHAVIOR_H
