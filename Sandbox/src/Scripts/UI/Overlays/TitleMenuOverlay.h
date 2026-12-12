#ifndef SANDBOX_TITLE_MENU_OVERLAY_H
#define SANDBOX_TITLE_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"
#include "Scripts/UI/Overlays/SaveLoadMenuOverlay.h"
#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"

#include <Engine/Core/Input/Input.h>

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief Complete 5-option Start Menu overlay (Continue, New Game, Load Game, Settings, Exit).
class TitleMenuOverlay final : public IUIOverlay {
public:
    MenuOverlayStack* OwnerStack = nullptr;
    std::function<void()> OnContinueRequested;
    std::function<void()> OnPlayRequested; // Backward-compatible alias when Continue/Play is pressed
    std::function<void()> OnQuitRequested;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    void OnResume(Engine::Scene& scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    [[nodiscard]] bool IsSettingsOpen() const noexcept;
    [[nodiscard]] bool IsSaveLoadOpen() const noexcept;
    void RefreshSaveState();
    void UpdateControlPrompts();
    void Dismiss();
    void OpenNewGame();
    void OpenLoadGame();
    void ToggleSettings();
    void ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync);

    [[nodiscard]] Engine::GameObject* GetRootPanel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetHeaderLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetSubtitleLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetContinueSubtitleLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetControlPromptFooterLabel(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetContinueButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetNewGameButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetLoadGameButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetPlayButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetSettingsButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetQuitButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] SettingsMenuOverlay& GetSettingsOverlay() noexcept;
    [[nodiscard]] const SettingsMenuOverlay& GetSettingsOverlay() const noexcept;
    [[nodiscard]] SaveLoadMenuOverlay& GetSaveLoadOverlay() noexcept;
    [[nodiscard]] const SaveLoadMenuOverlay& GetSaveLoadOverlay() const noexcept;

private:
    void OpenSaveLoadBrowser(SaveLoadMode mode);
    void HandleContinue();
    void HandleExit();

    bool m_Built = false;
    bool m_Open = true;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_HeaderLabelUUID = 0;
    uint64_t m_SubtitleLabelUUID = 0;
    uint64_t m_ContinueButtonUUID = 0;
    uint64_t m_ContinueSubtitleLabelUUID = 0;
    uint64_t m_NewGameButtonUUID = 0;
    uint64_t m_LoadGameButtonUUID = 0;
    uint64_t m_SettingsButtonUUID = 0;
    uint64_t m_QuitButtonUUID = 0;
    uint64_t m_FooterPanelUUID = 0;
    uint64_t m_FooterLabelUUID = 0;
    Engine::InputDeviceMode m_LastFooterMode = Engine::InputDeviceMode::KeyboardMouse;
    bool m_HasFooterMode = false;
    SettingsMenuOverlay m_SettingsOverlay;
    SaveLoadMenuOverlay m_SaveLoadOverlay;
};

} // namespace Sandbox::UI

#endif // SANDBOX_TITLE_MENU_OVERLAY_H
