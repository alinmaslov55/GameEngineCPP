#ifndef SANDBOX_RUNE_PEDESTAL_BEHAVIOR_H
#define SANDBOX_RUNE_PEDESTAL_BEHAVIOR_H

#include "Scripts/Sanctuary/IInteractableBehavior.h"

#include <cstddef>

namespace Sandbox {

class RunePedestalBehavior final : public IInteractableBehavior {
public:
    [[nodiscard]] const char* GetPromptText() const noexcept override;
    bool Interact(Engine::Scene& scene, Engine::GameObject& player) override;

private:
    size_t m_Index = 0;
};

} // namespace Sandbox

#endif // SANDBOX_RUNE_PEDESTAL_BEHAVIOR_H
