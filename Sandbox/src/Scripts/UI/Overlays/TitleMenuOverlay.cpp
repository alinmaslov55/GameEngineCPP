#include "Scripts/UI/Overlays/TitleMenuOverlay.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Core/Application.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <string>
#include <vector>

namespace Sandbox::UI {

namespace {

void EnablePortraitCenterOverride(Engine::UIRectTransform& rect) noexcept {
    rect.UsePortraitOverride = true;
    rect.PortraitAnchorOverride = Engine::UIAnchor::Center;
}

void ApplyButtonVerticalPosition(Engine::GameObject* btnGo, float yOffset, float labelYDelta = 0.0f) {
    if (!btnGo) {
        return;
    }
    if (auto* panel = btnGo->GetComponent<Engine::UIPanel>()) {
        panel->rectTransform.AnchoredOffset = { 0.0f, yOffset };
        EnablePortraitCenterOverride(panel->rectTransform);
    }
    if (auto* label = btnGo->GetComponent<Engine::UILabel>()) {
        label->rectTransform.AnchoredOffset = { 0.0f, yOffset + labelYDelta };
        EnablePortraitCenterOverride(label->rectTransform);
    }
}

void ApplyPortraitOverrideToButton(Engine::GameObject* btnGo) {
    if (!btnGo) {
        return;
    }
    if (auto* panel = btnGo->GetComponent<Engine::UIPanel>()) {
        EnablePortraitCenterOverride(panel->rectTransform);
    }
    if (auto* label = btnGo->GetComponent<Engine::UILabel>()) {
        EnablePortraitCenterOverride(label->rectTransform);
    }
}

[[nodiscard]] const char* ControlPromptTextForMode(Engine::InputDeviceMode mode) noexcept {
    switch (mode) {
        case Engine::InputDeviceMode::KeyboardOnly:
            return "W/S or Arrows Navigate | Enter Select | Esc Back";
        case Engine::InputDeviceMode::Gamepad:
            return "D-Pad / LS Navigate | [A] Select | [B] Back";
        case Engine::InputDeviceMode::KeyboardMouse:
        default:
            return "Click Select | Esc Back";
    }
}

} // namespace

void TitleMenuOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    if (m_Built) {
        ENGINE_DEBUG("TitleMenuOverlay::Open refreshing existing title overlay");
        RefreshSaveState();
        UpdateControlPrompts();
        return;
    }
    m_Built = true;
    m_Open = true;
    m_Scene = &scene;

    auto* root = scene.CreateGameObject("TitleOverlayRoot");
    if (!root) {
        ENGINE_ERROR("TitleMenuOverlay::Open failed to create TitleOverlayRoot");
        m_Built = false;
        m_Open = false;
        m_Scene = nullptr;
        return;
    }
    m_RootUUID = root->GetUUID();
    if (auto* rootPanel = WidgetBuilder::MakePanel(
            *root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 560.0f, 470.0f }, 220,
            { 0.06f, 0.05f, 0.10f, 0.90f })) {
        EnablePortraitCenterOverride(rootPanel->rectTransform);
    }

    auto* headerGo = scene.CreateGameObject("TitleHeader");
    m_HeaderLabelUUID = headerGo ? headerGo->GetUUID() : 0;
    headerGo->GetTransform()->SetParent(root->GetTransform(), false);
    if (auto* headerLbl = WidgetBuilder::MakeLabel(
            *headerGo, "Defend The Light", 1.35f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        headerLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        headerLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        headerLbl->rectTransform.AnchoredOffset = { 0.0f, 185.0f };
        headerLbl->rectTransform.Size = { 520.0f, 44.0f };
        headerLbl->rectTransform.ZOrder = 221;
        headerLbl->dropShadow = true;
        headerLbl->color = { 1.0f, 0.88f, 0.56f, 1.0f };
        EnablePortraitCenterOverride(headerLbl->rectTransform);
    }

    auto* subtitleGo = scene.CreateGameObject("TitleSubtitle");
    m_SubtitleLabelUUID = subtitleGo ? subtitleGo->GetUUID() : 0;
    subtitleGo->GetTransform()->SetParent(root->GetTransform(), false);
    if (auto* subtitleLbl = WidgetBuilder::MakeLabel(
            *subtitleGo, "Sanctuary of the Umbral Flame", 0.70f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        subtitleLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        subtitleLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        subtitleLbl->rectTransform.AnchoredOffset = { 0.0f, 145.0f };
        subtitleLbl->rectTransform.Size = { 520.0f, 26.0f };
        subtitleLbl->rectTransform.ZOrder = 221;
        subtitleLbl->dropShadow = true;
        subtitleLbl->color = { 0.84f, 0.80f, 0.90f, 0.92f };
        EnablePortraitCenterOverride(subtitleLbl->rectTransform);
    }

    auto* continueGo = WidgetBuilder::MakeButton(
        scene, "Btn_Continue", root, { 0.0f, 76.0f }, { 340.0f, 56.0f }, 221,
        { 0.28f, 0.22f, 0.34f, 0.96f }, "Continue", 0.85f,
        [this]() { HandleContinue(); });
    ApplyPortraitOverrideToButton(continueGo);
    m_ContinueButtonUUID = continueGo ? continueGo->GetUUID() : 0;

    if (continueGo) {
        auto* contSubGo = scene.CreateGameObject("ContinueSlotSubtitle");
        m_ContinueSubtitleLabelUUID = contSubGo ? contSubGo->GetUUID() : 0;
        contSubGo->GetTransform()->SetParent(continueGo->GetTransform(), false);
        if (auto* contSubLbl = WidgetBuilder::MakeLabel(
                *contSubGo, "", 0.54f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
            contSubLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
            contSubLbl->rectTransform.Pivot = { 0.5f, 0.5f };
            contSubLbl->rectTransform.AnchoredOffset = { 0.0f, 62.0f };
            contSubLbl->rectTransform.Size = { 320.0f, 20.0f };
            contSubLbl->rectTransform.ZOrder = 222;
            contSubLbl->dropShadow = true;
            EnablePortraitCenterOverride(contSubLbl->rectTransform);
        }
    }

    auto* newGameGo = WidgetBuilder::MakeButton(
        scene, "Btn_NewGame", root, { 0.0f, 16.0f }, { 340.0f, 44.0f }, 221,
        { 0.24f, 0.20f, 0.30f, 0.95f }, "New Game", 0.85f,
        [this]() { OpenNewGame(); });
    ApplyPortraitOverrideToButton(newGameGo);
    m_NewGameButtonUUID = newGameGo ? newGameGo->GetUUID() : 0;

    auto* loadGo = WidgetBuilder::MakeButton(
        scene, "Btn_LoadGame", root, { 0.0f, -38.0f }, { 340.0f, 44.0f }, 221,
        { 0.24f, 0.20f, 0.30f, 0.95f }, "Load Game", 0.85f,
        [this]() { OpenLoadGame(); });
    ApplyPortraitOverrideToButton(loadGo);
    m_LoadGameButtonUUID = loadGo ? loadGo->GetUUID() : 0;

    auto* settingsGo = WidgetBuilder::MakeButton(
        scene, "Btn_Settings", root, { 0.0f, -92.0f }, { 340.0f, 44.0f }, 221,
        { 0.24f, 0.20f, 0.30f, 0.95f }, "Settings", 0.85f,
        [this]() { ToggleSettings(); });
    ApplyPortraitOverrideToButton(settingsGo);
    m_SettingsButtonUUID = settingsGo ? settingsGo->GetUUID() : 0;

    auto* quitGo = WidgetBuilder::MakeButton(
        scene, "Btn_Exit", root, { 0.0f, -146.0f }, { 340.0f, 44.0f }, 221,
        { 0.24f, 0.20f, 0.30f, 0.95f }, "Exit", 0.85f,
        [this]() { HandleExit(); });
    ApplyPortraitOverrideToButton(quitGo);
    m_QuitButtonUUID = quitGo ? quitGo->GetUUID() : 0;

    auto* footerGo = scene.CreateGameObject("ControlPromptFooter");
    m_FooterPanelUUID = footerGo ? footerGo->GetUUID() : 0;
    footerGo->GetTransform()->SetParent(root->GetTransform(), false);
    if (auto* footerPanel = WidgetBuilder::MakePanel(
            *footerGo, Engine::UIAnchor::BottomCenter, { 0.0f, 18.0f }, { 740.0f, 32.0f }, 265,
            { 0.06f, 0.05f, 0.10f, 0.72f })) {
        footerPanel->rectTransform.Pivot = { 0.5f, 0.0f };
        footerPanel->rectTransform.UsePortraitOverride = true;
        footerPanel->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::BottomCenter;
    }
    auto* footerLblGo = scene.CreateGameObject("ControlPromptFooterLabel");
    m_FooterLabelUUID = footerLblGo ? footerLblGo->GetUUID() : 0;
    footerLblGo->GetTransform()->SetParent(footerGo->GetTransform(), false);
    if (auto* footerLbl = WidgetBuilder::MakeLabel(
            *footerLblGo, "", 0.65f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        footerLbl->rectTransform.Anchor = Engine::UIAnchor::BottomCenter;
        footerLbl->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::BottomCenter;
        footerLbl->rectTransform.UsePortraitOverride = true;
        footerLbl->rectTransform.Pivot = { 0.5f, 0.0f };
        footerLbl->rectTransform.AnchoredOffset = { 0.0f, 18.0f };
        footerLbl->rectTransform.Size = { 720.0f, 32.0f };
        footerLbl->rectTransform.ZOrder = 266;
        footerLbl->dropShadow = true;
        footerLbl->color = { 0.90f, 0.87f, 0.95f, 0.94f };
    }
    m_HasFooterMode = false;
    UpdateControlPrompts();

    RefreshSaveState();

    if (auto* initialGo = GetInitialFocusButton(scene)) {
        Engine::UIButtonComponent::EnsureDefaultFocusInNonPointerMode(
            scene, initialGo->GetComponent<Engine::UIButtonComponent>());
    }
    ENGINE_INFO("TitleMenuOverlay: Opened and built title menu");
}

void TitleMenuOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (m_SettingsOverlay.IsOpen()) {
        m_SettingsOverlay.Close(targetScene);
    }
    if (m_SaveLoadOverlay.IsOpen()) {
        m_SaveLoadOverlay.Close(targetScene);
    }
    if (m_Open || m_Built) {
        ENGINE_INFO("TitleMenuOverlay: Closed");
    }
    m_Built = false;
    m_Open = false;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_HeaderLabelUUID = 0;
    m_SubtitleLabelUUID = 0;
    m_ContinueButtonUUID = 0;
    m_ContinueSubtitleLabelUUID = 0;
    m_NewGameButtonUUID = 0;
    m_LoadGameButtonUUID = 0;
    m_SettingsButtonUUID = 0;
    m_QuitButtonUUID = 0;
    m_FooterPanelUUID = 0;
    m_FooterLabelUUID = 0;
    m_HasFooterMode = false;
    m_Scene = nullptr;
}

void TitleMenuOverlay::OnResume(Engine::Scene& /*scene*/) {
    ENGINE_TRACE_FUNC();
    ENGINE_DEBUG("TitleMenuOverlay: OnResume refreshing save state and prompts");
    RefreshSaveState();
    UpdateControlPrompts();
}

void TitleMenuOverlay::UpdateControlPrompts() {
    if (!m_Scene || m_FooterLabelUUID == 0) {
        return;
    }
    const Engine::InputDeviceMode mode = Engine::Input::GetActiveDeviceMode();
    if (m_HasFooterMode && m_LastFooterMode == mode) {
        return;
    }
    auto* footerLbl = GetControlPromptFooterLabel(*m_Scene);
    if (!footerLbl) {
        return;
    }
    footerLbl->text = ControlPromptTextForMode(mode);
    m_LastFooterMode = mode;
    m_HasFooterMode = true;
    ENGINE_DEBUG("TitleMenuOverlay: Updated control prompt footer for input mode {}", static_cast<int>(mode));
}

bool TitleMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool TitleMenuOverlay::IsCancellable() const noexcept {
    return false;
}

Engine::GameObject* TitleMenuOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    if (auto* continueGo = GetContinueButton(scene);
        continueGo && continueGo->IsActive() &&
        continueGo->GetComponent<Engine::UIButtonComponent>() &&
        continueGo->GetComponent<Engine::UIButtonComponent>()->CanInteract()) {
        return continueGo;
    }
    return GetNewGameButton(scene);
}

void TitleMenuOverlay::RefreshSaveState() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene || !m_Built) {
        ENGINE_WARN("TitleMenuOverlay::RefreshSaveState skipped (hasScene={}, built={})", m_Scene != nullptr, m_Built);
        return;
    }

    const int32_t continueSlot = RunSessionManager::Get().ResolveContinueSlot();
    const bool canContinue = (continueSlot >= 0);

    const auto slots = Engine::SaveManager::ListSlots(SaveLoadMenuOverlay::kSlotCount);
    bool hasAnyValidSave = false;
    for (const auto& meta : slots) {
        if (meta.Exists && !meta.Corrupt) {
            hasAnyValidSave = true;
            break;
        }
    }

    auto* continueGo = GetContinueButton(*m_Scene);
    auto* newGameGo = GetNewGameButton(*m_Scene);
    auto* loadGo = GetLoadGameButton(*m_Scene);
    auto* settingsGo = GetSettingsButton(*m_Scene);
    auto* quitGo = GetQuitButton(*m_Scene);
    auto* contSubLbl = GetContinueSubtitleLabel(*m_Scene);

    std::vector<Engine::GameObject*> visibleButtons;
    visibleButtons.reserve(5);

    if (continueGo) {
        auto* btn = continueGo->GetComponent<Engine::UIButtonComponent>();
        if (canContinue) {
            continueGo->SetActive(true);
            if (btn) {
                btn->Interactable = true;
                btn->SetState(Engine::ButtonState::Normal);
            }
            if (contSubLbl) {
                const auto meta = Engine::SaveManager::ReadSlotMetadata(static_cast<uint32_t>(continueSlot));
                const std::string slotTag = "Slot " + std::to_string(continueSlot + 1);
                if (meta.HasActiveRun) {
                    const uint32_t waveDisplay = meta.ActiveRunWave + 1u;
                    contSubLbl->text = slotTag + " | Active Run (Wave " + std::to_string(waveDisplay) + ")";
                    contSubLbl->color = { 0.98f, 0.78f, 0.36f, 1.0f };
                } else {
                    contSubLbl->text = slotTag + " | Sanctuary Hub";
                    contSubLbl->color = { 0.74f, 0.94f, 0.78f, 1.0f };
                }
            }
            visibleButtons.push_back(continueGo);
        } else {
            continueGo->SetActive(false);
            if (btn) {
                btn->Interactable = false;
                btn->SetState(Engine::ButtonState::Disabled);
                btn->SetNeighbors(0, 0, 0, 0);
            }
        }
    }

    if (newGameGo) {
        newGameGo->SetActive(true);
        if (auto* btn = newGameGo->GetComponent<Engine::UIButtonComponent>()) {
            btn->Interactable = true;
            btn->SetState(Engine::ButtonState::Normal);
        }
        visibleButtons.push_back(newGameGo);
    }

    if (loadGo) {
        auto* btn = loadGo->GetComponent<Engine::UIButtonComponent>();
        if (hasAnyValidSave) {
            loadGo->SetActive(true);
            if (btn) {
                btn->Interactable = true;
                btn->SetState(Engine::ButtonState::Normal);
            }
            visibleButtons.push_back(loadGo);
        } else {
            loadGo->SetActive(false);
            if (btn) {
                btn->Interactable = false;
                btn->SetState(Engine::ButtonState::Disabled);
                btn->SetNeighbors(0, 0, 0, 0);
            }
        }
    }

    if (settingsGo) {
        settingsGo->SetActive(true);
        if (auto* btn = settingsGo->GetComponent<Engine::UIButtonComponent>()) {
            btn->Interactable = true;
            btn->SetState(Engine::ButtonState::Normal);
        }
        visibleButtons.push_back(settingsGo);
    }

    if (quitGo) {
        quitGo->SetActive(true);
        if (auto* btn = quitGo->GetComponent<Engine::UIButtonComponent>()) {
            btn->Interactable = true;
            btn->SetState(Engine::ButtonState::Normal);
        }
        visibleButtons.push_back(quitGo);
    }

    // Center visible buttons cleanly inside the panel below TitleSubtitle
    if (canContinue) {
        ApplyButtonVerticalPosition(continueGo, 76.0f, 10.0f);
        if (contSubLbl) {
            contSubLbl->rectTransform.AnchoredOffset = { 0.0f, 62.0f };
            EnablePortraitCenterOverride(contSubLbl->rectTransform);
        }
        float y = 16.0f;
        for (size_t i = 1; i < visibleButtons.size(); ++i) {
            ApplyButtonVerticalPosition(visibleButtons[i], y);
            y -= 54.0f;
        }
    } else {
        float y = hasAnyValidSave ? 50.0f : 24.0f;
        const float step = hasAnyValidSave ? 56.0f : 60.0f;
        for (auto* go : visibleButtons) {
            ApplyButtonVerticalPosition(go, y);
            y -= step;
        }
    }

    WidgetBuilder::WireVerticalFocus(visibleButtons, true);
    ENGINE_DEBUG("TitleMenuOverlay: Refreshed save state (canContinue={}, continueSlot={}, hasAnyValidSave={})",
                 canContinue, continueSlot, hasAnyValidSave);
}

Engine::GameObject* TitleMenuOverlay::GetRootPanel(Engine::Scene& scene) const noexcept {
    return (m_RootUUID != 0) ? scene.FindGameObjectByUUID(m_RootUUID) : nullptr;
}

Engine::UILabel* TitleMenuOverlay::GetHeaderLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_HeaderLabelUUID != 0) ? scene.FindGameObjectByUUID(m_HeaderLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* TitleMenuOverlay::GetSubtitleLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_SubtitleLabelUUID != 0) ? scene.FindGameObjectByUUID(m_SubtitleLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* TitleMenuOverlay::GetContinueSubtitleLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_ContinueSubtitleLabelUUID != 0) ? scene.FindGameObjectByUUID(m_ContinueSubtitleLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::UILabel* TitleMenuOverlay::GetControlPromptFooterLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_FooterLabelUUID != 0) ? scene.FindGameObjectByUUID(m_FooterLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetContinueButton(Engine::Scene& scene) const noexcept {
    return (m_ContinueButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ContinueButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetNewGameButton(Engine::Scene& scene) const noexcept {
    return (m_NewGameButtonUUID != 0) ? scene.FindGameObjectByUUID(m_NewGameButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetLoadGameButton(Engine::Scene& scene) const noexcept {
    return (m_LoadGameButtonUUID != 0) ? scene.FindGameObjectByUUID(m_LoadGameButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetPlayButton(Engine::Scene& scene) const noexcept {
    return GetInitialFocusButton(scene);
}

Engine::GameObject* TitleMenuOverlay::GetSettingsButton(Engine::Scene& scene) const noexcept {
    return (m_SettingsButtonUUID != 0) ? scene.FindGameObjectByUUID(m_SettingsButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetQuitButton(Engine::Scene& scene) const noexcept {
    return (m_QuitButtonUUID != 0) ? scene.FindGameObjectByUUID(m_QuitButtonUUID) : nullptr;
}

bool TitleMenuOverlay::IsSettingsOpen() const noexcept {
    return m_SettingsOverlay.IsOpen();
}

bool TitleMenuOverlay::IsSaveLoadOpen() const noexcept {
    return m_SaveLoadOverlay.IsOpen();
}

void TitleMenuOverlay::Dismiss() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Dismissed");
    if (m_SettingsOverlay.IsOpen()) {
        if (OwnerStack && m_Scene && OwnerStack->Top() == &m_SettingsOverlay) {
            OwnerStack->Pop(*m_Scene);
        } else {
            m_SettingsOverlay.Close(m_Scene);
        }
    }
    if (m_SaveLoadOverlay.IsOpen()) {
        if (OwnerStack && m_Scene && OwnerStack->Top() == &m_SaveLoadOverlay) {
            OwnerStack->Pop(*m_Scene);
        } else {
            m_SaveLoadOverlay.Close(m_Scene);
        }
    }
    m_Open = false;
    if (m_Scene && m_RootUUID != 0) {
        if (auto* root = m_Scene->FindGameObjectByUUID(m_RootUUID)) {
            root->SetActive(false);
        }
    }
}

void TitleMenuOverlay::OpenNewGame() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Opening New Game slot browser");
    OpenSaveLoadBrowser(SaveLoadMode::NewGame);
}

void TitleMenuOverlay::OpenLoadGame() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Opening Load Game slot browser");
    OpenSaveLoadBrowser(SaveLoadMode::Load);
}

void TitleMenuOverlay::OpenSaveLoadBrowser(SaveLoadMode mode) {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("TitleMenuOverlay::OpenSaveLoadBrowser skipped: no active scene");
        return;
    }
    ENGINE_DEBUG("TitleMenuOverlay: Opening SaveLoadMenuOverlay (mode={})", static_cast<int>(mode));
    if (m_SaveLoadOverlay.IsOpen()) {
        if (OwnerStack && OwnerStack->Top() == &m_SaveLoadOverlay) {
            OwnerStack->Pop(*m_Scene);
        } else {
            m_SaveLoadOverlay.Close(m_Scene);
        }
    }

    m_SaveLoadOverlay.Mode = mode;
    m_SaveLoadOverlay.ConfirmLoad = false;
    m_SaveLoadOverlay.PauseSimulation = false;
    m_SaveLoadOverlay.OwnerStack = OwnerStack;
    m_SaveLoadOverlay.OnActionCompleted = []() {
        Engine::Input::SetGameplayInputBlocked(false);
    };
    m_SaveLoadOverlay.OnBack = [this]() {
        RefreshSaveState();
    };

    if (OwnerStack && OwnerStack->Contains(this)) {
        OwnerStack->Push(&m_SaveLoadOverlay, *m_Scene);
    } else {
        m_SaveLoadOverlay.Open(*m_Scene);
        if (auto* focusGo = m_SaveLoadOverlay.GetInitialFocusButton(*m_Scene)) {
            Engine::UIButtonComponent::SetFocusedButton(focusGo->GetComponent<Engine::UIButtonComponent>());
        }
    }
}

void TitleMenuOverlay::HandleContinue() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Continue requested");
    if (OnContinueRequested) {
        OnContinueRequested();
        return;
    }
    if (OnPlayRequested) {
        OnPlayRequested();
        return;
    }
    Engine::Input::SetGameplayInputBlocked(false);
    RunSessionManager::Get().ContinueGame();
}

void TitleMenuOverlay::HandleExit() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Exit to desktop requested");
    RunSessionManager::Get().SaveAndExitToDesktop(nullptr, false, OnQuitRequested);
}

void TitleMenuOverlay::ToggleSettings() {
    ENGINE_TRACE_FUNC();
    if (!m_Scene) {
        ENGINE_WARN("TitleMenuOverlay::ToggleSettings skipped: no active scene");
        return;
    }
    if (m_SettingsOverlay.IsOpen()) {
        ENGINE_DEBUG("TitleMenuOverlay: Closing SettingsMenuOverlay");
        if (OwnerStack && OwnerStack->Top() == &m_SettingsOverlay) {
            OwnerStack->Pop(*m_Scene);
        } else {
            m_SettingsOverlay.Close(m_Scene);
        }
        return;
    }

    ENGINE_DEBUG("TitleMenuOverlay: Opening SettingsMenuOverlay");
    m_SettingsOverlay.OwnerStack = OwnerStack;
    if (OwnerStack && OwnerStack->Contains(this)) {
        OwnerStack->Push(&m_SettingsOverlay, *m_Scene);
    } else {
        m_SettingsOverlay.Open(*m_Scene);
    }
}

void TitleMenuOverlay::ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync) {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("TitleMenuOverlay: Applying settings (master={:.2f}, sfx={:.2f}, music={:.2f}, fullscreen={}, vsync={})",
                masterVol, sfxVol, musicVol, fullscreen, vsync);
    auto& session = RunSessionManager::Get();
    session.Profile.BusVolumes[0] = std::clamp(masterVol, 0.0f, 1.0f);
    session.Profile.BusVolumes[1] = std::clamp(musicVol, 0.0f, 1.0f);
    session.Profile.BusVolumes[2] = std::clamp(sfxVol, 0.0f, 1.0f);
    session.Profile.Fullscreen = fullscreen;
    session.Profile.VSync = vsync;
    Engine::SaveManager::ApplyAudioAndVideoSettings(session.Profile);
    session.SaveProfile();

    Engine::UserSettingsData userSettings;
    Engine::SaveManager::LoadUserSettings(userSettings);
    userSettings.BusVolumes[0] = std::clamp(masterVol, 0.0f, 1.0f);
    userSettings.BusVolumes[1] = std::clamp(musicVol, 0.0f, 1.0f);
    userSettings.BusVolumes[2] = std::clamp(sfxVol, 0.0f, 1.0f);
    userSettings.Fullscreen = fullscreen;
    userSettings.VSync = vsync;
    Engine::SaveManager::ApplyUserSettings(userSettings);
    Engine::SaveManager::SaveUserSettingsAtomic(userSettings);
}

SettingsMenuOverlay& TitleMenuOverlay::GetSettingsOverlay() noexcept {
    return m_SettingsOverlay;
}

const SettingsMenuOverlay& TitleMenuOverlay::GetSettingsOverlay() const noexcept {
    return m_SettingsOverlay;
}

SaveLoadMenuOverlay& TitleMenuOverlay::GetSaveLoadOverlay() noexcept {
    return m_SaveLoadOverlay;
}

const SaveLoadMenuOverlay& TitleMenuOverlay::GetSaveLoadOverlay() const noexcept {
    return m_SaveLoadOverlay;
}

} // namespace Sandbox::UI
