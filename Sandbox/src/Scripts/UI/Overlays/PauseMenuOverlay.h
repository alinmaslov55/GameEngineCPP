#ifndef SANDBOX_PAUSE_MENU_OVERLAY_H
#define SANDBOX_PAUSE_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/ConfirmModalOverlay.h"
#include "Scripts/UI/Overlays/IUIOverlay.h"
#include "Scripts/UI/Overlays/SaveLoadMenuOverlay.h"
#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief Complete in-game pause menu overlay with save/load, settings, sanctuary return, main menu, and desktop exit.
class PauseMenuOverlay final : public IUIOverlay {
public:
    MenuOverlayStack* OwnerStack = nullptr;
    std::function<void()> OnResumeRequested;
    std::function<void()> OnQuitRequested;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    [[nodiscard]] Engine::GameObject* GetRootBackdrop(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetCardPanel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetHeaderLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetContextSubtitleLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetResumeButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetSaveButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetLoadButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetSettingsButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetReturnSanctuaryButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetReturnMainMenuButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetExitButton(Engine::Scene& scene) const noexcept;

    [[nodiscard]] ConfirmModalOverlay& GetConfirmModal() noexcept;
    [[nodiscard]] SaveLoadMenuOverlay& GetSaveLoadOverlay() noexcept;
    [[nodiscard]] SettingsMenuOverlay& GetSettingsOverlay() noexcept;

private:
    void HandleResume();
    void HandleSaveGame();
    void HandleLoadGame();
    void HandleSettings();
    void HandleReturnToSanctuary();
    void HandleReturnToMainMenu();
    void HandleExitToDesktop();
    void PushSubOverlay(IUIOverlay* subOverlay);

    bool m_Open = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_CardUUID = 0;
    uint64_t m_HeaderLabelUUID = 0;
    uint64_t m_ContextSubtitleLabelUUID = 0;
    uint64_t m_ResumeButtonUUID = 0;
    uint64_t m_SaveButtonUUID = 0;
    uint64_t m_LoadButtonUUID = 0;
    uint64_t m_SettingsButtonUUID = 0;
    uint64_t m_ReturnSanctuaryButtonUUID = 0;
    uint64_t m_ReturnMainMenuButtonUUID = 0;
    uint64_t m_ExitButtonUUID = 0;

    ConfirmModalOverlay m_ConfirmModal;
    SaveLoadMenuOverlay m_SaveLoadOverlay;
    SettingsMenuOverlay m_SettingsOverlay;
};

} // namespace Sandbox::UI

#endif // SANDBOX_PAUSE_MENU_OVERLAY_H
