#include "Scripts/UI/Overlays/SaveLoadMenuOverlay.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/Overlays/ToastNotificationOverlay.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <vector>

namespace Sandbox::UI {

namespace {

Engine::UILabel* CreateCardSubLabel(Engine::Scene& scene,
                                    Engine::GameObject* parent,
                                    const std::string& name,
                                    const glm::vec2& offset,
                                    const glm::vec2& size,
                                    int zOrder,
                                    float scale,
                                    const glm::vec4& color,
                                    uint64_t& outUUID) {
    auto* go = scene.CreateGameObject(name);
    go->GetTransform()->SetParent(parent->GetTransform(), false);
    auto* lbl = WidgetBuilder::MakeLabel(*go, "", scale, Engine::TextAlignH::Left, Engine::TextAlignV::Middle);
    if (lbl) {
        lbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        lbl->rectTransform.Pivot = { 0.5f, 0.5f };
        lbl->rectTransform.AnchoredOffset = offset;
        lbl->rectTransform.Size = size;
        lbl->rectTransform.ZOrder = zOrder;
        lbl->color = color;
    }
    outUUID = go->GetUUID();
    return lbl;
}

} // namespace

void SaveLoadMenuOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);
    m_Open = true;
    if (PauseSimulation) {
        SimulationPauseStack::Acquire();
    }
    m_Scene = &scene;

    auto* backdrop = scene.CreateGameObject("SaveLoadOverlayBackdrop");
    if (!backdrop) {
        ENGINE_ERROR("SaveLoadMenuOverlay::Open failed to create backdrop GameObject");
        Close(&scene);
        return;
    }
    m_RootUUID = backdrop->GetUUID();
    WidgetBuilder::MakePanel(*backdrop, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 248,
                             { 0.02f, 0.02f, 0.04f, 0.75f }, /*ignoreSafeArea=*/true);

    auto* card = scene.CreateGameObject("SaveLoadOverlayPanel");
    card->GetTransform()->SetParent(backdrop->GetTransform(), false);
    WidgetBuilder::MakePanel(*card, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 700.0f, 520.0f }, 249,
                             { 0.07f, 0.06f, 0.11f, 0.96f });

    const char* headerTitle = "LOAD GAME";
    if (Mode == SaveLoadMode::NewGame) {
        headerTitle = "NEW GAME — SELECT SLOT";
    } else if (Mode == SaveLoadMode::Save) {
        headerTitle = "SAVE GAME";
    }

    auto* headerGo = scene.CreateGameObject("SaveLoadHeader");
    headerGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* headerLbl = WidgetBuilder::MakeLabel(*headerGo, headerTitle, 1.1f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        headerLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        headerLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        headerLbl->rectTransform.AnchoredOffset = { 0.0f, 222.0f };
        headerLbl->rectTransform.Size = { 620.0f, 38.0f };
        headerLbl->rectTransform.ZOrder = 250;
    }

    constexpr float kFirstRowY = 128.0f;
    constexpr float kRowSpacingY = 120.0f;
    constexpr float kCardCenterX = -65.0f;
    constexpr float kDeleteCenterX = 262.0f;
    const glm::vec2 kCardSize{ 510.0f, 106.0f };
    const glm::vec2 kDeleteSize{ 110.0f, 106.0f };

    for (uint32_t i = 0; i < kSlotCount; ++i) {
        const float rowY = kFirstRowY - static_cast<float>(i) * kRowSpacingY;
        const std::string suffix = std::to_string(i + 1);

        auto* slotBtnGo = WidgetBuilder::MakeButton(
            scene,
            "Btn_SlotCard_" + suffix,
            card,
            { kCardCenterX, rowY },
            kCardSize,
            251,
            { 0.16f, 0.14f, 0.23f, 0.96f },
            "",
            0.75f,
            [this, i]() { OnSlotClicked(i); });
        m_Slots[i].CardBtnUUID = slotBtnGo ? slotBtnGo->GetUUID() : 0;

        CreateCardSubLabel(scene, slotBtnGo, "SlotTitle_" + suffix, { kCardCenterX, rowY + 33.0f },
                           { 470.0f, 24.0f }, 252, 0.84f, { 0.98f, 0.95f, 0.86f, 1.0f },
                           m_Slots[i].TitleLabelUUID);
        CreateCardSubLabel(scene, slotBtnGo, "SlotStatus_" + suffix, { kCardCenterX, rowY + 9.0f },
                           { 470.0f, 22.0f }, 252, 0.72f, { 0.82f, 0.88f, 0.98f, 1.0f },
                           m_Slots[i].StatusLabelUUID);
        CreateCardSubLabel(scene, slotBtnGo, "SlotStats_" + suffix, { kCardCenterX, rowY - 14.0f },
                           { 470.0f, 20.0f }, 252, 0.60f, { 0.78f, 0.78f, 0.84f, 1.0f },
                           m_Slots[i].StatsLabelUUID);
        CreateCardSubLabel(scene, slotBtnGo, "SlotDate_" + suffix, { kCardCenterX, rowY - 35.0f },
                           { 470.0f, 20.0f }, 252, 0.58f, { 0.65f, 0.66f, 0.74f, 1.0f },
                           m_Slots[i].DateLabelUUID);

        auto* delBtnGo = WidgetBuilder::MakeButton(
            scene,
            "Btn_SlotDelete_" + suffix,
            card,
            { kDeleteCenterX, rowY },
            kDeleteSize,
            251,
            { 0.36f, 0.15f, 0.18f, 0.96f },
            "Delete",
            0.76f,
            [this, i]() { OnDeleteClicked(i); });
        m_Slots[i].DeleteBtnUUID = delBtnGo ? delBtnGo->GetUUID() : 0;
    }

    auto* backBtnGo = WidgetBuilder::MakeButton(
        scene,
        "Btn_SaveLoadBack",
        card,
        { 0.0f, -214.0f },
        { 220.0f, 44.0f },
        251,
        { 0.24f, 0.21f, 0.32f, 0.96f },
        "Back",
        0.85f,
        [this]() { OnBackClicked(); });
    m_BackBtnUUID = backBtnGo ? backBtnGo->GetUUID() : 0;

    RefreshSlots();
    ENGINE_INFO("SaveLoadMenuOverlay: Opened (mode={}, confirmLoad={}, pauseSim={})",
                static_cast<int>(Mode), ConfirmLoad, PauseSimulation);
}

void SaveLoadMenuOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (m_ConfirmModal.IsOpen()) {
        m_ConfirmModal.Close(targetScene);
    }
    if (m_Open) {
        m_Open = false;
        if (PauseSimulation) {
            SimulationPauseStack::Release();
        }
        ENGINE_INFO("SaveLoadMenuOverlay: Closed (mode={})", static_cast<int>(Mode));
    }
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_BackBtnUUID = 0;
    m_Slots = {};
    m_Scene = nullptr;
}

bool SaveLoadMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool SaveLoadMenuOverlay::PausesSimulation() const noexcept {
    return PauseSimulation;
}

bool SaveLoadMenuOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* SaveLoadMenuOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        if (auto* cardGo = GetSlotCardButton(scene, i)) {
            if (auto* btn = cardGo->GetComponent<Engine::UIButtonComponent>(); btn && btn->CanInteract()) {
                return cardGo;
            }
        }
    }
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        if (auto* delGo = GetDeleteButton(scene, i)) {
            if (auto* btn = delGo->GetComponent<Engine::UIButtonComponent>(); btn && btn->CanInteract()) {
                return delGo;
            }
        }
    }
    return GetBackButton(scene);
}

void SaveLoadMenuOverlay::RefreshSlots() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("SaveLoadMenuOverlay::RefreshSlots skipped: no active scene");
        return;
    }

    const auto slots = Engine::SaveManager::ListSlots(kSlotCount);
    for (uint32_t i = 0; i < kSlotCount; ++i) {
        const Engine::SaveSlotMetadata meta = (i < slots.size()) ? slots[i] : Engine::SaveSlotMetadata{};
        m_CachedMeta[i] = meta;

        auto* titleLbl = GetSlotTitleLabel(*m_Scene, i);
        auto* statusLbl = GetSlotStatusLabel(*m_Scene, i);
        auto* statsLbl = GetSlotStatsLabel(*m_Scene, i);
        auto* dateLbl = GetSlotDateLabel(*m_Scene, i);
        auto* cardGo = GetSlotCardButton(*m_Scene, i);
        auto* delGo = GetDeleteButton(*m_Scene, i);

        const std::string defaultName = "Slot " + std::to_string(i + 1);
        if (titleLbl) {
            if (meta.Exists && !meta.Corrupt && !meta.ProfileName.empty() && meta.ProfileName != defaultName) {
                titleLbl->text = defaultName + " — " + meta.ProfileName;
            } else {
                titleLbl->text = defaultName;
            }
        }

        if (!meta.Exists) {
            if (statusLbl) {
                statusLbl->text = "Empty Slot";
                statusLbl->color = { 0.65f, 0.67f, 0.74f, 1.0f };
            }
            if (statsLbl) statsLbl->text = "No saved data";
            if (dateLbl) dateLbl->text = "";
        } else if (meta.Corrupt) {
            ENGINE_WARN("SaveLoadMenuOverlay: Save slot {} failed integrity check (corrupt)", i + 1);
            if (statusLbl) {
                statusLbl->text = "Corrupt Save — Delete to Reuse";
                statusLbl->color = { 0.96f, 0.40f, 0.36f, 1.0f };
            }
            if (statsLbl) statsLbl->text = "File integrity check failed";
            if (dateLbl) dateLbl->text = "";
        } else {
            if (statusLbl) {
                if (meta.HasActiveRun) {
                    const uint32_t waveDisplay = meta.ActiveRunWave + 1u;
                    statusLbl->text = "Active Run — Wave " + std::to_string(waveDisplay) +
                                      " (" + FormatDurationMMSS(meta.ActiveRunElapsedSec) + ")";
                    statusLbl->color = { 0.98f, 0.78f, 0.36f, 1.0f };
                } else {
                    statusLbl->text = meta.RecoveredFromBackup
                        ? "Sanctuary Hub [Recovered]"
                        : "Sanctuary Hub";
                    statusLbl->color = { 0.64f, 0.92f, 0.74f, 1.0f };
                }
            }
            if (statsLbl) {
                statsLbl->text = "Ashes: " + std::to_string(meta.BankedAshes) +
                                 "  |  Runs: " + std::to_string(meta.TotalRuns) +
                                 "  |  Best: " + FormatDurationMMSS(static_cast<float>(meta.BestSurvivalSeconds)) +
                                 "  |  Playtime: " + FormatPlaytime(meta.TotalPlaytimeSec);
            }
            if (dateLbl) {
                dateLbl->text = "Last Saved: " + FormatUnixTimestamp(meta.LastSavedUnixSec);
            }
        }

        const bool cardInteractable = (Mode == SaveLoadMode::Load)
            ? (meta.Exists && !meta.Corrupt)
            : true;
        if (cardGo) {
            if (auto* cardBtn = cardGo->GetComponent<Engine::UIButtonComponent>()) {
                cardBtn->Interactable = cardInteractable;
                cardBtn->SetState(cardInteractable ? Engine::ButtonState::Normal : Engine::ButtonState::Disabled);
            }
        }
        if (delGo) {
            if (auto* delBtn = delGo->GetComponent<Engine::UIButtonComponent>()) {
                delBtn->Interactable = meta.Exists;
                delBtn->SetState(meta.Exists ? Engine::ButtonState::Normal : Engine::ButtonState::Disabled);
            }
        }
    }

    RebuildFocusGraph();
    ENGINE_DEBUG("SaveLoadMenuOverlay: Refreshed {} save slot(s)", kSlotCount);
}

Engine::GameObject* SaveLoadMenuOverlay::GetSlotCardButton(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].CardBtnUUID == 0) {
        return nullptr;
    }
    return scene.FindGameObjectByUUID(m_Slots[slotIndex].CardBtnUUID);
}

Engine::GameObject* SaveLoadMenuOverlay::GetDeleteButton(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].DeleteBtnUUID == 0) {
        return nullptr;
    }
    return scene.FindGameObjectByUUID(m_Slots[slotIndex].DeleteBtnUUID);
}

Engine::GameObject* SaveLoadMenuOverlay::GetBackButton(Engine::Scene& scene) const noexcept {
    return (m_BackBtnUUID != 0) ? scene.FindGameObjectByUUID(m_BackBtnUUID) : nullptr;
}

Engine::UILabel* SaveLoadMenuOverlay::GetSlotTitleLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].TitleLabelUUID == 0) return nullptr;
    auto* go = scene.FindGameObjectByUUID(m_Slots[slotIndex].TitleLabelUUID);
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* SaveLoadMenuOverlay::GetSlotStatusLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].StatusLabelUUID == 0) return nullptr;
    auto* go = scene.FindGameObjectByUUID(m_Slots[slotIndex].StatusLabelUUID);
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* SaveLoadMenuOverlay::GetSlotStatsLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].StatsLabelUUID == 0) return nullptr;
    auto* go = scene.FindGameObjectByUUID(m_Slots[slotIndex].StatsLabelUUID);
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* SaveLoadMenuOverlay::GetSlotDateLabel(Engine::Scene& scene, uint32_t slotIndex) const noexcept {
    if (slotIndex >= kSlotCount || m_Slots[slotIndex].DateLabelUUID == 0) return nullptr;
    auto* go = scene.FindGameObjectByUUID(m_Slots[slotIndex].DateLabelUUID);
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

ConfirmModalOverlay& SaveLoadMenuOverlay::GetConfirmModal() noexcept {
    return m_ConfirmModal;
}

void SaveLoadMenuOverlay::OnSlotClicked(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    if (slotIndex >= kSlotCount || !m_Scene) {
        ENGINE_WARN("SaveLoadMenuOverlay::OnSlotClicked ignored invalid slot {} or null scene", slotIndex);
        return;
    }
    const auto& meta = m_CachedMeta[slotIndex];
    const std::string slotLabel = "Slot " + std::to_string(slotIndex + 1);

    if (Mode == SaveLoadMode::NewGame) {
        ENGINE_DEBUG("SaveLoadMenuOverlay: NewGame slot {} clicked (exists={})", slotIndex + 1, meta.Exists);
        if (!meta.Exists) {
            ExecuteStartNewGame(slotIndex);
        } else {
            ShowConfirmation(
                "Overwrite " + slotLabel + "?",
                "Starting a new game will overwrite existing save data in " + slotLabel + ".",
                "Overwrite",
                [this, slotIndex]() { ExecuteStartNewGame(slotIndex); });
        }
        return;
    }

    if (Mode == SaveLoadMode::Load) {
        if (!meta.Exists || meta.Corrupt) {
            ENGINE_WARN("SaveLoadMenuOverlay: Load blocked for slot {} (exists={}, corrupt={})",
                        slotIndex + 1, meta.Exists, meta.Corrupt);
            return;
        }
        ENGINE_DEBUG("SaveLoadMenuOverlay: Load slot {} clicked (confirmLoad={})", slotIndex + 1, ConfirmLoad);
        if (!ConfirmLoad) {
            ExecuteLoadSlot(slotIndex);
        } else {
            ShowConfirmation(
                "Load " + slotLabel + "?",
                "Load " + slotLabel + "? Unsaved progress will be lost.",
                "Load",
                [this, slotIndex]() { ExecuteLoadSlot(slotIndex); });
        }
        return;
    }

    // SaveLoadMode::Save
    const bool savingOverDifferentSlot =
        (slotIndex != RunSessionManager::Get().SlotIndex) && meta.Exists;
    ENGINE_DEBUG("SaveLoadMenuOverlay: Save slot {} clicked (overwritePrompt={})", slotIndex + 1, savingOverDifferentSlot);
    if (savingOverDifferentSlot) {
        ShowConfirmation(
            "Overwrite " + slotLabel + "?",
            "Saving to " + slotLabel + " will overwrite its existing save data.",
            "Overwrite",
            [this, slotIndex]() { ExecuteSaveToSlot(slotIndex); });
    } else {
        ExecuteSaveToSlot(slotIndex);
    }
}

void SaveLoadMenuOverlay::OnDeleteClicked(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    if (slotIndex >= kSlotCount || !m_Scene || !m_CachedMeta[slotIndex].Exists) {
        ENGINE_WARN("SaveLoadMenuOverlay::OnDeleteClicked ignored for slot {}", slotIndex + 1);
        return;
    }
    const std::string slotLabel = "Slot " + std::to_string(slotIndex + 1);
    ENGINE_DEBUG("SaveLoadMenuOverlay: Requesting delete confirmation for {}", slotLabel);
    ShowConfirmation(
        "Delete " + slotLabel + "?",
        "Permanently delete " + slotLabel + "? This action cannot be undone.",
        "Delete",
        [this, slotIndex]() { ExecuteDeleteSlot(slotIndex); });
}

void SaveLoadMenuOverlay::OnBackClicked() {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("SaveLoadMenuOverlay: Back clicked");
    auto cb = OnBack;
    auto* owner = OwnerStack;
    auto* sc = m_Scene;
    if (owner && sc && owner->Top() == this) {
        owner->Pop(*sc);
    } else {
        Close(sc);
    }
    if (cb) {
        cb();
    }
}

void SaveLoadMenuOverlay::ExecuteStartNewGame(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("SaveLoadMenuOverlay: Starting new game in slot {}", slotIndex + 1);
    auto doneCb = OnActionCompleted;
    auto* owner = OwnerStack;
    auto* sc = m_Scene;
    if (owner && sc) {
        owner->Clear(sc);
    } else {
        Close(sc);
    }
    RunSessionManager::Get().StartNewGame(slotIndex);
    if (doneCb) {
        doneCb();
    }
}

void SaveLoadMenuOverlay::ExecuteLoadSlot(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("SaveLoadMenuOverlay: Loading slot {} and entering game", slotIndex + 1);
    auto doneCb = OnActionCompleted;
    auto* owner = OwnerStack;
    auto* sc = m_Scene;
    if (owner && sc) {
        owner->Clear(sc);
    } else {
        Close(sc);
    }
    RunSessionManager::Get().LoadSlotAndEnter(slotIndex);
    if (doneCb) {
        doneCb();
    }
}

void SaveLoadMenuOverlay::ExecuteSaveToSlot(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("SaveLoadMenuOverlay::ExecuteSaveToSlot skipped: no active scene");
        return;
    }
    Engine::Scene* saveTarget = TargetSaveScene ? TargetSaveScene : m_Scene;
    const bool ok = RunSessionManager::Get().SaveCurrentGameToSlot(slotIndex, saveTarget);
    if (ok) {
        ENGINE_INFO("SaveLoadMenuOverlay: Saved game to slot {}", slotIndex + 1);
    } else {
        ENGINE_ERROR("SaveLoadMenuOverlay: Failed to save game to slot {}", slotIndex + 1);
    }
    const std::string slotLabel = "Slot " + std::to_string(slotIndex + 1);
    ToastNotificationOverlay::ShowTransient(
        *m_Scene,
        ok ? ("Game Saved — " + slotLabel) : "Save Failed — Check Disk Permissions",
        !ok);
    RefreshSlots();
    if (ok && OnActionCompleted) {
        OnActionCompleted();
    }
}

void SaveLoadMenuOverlay::ExecuteDeleteSlot(uint32_t slotIndex) {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("SaveLoadMenuOverlay::ExecuteDeleteSlot skipped: no active scene");
        return;
    }
    RunSessionManager::Get().DeleteSlot(slotIndex);
    ENGINE_INFO("SaveLoadMenuOverlay: Deleted save slot {}", slotIndex + 1);
    ToastNotificationOverlay::ShowTransient(*m_Scene, "Deleted Slot " + std::to_string(slotIndex + 1));
    RefreshSlots();
}

void SaveLoadMenuOverlay::ShowConfirmation(const std::string& title,
                                           const std::string& body,
                                           const std::string& primaryLabel,
                                           std::function<void()> onConfirm) {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("SaveLoadMenuOverlay::ShowConfirmation skipped: no active scene");
        return;
    }
    ENGINE_DEBUG("SaveLoadMenuOverlay: Showing confirmation modal '{}' (primary='{}')", title, primaryLabel);
    m_ConfirmModal.Title = title;
    m_ConfirmModal.Body = body;
    m_ConfirmModal.PrimaryLabel = primaryLabel;
    m_ConfirmModal.SecondaryLabel = "Cancel";
    m_ConfirmModal.FocusCancelByDefault = true;
    m_ConfirmModal.PauseSimulation = false;
    m_ConfirmModal.OwnerStack = OwnerStack;
    m_ConfirmModal.OnConfirm = std::move(onConfirm);
    m_ConfirmModal.OnCancel = nullptr;

    if (OwnerStack && OwnerStack->Contains(this)) {
        OwnerStack->Push(&m_ConfirmModal, *m_Scene);
    } else {
        m_ConfirmModal.Open(*m_Scene);
        if (auto* focusGo = m_ConfirmModal.GetInitialFocusButton(*m_Scene)) {
            Engine::UIButtonComponent::SetFocusedButton(focusGo->GetComponent<Engine::UIButtonComponent>());
        }
    }
}

void SaveLoadMenuOverlay::RebuildFocusGraph() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        return;
    }
    std::vector<std::vector<Engine::GameObject*>> rows;
    rows.reserve(kSlotCount + 1);

    for (uint32_t i = 0; i < kSlotCount; ++i) {
        std::vector<Engine::GameObject*> row;
        auto* cardGo = GetSlotCardButton(*m_Scene, i);
        auto* delGo = GetDeleteButton(*m_Scene, i);
        if (cardGo) {
            if (auto* btn = cardGo->GetComponent<Engine::UIButtonComponent>()) {
                btn->SetNeighbors(0, 0, 0, 0);
                if (btn->CanInteract()) {
                    row.push_back(cardGo);
                }
            }
        }
        if (delGo) {
            if (auto* btn = delGo->GetComponent<Engine::UIButtonComponent>()) {
                btn->SetNeighbors(0, 0, 0, 0);
                if (btn->CanInteract()) {
                    row.push_back(delGo);
                }
            }
        }
        if (!row.empty()) {
            rows.push_back(std::move(row));
        }
    }

    if (auto* backGo = GetBackButton(*m_Scene)) {
        if (auto* backBtn = backGo->GetComponent<Engine::UIButtonComponent>()) {
            backBtn->SetNeighbors(0, 0, 0, 0);
            if (backBtn->CanInteract()) {
                rows.push_back({ backGo });
            }
        }
    }

    WidgetBuilder::WireGridFocus(rows, /*wrapHorizontal=*/true, /*wrapVertical=*/true);
    ENGINE_DEBUG("SaveLoadMenuOverlay: Rebuilt focus graph ({} row(s))", rows.size());

    // If current focus belonged to a button that just became disabled, relocate focus cleanly
    auto* focused = Engine::UIButtonComponent::GetFocusedButton();
    if (focused && !focused->CanInteract()) {
        if (auto* fallbackGo = GetInitialFocusButton(*m_Scene)) {
            Engine::UIButtonComponent::SetFocusedButton(fallbackGo->GetComponent<Engine::UIButtonComponent>());
        } else {
            Engine::UIButtonComponent::ClearFocus();
        }
    }
}

std::string SaveLoadMenuOverlay::FormatDurationMMSS(float seconds) {
    const int totalSec = std::max(0, static_cast<int>(seconds));
    const int mins = totalSec / 60;
    const int secs = totalSec % 60;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
    return std::string(buf);
}

std::string SaveLoadMenuOverlay::FormatPlaytime(uint64_t seconds) {
    const uint64_t minsTotal = seconds / 60ULL;
    const uint64_t hours = minsTotal / 60ULL;
    const uint64_t mins = minsTotal % 60ULL;
    char buf[32];
    if (hours > 0ULL) {
        std::snprintf(buf, sizeof(buf), "%lluh %02llum",
                      static_cast<unsigned long long>(hours),
                      static_cast<unsigned long long>(mins));
    } else {
        const uint64_t secs = seconds % 60ULL;
        std::snprintf(buf, sizeof(buf), "%02llu:%02llu",
                      static_cast<unsigned long long>(mins),
                      static_cast<unsigned long long>(secs));
    }
    return std::string(buf);
}

std::string SaveLoadMenuOverlay::FormatUnixTimestamp(uint64_t unixSec) {
    if (unixSec == 0ULL) {
        return "Never";
    }
    const std::time_t t = static_cast<std::time_t>(unixSec);
    std::tm tmBuf{};
#ifdef _WIN32
    if (localtime_s(&tmBuf, &t) != 0) {
        return "Unknown";
    }
#else
    if (!localtime_r(&t, &tmBuf)) {
        return "Unknown";
    }
#endif
    char buf[32];
    if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmBuf) == 0) {
        return "Unknown";
    }
    return std::string(buf);
}

} // namespace Sandbox::UI
