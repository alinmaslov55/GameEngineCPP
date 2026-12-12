#ifndef SANDBOX_CONFIRM_MODAL_OVERLAY_H
#define SANDBOX_CONFIRM_MODAL_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstdint>
#include <functional>
#include <string>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief Reusable centered confirmation dialog overlay (2 or 3 buttons, ZOrder = 260..262).
class ConfirmModalOverlay final : public IUIOverlay {
public:
    std::string Title = "Confirm";
    std::string Body = "Are you sure?";
    std::string PrimaryLabel = "Confirm";
    std::string SecondaryLabel = "Cancel";
    std::string TertiaryLabel;
    bool FocusCancelByDefault = true;
    bool PauseSimulation = false;
    MenuOverlayStack* OwnerStack = nullptr;

    std::function<void()> OnConfirm;
    std::function<void()> OnCancel;
    std::function<void()> OnTertiary;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    [[nodiscard]] Engine::GameObject* GetPrimaryButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetSecondaryButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetTertiaryButton(Engine::Scene& scene) const noexcept;

private:
    bool m_Open = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_PrimaryButtonUUID = 0;
    uint64_t m_SecondaryButtonUUID = 0;
    uint64_t m_TertiaryButtonUUID = 0;
};

} // namespace Sandbox::UI

#endif // SANDBOX_CONFIRM_MODAL_OVERLAY_H
