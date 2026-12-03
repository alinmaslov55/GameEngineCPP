#ifndef SANDBOX_ROOT_ALTAR_BEHAVIOR_H
#define SANDBOX_ROOT_ALTAR_BEHAVIOR_H

#include "Scripts/Sanctuary/IInteractableBehavior.h"

#include <string>

namespace Sandbox {

class RootAltarBehavior final : public IInteractableBehavior {
public:
    explicit RootAltarBehavior(std::string* activeRootId);

    [[nodiscard]] const char* GetPromptText() const noexcept override;
    bool Interact(Engine::Scene& scene, Engine::GameObject& player) override;

private:
    std::string* m_ActiveRootId = nullptr;
};

} // namespace Sandbox

#endif // SANDBOX_ROOT_ALTAR_BEHAVIOR_H
