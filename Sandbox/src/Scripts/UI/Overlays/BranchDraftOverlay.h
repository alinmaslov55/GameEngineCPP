#ifndef SANDBOX_BRANCH_DRAFT_OVERLAY_H
#define SANDBOX_BRANCH_DRAFT_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <Engine/Data/GameplayDefinitions.h>
#include <glm/vec4.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

/// @brief 3-Card Branch Draft modal overlay with ref-counted pause.
class BranchDraftOverlay final : public IUIOverlay {
public:
    std::vector<Engine::BranchDefinition> Cards;
    std::function<void(size_t)> OnCardSelected;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] const std::vector<Engine::GameObject*>& GetCardButtons() const noexcept;

private:
    [[nodiscard]] static glm::vec4 RarityTint(const std::string& rarity) noexcept;

    bool m_Open = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    std::vector<Engine::GameObject*> m_CardButtonObjects;
};

} // namespace Sandbox::UI

#endif // SANDBOX_BRANCH_DRAFT_OVERLAY_H
