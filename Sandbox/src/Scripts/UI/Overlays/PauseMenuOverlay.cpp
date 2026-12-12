#include "Scripts/UI/Overlays/PauseMenuOverlay.h"

#include "Scene/AlphaRunScene.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/Overlays/ToastNotificationOverlay.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Sandbox::UI {

namespace {

void EnablePortraitCenterOverride(Engine::UIRectTransform& rect) noexcept {
    rect.UsePortraitOverride = true;
    rect.PortraitAnchorOverride = Engine::UIAnchor::Center;
}

void ApplyPortraitOverrideToButton(Engine::GameObject* go) {
    if (!go) {
        return;
    }
    if (auto* p = go->GetComponent<Engine::UIPanel>()) {
        EnablePortraitCenterOverride(p->rectTransform);
    }
    if (auto* l = go->GetComponent<Engine::UILabel>()) {
        EnablePortraitCenterOverride(l->rectTransform);
    }
}

std::string FormatDurationMMSS(float seconds) {
    const int totalSec = std::max(0, static_cast<int>(std::floor(seconds)));
    const int mins = totalSec / 60;
    const int secs = totalSec % 60;
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%02d:%02d", mins, secs);
    return std::string(buf);
}

std::string BuildContextSubtitle(Engine::Scene& scene, bool inAlphaRun) {
    if (inAlphaRun) {
        uint32_t waveDisplay = 1u;
        float elapsedSec = 0.0f;
        for (const auto& go : scene.GetGameObjects()) {
            if (!go || go->IsPendingDestroy()) {
                continue;
            }
            if (const auto* wd = go->GetComponent<WaveDirectorComponent>()) {
                waveDisplay = static_cast<uint32_t>(wd->GetCurrentPhase()) + 1u;
                elapsedSec = wd->GetElapsedSeconds();
                break;
            }
        }
        return "Night Survival | Wave " + std::to_string(waveDisplay) + " | " + FormatDurationMMSS(elapsedSec);
    }

    const uint32_t slotDisplay = RunSessionManager::Get().SlotIndex + 1u;
    return "Sanctuary Hub | Slot " + std::to_string(slotDisplay);
}

} // namespace

void PauseMenuOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    if (m_Open) {
        ENGINE_WARN("PauseMenuOverlay::Open ignored: overlay is already open");
        return;
    }
    m_Open = true;
    m_Scene = &scene;
    SimulationPauseStack::Acquire();

    const bool inAlphaRun = AlphaRunScene::IsAlphaScene(scene);
    const glm::vec2 cardSize = inAlphaRun ? glm::vec2{ 500.0f, 510.0f } : glm::vec2{ 500.0f, 460.0f };
    const float headerY = inAlphaRun ? 208.0f : 184.0f;
    const float subtitleY = inAlphaRun ? 172.0f : 148.0f;

    auto* backdrop = scene.CreateGameObject("PauseOverlayBackdrop");
    m_RootUUID = backdrop ? backdrop->GetUUID() : 0;
    WidgetBuilder::MakePanel(*backdrop, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 240,
                             { 0.02f, 0.02f, 0.04f, 0.72f }, /*ignoreSafeArea=*/true);

    auto* card = scene.CreateGameObject("PauseOverlayCard");
    m_CardUUID = card ? card->GetUUID() : 0;
    card->GetTransform()->SetParent(backdrop->GetTransform(), false);
    if (auto* cardPanel = WidgetBuilder::MakePanel(
            *card, Engine::UIAnchor::Center, { 0.0f, 0.0f }, cardSize, 241, { 0.07f, 0.06f, 0.11f, 0.95f })) {
        EnablePortraitCenterOverride(cardPanel->rectTransform);
    }

    auto* headerGo = scene.CreateGameObject("PauseHeader");
    m_HeaderLabelUUID = headerGo ? headerGo->GetUUID() : 0;
    headerGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* headerLbl = WidgetBuilder::MakeLabel(
            *headerGo, "PAUSED", 1.3f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        headerLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        headerLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        headerLbl->rectTransform.AnchoredOffset = { 0.0f, headerY };
        headerLbl->rectTransform.Size = { 440.0f, 44.0f };
        headerLbl->rectTransform.ZOrder = 242;
        headerLbl->dropShadow = true;
        headerLbl->color = { 1.0f, 0.88f, 0.56f, 1.0f };
        EnablePortraitCenterOverride(headerLbl->rectTransform);
    }

    auto* subtitleGo = scene.CreateGameObject("PauseContextSubtitle");
    m_ContextSubtitleLabelUUID = subtitleGo ? subtitleGo->GetUUID() : 0;
    subtitleGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* subtitleLbl = WidgetBuilder::MakeLabel(
            *subtitleGo, BuildContextSubtitle(scene, inAlphaRun), 0.72f,
            Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        subtitleLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        subtitleLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        subtitleLbl->rectTransform.AnchoredOffset = { 0.0f, subtitleY };
        subtitleLbl->rectTransform.Size = { 460.0f, 26.0f };
        subtitleLbl->rectTransform.ZOrder = 242;
        subtitleLbl->dropShadow = true;
        subtitleLbl->color = { 0.80f, 0.84f, 0.94f, 0.92f };
        EnablePortraitCenterOverride(subtitleLbl->rectTransform);
    }

    std::vector<Engine::GameObject*> buttons;
    buttons.reserve(7);
    float nextY = inAlphaRun ? 116.0f : 90.0f;
    constexpr float kPitchY = 50.0f;
    const glm::vec2 kBtnSize{ 320.0f, 42.0f };

    auto makePauseBtn = [&](const char* objName, const char* labelText, std::function<void()> onClick) {
        auto* go = WidgetBuilder::MakeButton(
            scene, objName, card, { 0.0f, nextY }, kBtnSize, 242,
            { 0.24f, 0.20f, 0.30f, 0.96f }, labelText, 0.82f, std::move(onClick));
        ApplyPortraitOverrideToButton(go);
        nextY -= kPitchY;
        buttons.push_back(go);
        return go;
    };

    auto* resumeGo = makePauseBtn("Btn_PauseResume", "Resume", [this]() { HandleResume(); });
    m_ResumeButtonUUID = resumeGo ? resumeGo->GetUUID() : 0;

    auto* saveGo = makePauseBtn("Btn_PauseSave", "Save Game", [this]() { HandleSaveGame(); });
    m_SaveButtonUUID = saveGo ? saveGo->GetUUID() : 0;

    auto* loadGo = makePauseBtn("Btn_PauseLoad", "Load Game", [this]() { HandleLoadGame(); });
    m_LoadButtonUUID = loadGo ? loadGo->GetUUID() : 0;

    auto* settingsGo = makePauseBtn("Btn_PauseSettings", "Settings", [this]() { HandleSettings(); });
    m_SettingsButtonUUID = settingsGo ? settingsGo->GetUUID() : 0;

    if (inAlphaRun) {
        auto* returnSanctuaryGo = makePauseBtn(
            "Btn_PauseReturnSanctuary", "Return to Sanctuary", [this]() { HandleReturnToSanctuary(); });
        m_ReturnSanctuaryButtonUUID = returnSanctuaryGo ? returnSanctuaryGo->GetUUID() : 0;
    } else {
        m_ReturnSanctuaryButtonUUID = 0;
    }

    auto* returnMainGo = makePauseBtn(
        "Btn_PauseMainMenu", "Return to Main Menu", [this]() { HandleReturnToMainMenu(); });
    m_ReturnMainMenuButtonUUID = returnMainGo ? returnMainGo->GetUUID() : 0;

    auto* exitGo = makePauseBtn("Btn_PauseExitDesktop", "Exit to Desktop", [this]() { HandleExitToDesktop(); });
    m_ExitButtonUUID = exitGo ? exitGo->GetUUID() : 0;

    WidgetBuilder::WireVerticalFocus(buttons, true);
    ENGINE_INFO("PauseMenuOverlay: Opened (inAlphaRun={})", inAlphaRun);
}

void PauseMenuOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (m_ConfirmModal.IsOpen()) {
        m_ConfirmModal.Close(targetScene);
    }
    if (m_SaveLoadOverlay.IsOpen()) {
        m_SaveLoadOverlay.Close(targetScene);
    }
    if (m_SettingsOverlay.IsOpen()) {
        m_SettingsOverlay.Close(targetScene);
    }
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
        ENGINE_INFO("PauseMenuOverlay: Closed");
    }
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_CardUUID = 0;
    m_HeaderLabelUUID = 0;
    m_ContextSubtitleLabelUUID = 0;
    m_ResumeButtonUUID = 0;
    m_SaveButtonUUID = 0;
    m_LoadButtonUUID = 0;
    m_SettingsButtonUUID = 0;
    m_ReturnSanctuaryButtonUUID = 0;
    m_ReturnMainMenuButtonUUID = 0;
    m_ExitButtonUUID = 0;
    m_Scene = nullptr;
}

bool PauseMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool PauseMenuOverlay::PausesSimulation() const noexcept {
    return true;
}

bool PauseMenuOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* PauseMenuOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    return GetResumeButton(scene);
}

Engine::GameObject* PauseMenuOverlay::GetRootBackdrop(Engine::Scene& scene) const noexcept {
    return (m_RootUUID != 0) ? scene.FindGameObjectByUUID(m_RootUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetCardPanel(Engine::Scene& scene) const noexcept {
    return (m_CardUUID != 0) ? scene.FindGameObjectByUUID(m_CardUUID) : nullptr;
}

Engine::UILabel* PauseMenuOverlay::GetHeaderLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_HeaderLabelUUID != 0) ? scene.FindGameObjectByUUID(m_HeaderLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* PauseMenuOverlay::GetContextSubtitleLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_ContextSubtitleLabelUUID != 0) ? scene.FindGameObjectByUUID(m_ContextSubtitleLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetResumeButton(Engine::Scene& scene) const noexcept {
    return (m_ResumeButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ResumeButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetSaveButton(Engine::Scene& scene) const noexcept {
    return (m_SaveButtonUUID != 0) ? scene.FindGameObjectByUUID(m_SaveButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetLoadButton(Engine::Scene& scene) const noexcept {
    return (m_LoadButtonUUID != 0) ? scene.FindGameObjectByUUID(m_LoadButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetSettingsButton(Engine::Scene& scene) const noexcept {
    return (m_SettingsButtonUUID != 0) ? scene.FindGameObjectByUUID(m_SettingsButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetReturnSanctuaryButton(Engine::Scene& scene) const noexcept {
    return (m_ReturnSanctuaryButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ReturnSanctuaryButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetReturnMainMenuButton(Engine::Scene& scene) const noexcept {
    return (m_ReturnMainMenuButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ReturnMainMenuButtonUUID) : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetExitButton(Engine::Scene& scene) const noexcept {
    return (m_ExitButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ExitButtonUUID) : nullptr;
}

ConfirmModalOverlay& PauseMenuOverlay::GetConfirmModal() noexcept {
    return m_ConfirmModal;
}

SaveLoadMenuOverlay& PauseMenuOverlay::GetSaveLoadOverlay() noexcept {
    return m_SaveLoadOverlay;
}

SettingsMenuOverlay& PauseMenuOverlay::GetSettingsOverlay() noexcept {
    return m_SettingsOverlay;
}

void PauseMenuOverlay::PushSubOverlay(IUIOverlay* subOverlay) {
    ENGINE_TRACE_FUNC();
    if (!m_Scene || !subOverlay) {
        ENGINE_WARN("PauseMenuOverlay::PushSubOverlay ignored (hasScene={}, hasOverlay={})", m_Scene != nullptr, subOverlay != nullptr);
        return;
    }
    if (OwnerStack && OwnerStack->Contains(this)) {
        ENGINE_DEBUG("PauseMenuOverlay: Pushing sub-overlay onto OwnerStack");
        OwnerStack->Push(subOverlay, *m_Scene);
    } else {
        ENGINE_DEBUG("PauseMenuOverlay: Opening sub-overlay directly without OwnerStack");
        subOverlay->Open(*m_Scene);
        if (auto* focusGo = subOverlay->GetInitialFocusButton(*m_Scene)) {
            Engine::UIButtonComponent::SetFocusedButton(focusGo->GetComponent<Engine::UIButtonComponent>());
        }
    }
}

void PauseMenuOverlay::HandleResume() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("PauseMenuOverlay: Resume requested");
    if (OnResumeRequested) {
        OnResumeRequested();
    } else if (OwnerStack && m_Scene && OwnerStack->Top() == this) {
        OwnerStack->Pop(*m_Scene);
    } else {
        Close(m_Scene);
    }
}

void PauseMenuOverlay::HandleSaveGame() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleSaveGame skipped: no active scene");
        return;
    }

    if (AlphaRunScene::IsAlphaScene(*m_Scene)) {
        const uint32_t slot = RunSessionManager::Get().SlotIndex;
        const bool ok = RunSessionManager::Get().SaveCurrentGame(m_Scene);
        if (ok) {
            ENGINE_INFO("PauseMenuOverlay: Quick-saved active run to slot {}", slot + 1);
        } else {
            ENGINE_ERROR("PauseMenuOverlay: Quick-save failed for slot {}", slot + 1);
        }
        ToastNotificationOverlay::ShowTransient(
            *m_Scene,
            ok ? ("Game Saved - Slot " + std::to_string(slot + 1)) : "Save Failed - Check Disk Permissions",
            !ok);
        return;
    }

    ENGINE_DEBUG("PauseMenuOverlay: Opening SaveLoadMenuOverlay in Save mode");
    m_SaveLoadOverlay.Mode = SaveLoadMode::Save;
    m_SaveLoadOverlay.ConfirmLoad = false;
    m_SaveLoadOverlay.PauseSimulation = false;
    m_SaveLoadOverlay.OwnerStack = OwnerStack;
    m_SaveLoadOverlay.TargetSaveScene = m_Scene;
    m_SaveLoadOverlay.OnActionCompleted = nullptr;
    m_SaveLoadOverlay.OnBack = nullptr;
    PushSubOverlay(&m_SaveLoadOverlay);
}

void PauseMenuOverlay::HandleLoadGame() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleLoadGame skipped: no active scene");
        return;
    }

    ENGINE_DEBUG("PauseMenuOverlay: Opening SaveLoadMenuOverlay in Load mode");
    m_SaveLoadOverlay.Mode = SaveLoadMode::Load;
    m_SaveLoadOverlay.ConfirmLoad = true;
    m_SaveLoadOverlay.PauseSimulation = false;
    m_SaveLoadOverlay.OwnerStack = OwnerStack;
    m_SaveLoadOverlay.TargetSaveScene = m_Scene;
    m_SaveLoadOverlay.OnActionCompleted = []() {
        ENGINE_INFO("PauseMenuOverlay: Load action completed; resetting pause stack and unblocking input");
        SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
    };
    m_SaveLoadOverlay.OnBack = nullptr;
    PushSubOverlay(&m_SaveLoadOverlay);
}

void PauseMenuOverlay::HandleSettings() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleSettings skipped: no active scene");
        return;
    }
    ENGINE_DEBUG("PauseMenuOverlay: Opening SettingsMenuOverlay");
    m_SettingsOverlay.PauseSimulation = false;
    m_SettingsOverlay.OwnerStack = OwnerStack;
    m_SettingsOverlay.OnApplied = nullptr;
    m_SettingsOverlay.OnCancelled = nullptr;
    PushSubOverlay(&m_SettingsOverlay);
}

void PauseMenuOverlay::HandleReturnToSanctuary() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleReturnToSanctuary skipped: no active scene");
        return;
    }

    ENGINE_DEBUG("PauseMenuOverlay: Prompting Return to Sanctuary confirmation");
    m_ConfirmModal.Title = "Return to Sanctuary?";
    m_ConfirmModal.Body = "Save mid-run progress or abandon the current run?";
    m_ConfirmModal.PrimaryLabel = "Save & Return";
    m_ConfirmModal.SecondaryLabel = "Abandon Run";
    m_ConfirmModal.TertiaryLabel = "Cancel";
    m_ConfirmModal.FocusCancelByDefault = true;
    m_ConfirmModal.PauseSimulation = false;
    m_ConfirmModal.OwnerStack = OwnerStack;
    m_ConfirmModal.OnConfirm = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Save & Return to Sanctuary");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        if (sc) {
            RunSessionManager::Get().SaveCurrentGame(sc);
        }
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
        RunTransitionService::ReturnToSanctuary();
    };
    m_ConfirmModal.OnCancel = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Abandon Run & Return to Sanctuary");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        auto& session = RunSessionManager::Get();
        session.Profile.ActiveRun = Engine::ActiveRunSnapshot{};
        session.SaveProfile();
        session.NotifyReturningToSanctuaryFromRun();
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        RunSessionManager::ResetAudioAndInputPauseState();
        RunTransitionService::ReturnToSanctuary();
    };
    m_ConfirmModal.OnTertiary = nullptr;
    PushSubOverlay(&m_ConfirmModal);
}

void PauseMenuOverlay::HandleReturnToMainMenu() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleReturnToMainMenu skipped: no active scene");
        return;
    }

    ENGINE_DEBUG("PauseMenuOverlay: Prompting Return to Main Menu confirmation");
    m_ConfirmModal.Title = "Return to Main Menu?";
    m_ConfirmModal.Body = "Save before returning to Main Menu?";
    m_ConfirmModal.PrimaryLabel = "Save & Exit";
    m_ConfirmModal.SecondaryLabel = "Discard";
    m_ConfirmModal.TertiaryLabel = "Cancel";
    m_ConfirmModal.FocusCancelByDefault = true;
    m_ConfirmModal.PauseSimulation = false;
    m_ConfirmModal.OwnerStack = OwnerStack;
    m_ConfirmModal.OnConfirm = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Save & Return to Main Menu");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        if (sc) {
            RunSessionManager::Get().SaveCurrentGame(sc);
        }
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        RunSessionManager::Get().SaveAndExitToMenu(nullptr, false);
    };
    m_ConfirmModal.OnCancel = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Discard & Return to Main Menu");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        RunSessionManager::Get().SaveAndExitToMenu(nullptr, false);
    };
    m_ConfirmModal.OnTertiary = nullptr;
    PushSubOverlay(&m_ConfirmModal);
}

void PauseMenuOverlay::HandleExitToDesktop() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("PauseMenuOverlay::HandleExitToDesktop skipped: no active scene");
        return;
    }

    ENGINE_DEBUG("PauseMenuOverlay: Prompting Exit to Desktop confirmation");
    m_ConfirmModal.Title = "Exit to Desktop?";
    m_ConfirmModal.Body = "Save and exit game?";
    m_ConfirmModal.PrimaryLabel = "Save & Exit";
    m_ConfirmModal.SecondaryLabel = "Don't Save";
    m_ConfirmModal.TertiaryLabel = "Cancel";
    m_ConfirmModal.FocusCancelByDefault = true;
    m_ConfirmModal.PauseSimulation = false;
    m_ConfirmModal.OwnerStack = OwnerStack;
    m_ConfirmModal.OnConfirm = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Save & Exit to Desktop");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        auto quitCb = OnQuitRequested;
        if (sc) {
            RunSessionManager::Get().SaveCurrentGame(sc);
        }
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        RunSessionManager::Get().SaveAndExitToDesktop(nullptr, false, quitCb);
    };
    m_ConfirmModal.OnCancel = [this]() {
        ENGINE_INFO("PauseMenuOverlay: Confirmed Exit to Desktop without saving");
        auto* sc = m_Scene;
        auto* owner = OwnerStack;
        auto quitCb = OnQuitRequested;
        if (owner && sc) {
            owner->Clear(sc);
        } else {
            Close(sc);
        }
        RunSessionManager::Get().SaveAndExitToDesktop(nullptr, false, quitCb);
    };
    m_ConfirmModal.OnTertiary = nullptr;
    PushSubOverlay(&m_ConfirmModal);
}

} // namespace Sandbox::UI
