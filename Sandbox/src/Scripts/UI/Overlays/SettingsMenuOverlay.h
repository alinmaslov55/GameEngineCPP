#ifndef SANDBOX_SETTINGS_MENU_OVERLAY_H
#define SANDBOX_SETTINGS_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Data/SaveManager.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief Reusable Settings overlay across Start Menu and Pause Menu, backed by UserSettingsData.
class SettingsMenuOverlay final : public IUIOverlay {
public:
    MenuOverlayStack* OwnerStack = nullptr;
    bool PauseSimulation = false;

    std::function<void()> OnApplied;
    std::function<void()> OnCancelled;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    // Accessors for UI inspection and unit tests
    [[nodiscard]] const Engine::UserSettingsData& GetWorkingSettings() const noexcept;
    [[nodiscard]] const Engine::UserSettingsData& GetSavedSnapshot() const noexcept;
    [[nodiscard]] StepperRowWidgets GetBusVolumeRow(size_t busIndex) const noexcept;
    [[nodiscard]] Engine::GameObject* GetFullscreenButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetVSyncButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetPauseOnFocusLossButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] StepperRowWidgets GetControlSchemeRow() const noexcept;
    [[nodiscard]] StepperRowWidgets GetKeyboardPresetRow() const noexcept;
    [[nodiscard]] Engine::GameObject* GetResetControlsButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetApplyButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetCancelButton(Engine::Scene& scene) const noexcept;

private:
    void AdjustBusVolume(size_t busIndex, int deltaPercentStep);
    void CycleControlScheme(int direction);
    void CycleKeyboardPreset(int direction);
    void ResetDefaultControls();
    void ApplyAndClose();
    void CancelAndClose();
    void RevertUnsavedChanges();

    [[nodiscard]] static std::string FormatPercentText(float vol01);
    [[nodiscard]] static std::string FormatControlSchemeText(Engine::ControlSchemePreference scheme);
    [[nodiscard]] static std::string FormatKeyboardPresetText(Engine::KeyboardLayoutPreset preset);

    bool m_Open = false;
    bool m_Committed = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;

    Engine::UserSettingsData m_SavedSnapshot;
    Engine::UserSettingsData m_Working;

    std::array<StepperRowWidgets, 5> m_VolumeRows{};
    StepperRowWidgets m_ControlSchemeRow{};
    StepperRowWidgets m_KeyboardPresetRow{};
    uint64_t m_FullscreenBtnUUID = 0;
    uint64_t m_VSyncBtnUUID = 0;
    uint64_t m_PauseOnFocusLossBtnUUID = 0;
    uint64_t m_ResetControlsBtnUUID = 0;
    uint64_t m_ApplyBtnUUID = 0;
    uint64_t m_CancelBtnUUID = 0;
};

} // namespace Sandbox::UI

#endif // SANDBOX_SETTINGS_MENU_OVERLAY_H
