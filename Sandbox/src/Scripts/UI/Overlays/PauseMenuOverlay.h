#ifndef SANDBOX_PAUSE_MENU_OVERLAY_H
#define SANDBOX_PAUSE_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief In-game pause menu overlay acquiring SimulationPauseStack while open.
class PauseMenuOverlay final : public IUIOverlay {
public:
    MenuOverlayStack* OwnerStack = nullptr;
    std::function<void()> OnResumeRequested;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    [[nodiscard]] Engine::GameObject* GetRootBackdrop(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetHeaderLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetResumeButton(Engine::Scene& scene) const noexcept;

private:
    bool m_Open = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_HeaderLabelUUID = 0;
    uint64_t m_ResumeButtonUUID = 0;
};

} // namespace Sandbox::UI

#endif // SANDBOX_PAUSE_MENU_OVERLAY_H
