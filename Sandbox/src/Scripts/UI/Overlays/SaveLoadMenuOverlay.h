#ifndef SANDBOX_SAVE_LOAD_MENU_OVERLAY_H
#define SANDBOX_SAVE_LOAD_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/ConfirmModalOverlay.h"
#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <Engine/Data/SaveManager.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

enum class SaveLoadMode : uint8_t {
    NewGame = 0,
    Load = 1,
    Save = 2
};

/// @brief Multi-slot Save/Load/New-Game browser UI across 3 save slots (ZOrder = 248..252).
class SaveLoadMenuOverlay final : public IUIOverlay {
public:
    static constexpr uint32_t kSlotCount = 3;

    SaveLoadMode Mode = SaveLoadMode::Load;
    bool ConfirmLoad = false; // True in Pause Menu so loading warns about unsaved progress
    bool PauseSimulation = false;
    MenuOverlayStack* OwnerStack = nullptr;
    Engine::Scene* TargetSaveScene = nullptr;

    std::function<void()> OnActionCompleted;
    std::function<void()> OnBack;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool PausesSimulation() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;

    void RefreshSlots();

    [[nodiscard]] Engine::GameObject* GetSlotCardButton(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] Engine::GameObject* GetDeleteButton(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] Engine::GameObject* GetBackButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::UILabel* GetSlotTitleLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] Engine::UILabel* GetSlotStatusLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] Engine::UILabel* GetSlotStatsLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] Engine::UILabel* GetSlotDateLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept;
    [[nodiscard]] ConfirmModalOverlay& GetConfirmModal() noexcept;

private:
    struct SlotWidgets {
        uint64_t CardBtnUUID = 0;
        uint64_t DeleteBtnUUID = 0;
        uint64_t TitleLabelUUID = 0;
        uint64_t StatusLabelUUID = 0;
        uint64_t StatsLabelUUID = 0;
        uint64_t DateLabelUUID = 0;
    };

    void OnSlotClicked(uint32_t slotIndex);
    void OnDeleteClicked(uint32_t slotIndex);
    void OnBackClicked();

    void ExecuteStartNewGame(uint32_t slotIndex);
    void ExecuteLoadSlot(uint32_t slotIndex);
    void ExecuteSaveToSlot(uint32_t slotIndex);
    void ExecuteDeleteSlot(uint32_t slotIndex);

    void ShowConfirmation(const std::string& title,
                          const std::string& body,
                          const std::string& primaryLabel,
                          std::function<void()> onConfirm);
    void RebuildFocusGraph();

    [[nodiscard]] static std::string FormatDurationMMSS(float seconds);
    [[nodiscard]] static std::string FormatPlaytime(uint64_t seconds);
    [[nodiscard]] static std::string FormatUnixTimestamp(uint64_t unixSec);

    bool m_Open = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_BackBtnUUID = 0;
    std::array<SlotWidgets, kSlotCount> m_Slots{};
    std::array<Engine::SaveSlotMetadata, kSlotCount> m_CachedMeta{};
    ConfirmModalOverlay m_ConfirmModal;
};

} // namespace Sandbox::UI

#endif // SANDBOX_SAVE_LOAD_MENU_OVERLAY_H
