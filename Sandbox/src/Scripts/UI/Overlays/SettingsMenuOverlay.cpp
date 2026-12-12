#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"

#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/Overlays/ToastNotificationOverlay.h"

#include <Engine/Audio/AudioManager.h>
#include <Engine/Core/Application.h>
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

namespace Sandbox::UI {

namespace {

constexpr std::array<const char*, 5> kBusTitles = {
    "Master Volume",
    "Music Volume",
    "SFX Volume",
    "Ambience Volume",
    "UI Volume"
};

constexpr std::array<const char*, 5> kBusNames = {
    "Settings_BusMaster",
    "Settings_BusMusic",
    "Settings_BusSFX",
    "Settings_BusAmbience",
    "Settings_BusUI"
};

} // namespace

void SettingsMenuOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);
    m_Open = true;
    m_Committed = false;
    if (PauseSimulation) {
        SimulationPauseStack::Acquire();
    }
    m_Scene = &scene;

    Engine::UserSettingsData loaded;
    if (Engine::SaveManager::LoadUserSettings(loaded)) {
        m_SavedSnapshot = std::move(loaded);
        ENGINE_DEBUG("SettingsMenuOverlay: Loaded saved user settings");
    } else {
        m_SavedSnapshot = Engine::UserSettingsData{};
        Engine::SaveManager::CaptureUserSettings(m_SavedSnapshot);
        ENGINE_WARN("SettingsMenuOverlay: Failed to load user settings file; captured current runtime state");
    }
    m_Working = m_SavedSnapshot;

    auto* backdrop = scene.CreateGameObject("SettingsOverlayBackdrop");
    if (!backdrop) {
        ENGINE_ERROR("SettingsMenuOverlay::Open failed to create backdrop GameObject");
        Close(&scene);
        return;
    }
    m_RootUUID = backdrop->GetUUID();
    WidgetBuilder::MakePanel(*backdrop, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 239,
                             { 0.02f, 0.02f, 0.04f, 0.72f }, /*ignoreSafeArea=*/true);

    auto* card = scene.CreateGameObject("SettingsOverlayCard");
    card->GetTransform()->SetParent(backdrop->GetTransform(), false);
    WidgetBuilder::MakePanel(*card, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 600.0f, 640.0f }, 240,
                             { 0.07f, 0.06f, 0.11f, 0.96f });

    auto* headerGo = scene.CreateGameObject("SettingsOverlayHeader");
    headerGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* headerLbl = WidgetBuilder::MakeLabel(*headerGo, "SETTINGS", 1.15f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        headerLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        headerLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        headerLbl->rectTransform.AnchoredOffset = { 0.0f, 284.0f };
        headerLbl->rectTransform.Size = { 540.0f, 40.0f };
        headerLbl->rectTransform.ZOrder = 241;
    }

    std::vector<std::vector<Engine::GameObject*>> gridRows;
    gridRows.reserve(12);

    float yOffset = 228.0f;
    constexpr float kRowStep = 42.0f;
    const glm::vec2 rowSize{ 530.0f, 38.0f };
    const glm::vec4 rowBg{ 0.14f, 0.12f, 0.20f, 0.94f };
    const glm::vec4 btnBg{ 0.23f, 0.20f, 0.31f, 0.96f };

    // 1. Audio Bus Steppers (Master, Music, SFX, Ambience, UI)
    for (size_t i = 0; i < m_VolumeRows.size(); ++i) {
        m_VolumeRows[i] = WidgetBuilder::MakeStepperRow(
            scene,
            kBusNames[i],
            card,
            { 0.0f, yOffset },
            rowSize,
            241,
            rowBg,
            kBusTitles[i],
            FormatPercentText(m_Working.BusVolumes[i]),
            0.78f,
            [this, i](Engine::UILabel* /*lbl*/) { AdjustBusVolume(i, -1); },
            [this, i](Engine::UILabel* /*lbl*/) { AdjustBusVolume(i, +1); });
        gridRows.push_back({ m_VolumeRows[i].DecrementButton, m_VolumeRows[i].IncrementButton });
        yOffset -= kRowStep;
    }

    // 2. Video Toggles (Fullscreen, VSync)
    auto* fullscreenGo = WidgetBuilder::MakeToggleButton(
        scene, "Btn_SettingsFullscreen", card, { 0.0f, yOffset }, rowSize, 241,
        btnBg, "Fullscreen", m_Working.Fullscreen, 0.80f,
        [this](bool newState) {
            m_Working.Fullscreen = newState;
            ENGINE_DEBUG("SettingsMenuOverlay: Fullscreen toggled to {}", newState);
            if (auto* app = Engine::Application::TryGet(); app && app->IsInitialized()) {
                app->GetWindow().SetFullscreen(newState);
            }
        });
    m_FullscreenBtnUUID = fullscreenGo ? fullscreenGo->GetUUID() : 0;
    gridRows.push_back({ fullscreenGo });
    yOffset -= kRowStep;

    auto* vsyncGo = WidgetBuilder::MakeToggleButton(
        scene, "Btn_SettingsVSync", card, { 0.0f, yOffset }, rowSize, 241,
        btnBg, "VSync", m_Working.VSync, 0.80f,
        [this](bool newState) {
            m_Working.VSync = newState;
            ENGINE_DEBUG("SettingsMenuOverlay: VSync toggled to {}", newState);
            if (auto* app = Engine::Application::TryGet(); app && app->IsInitialized()) {
                app->GetWindow().SetVSync(newState);
            }
        });
    m_VSyncBtnUUID = vsyncGo ? vsyncGo->GetUUID() : 0;
    gridRows.push_back({ vsyncGo });
    yOffset -= kRowStep;

    auto* focusPauseGo = WidgetBuilder::MakeToggleButton(
        scene, "Btn_SettingsPauseOnFocusLoss", card, { 0.0f, yOffset }, rowSize, 241,
        btnBg, "Auto-Pause Focus Loss", m_Working.PauseOnFocusLoss, 0.78f,
        [this](bool newState) {
            m_Working.PauseOnFocusLoss = newState;
            ENGINE_DEBUG("SettingsMenuOverlay: PauseOnFocusLoss toggled to {}", newState);
            Engine::Input::SetPauseOnFocusLossEnabled(newState);
        });
    m_PauseOnFocusLossBtnUUID = focusPauseGo ? focusPauseGo->GetUUID() : 0;
    gridRows.push_back({ focusPauseGo });
    yOffset -= kRowStep;

    // 3. Controls Section
    m_ControlSchemeRow = WidgetBuilder::MakeStepperRow(
        scene,
        "Settings_ControlScheme",
        card,
        { 0.0f, yOffset },
        rowSize,
        241,
        rowBg,
        "Control Scheme",
        FormatControlSchemeText(m_Working.ControlScheme),
        0.78f,
        [this](Engine::UILabel* /*lbl*/) { CycleControlScheme(-1); },
        [this](Engine::UILabel* /*lbl*/) { CycleControlScheme(+1); });
    gridRows.push_back({ m_ControlSchemeRow.DecrementButton, m_ControlSchemeRow.IncrementButton });
    yOffset -= kRowStep;

    m_KeyboardPresetRow = WidgetBuilder::MakeStepperRow(
        scene,
        "Settings_KeyboardPreset",
        card,
        { 0.0f, yOffset },
        rowSize,
        241,
        rowBg,
        "Keyboard Layout",
        FormatKeyboardPresetText(m_Working.KeyboardPreset),
        0.78f,
        [this](Engine::UILabel* /*lbl*/) { CycleKeyboardPreset(-1); },
        [this](Engine::UILabel* /*lbl*/) { CycleKeyboardPreset(+1); });
    gridRows.push_back({ m_KeyboardPresetRow.DecrementButton, m_KeyboardPresetRow.IncrementButton });
    yOffset -= kRowStep;

    auto* resetGo = WidgetBuilder::MakeButton(
        scene, "Btn_ResetDefaultControls", card, { 0.0f, yOffset }, rowSize, 241,
        { 0.28f, 0.20f, 0.26f, 0.96f }, "Reset Default Controls", 0.80f,
        [this]() { ResetDefaultControls(); });
    m_ResetControlsBtnUUID = resetGo ? resetGo->GetUUID() : 0;
    gridRows.push_back({ resetGo });
    yOffset -= (kRowStep + 10.0f);

    // 4. Footer Row (Apply & Back | Cancel / Back)
    auto* applyGo = WidgetBuilder::MakeButton(
        scene, "Btn_SettingsApply", card, { -135.0f, yOffset }, { 245.0f, 44.0f }, 241,
        { 0.20f, 0.38f, 0.28f, 0.96f }, "Apply & Back", 0.84f,
        [this]() { ApplyAndClose(); });
    auto* cancelGo = WidgetBuilder::MakeButton(
        scene, "Btn_SettingsCancel", card, { 135.0f, yOffset }, { 245.0f, 44.0f }, 241,
        { 0.34f, 0.20f, 0.24f, 0.96f }, "Cancel / Back", 0.84f,
        [this]() { CancelAndClose(); });

    m_ApplyBtnUUID = applyGo ? applyGo->GetUUID() : 0;
    m_CancelBtnUUID = cancelGo ? cancelGo->GetUUID() : 0;
    gridRows.push_back({ applyGo, cancelGo });

    WidgetBuilder::WireGridFocus(gridRows, /*wrapHorizontal=*/true, /*wrapVertical=*/true);
    ENGINE_INFO("SettingsMenuOverlay: Opened (pauseSim={})", PauseSimulation);
}

void SettingsMenuOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    if (m_Open) {
        if (!m_Committed) {
            ENGINE_DEBUG("SettingsMenuOverlay: Closing without commit; reverting unsaved changes");
            RevertUnsavedChanges();
        }
        m_Open = false;
        if (PauseSimulation) {
            SimulationPauseStack::Release();
        }
        ENGINE_INFO("SettingsMenuOverlay: Closed (committed={})", m_Committed);
    }
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_VolumeRows = {};
    m_ControlSchemeRow = {};
    m_KeyboardPresetRow = {};
    m_FullscreenBtnUUID = 0;
    m_VSyncBtnUUID = 0;
    m_PauseOnFocusLossBtnUUID = 0;
    m_ResetControlsBtnUUID = 0;
    m_ApplyBtnUUID = 0;
    m_CancelBtnUUID = 0;
    m_Scene = nullptr;
}

bool SettingsMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool SettingsMenuOverlay::PausesSimulation() const noexcept {
    return PauseSimulation;
}

bool SettingsMenuOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* SettingsMenuOverlay::GetInitialFocusButton(Engine::Scene& /*scene*/) const noexcept {
    return m_VolumeRows[0].DecrementButton;
}

const Engine::UserSettingsData& SettingsMenuOverlay::GetWorkingSettings() const noexcept {
    return m_Working;
}

const Engine::UserSettingsData& SettingsMenuOverlay::GetSavedSnapshot() const noexcept {
    return m_SavedSnapshot;
}

StepperRowWidgets SettingsMenuOverlay::GetBusVolumeRow(size_t busIndex) const noexcept {
    return (busIndex < m_VolumeRows.size()) ? m_VolumeRows[busIndex] : StepperRowWidgets{};
}

Engine::GameObject* SettingsMenuOverlay::GetFullscreenButton(Engine::Scene& scene) const noexcept {
    return (m_FullscreenBtnUUID != 0) ? scene.FindGameObjectByUUID(m_FullscreenBtnUUID) : nullptr;
}

Engine::GameObject* SettingsMenuOverlay::GetVSyncButton(Engine::Scene& scene) const noexcept {
    return (m_VSyncBtnUUID != 0) ? scene.FindGameObjectByUUID(m_VSyncBtnUUID) : nullptr;
}

Engine::GameObject* SettingsMenuOverlay::GetPauseOnFocusLossButton(Engine::Scene& scene) const noexcept {
    return (m_PauseOnFocusLossBtnUUID != 0) ? scene.FindGameObjectByUUID(m_PauseOnFocusLossBtnUUID) : nullptr;
}

StepperRowWidgets SettingsMenuOverlay::GetControlSchemeRow() const noexcept {
    return m_ControlSchemeRow;
}

StepperRowWidgets SettingsMenuOverlay::GetKeyboardPresetRow() const noexcept {
    return m_KeyboardPresetRow;
}

Engine::GameObject* SettingsMenuOverlay::GetResetControlsButton(Engine::Scene& scene) const noexcept {
    return (m_ResetControlsBtnUUID != 0) ? scene.FindGameObjectByUUID(m_ResetControlsBtnUUID) : nullptr;
}

Engine::GameObject* SettingsMenuOverlay::GetApplyButton(Engine::Scene& scene) const noexcept {
    return (m_ApplyBtnUUID != 0) ? scene.FindGameObjectByUUID(m_ApplyBtnUUID) : nullptr;
}

Engine::GameObject* SettingsMenuOverlay::GetCancelButton(Engine::Scene& scene) const noexcept {
    return (m_CancelBtnUUID != 0) ? scene.FindGameObjectByUUID(m_CancelBtnUUID) : nullptr;
}

void SettingsMenuOverlay::AdjustBusVolume(size_t busIndex, int deltaPercentStep) {
    ENGINE_TRACE_FUNC();
    if (busIndex >= m_Working.BusVolumes.size()) {
        ENGINE_WARN("SettingsMenuOverlay::AdjustBusVolume invalid busIndex={}", busIndex);
        return;
    }
    const int currentStep = static_cast<int>(std::lround(std::clamp(m_Working.BusVolumes[busIndex], 0.0f, 1.0f) * 10.0f));
    const int nextStep = std::clamp(currentStep + deltaPercentStep, 0, 10);
    const float nextVol = static_cast<float>(nextStep) * 0.1f;
    m_Working.BusVolumes[busIndex] = nextVol;

    Engine::AudioManager::SetBusVolume(static_cast<Engine::AudioBus>(busIndex), nextVol);
    if (m_VolumeRows[busIndex].ValueLabel) {
        m_VolumeRows[busIndex].ValueLabel->text = FormatPercentText(nextVol);
    }
    ENGINE_DEBUG("SettingsMenuOverlay: '{}' set to {:.0f}%", kBusTitles[busIndex], nextVol * 100.0f);
}

void SettingsMenuOverlay::CycleControlScheme(int direction) {
    ENGINE_TRACE_FUNC();
    constexpr int kCount = 4;
    const int cur = static_cast<int>(m_Working.ControlScheme);
    const int next = ((cur + direction) % kCount + kCount) % kCount;
    m_Working.ControlScheme = static_cast<Engine::ControlSchemePreference>(next);
    Engine::Input::SetControlSchemePreference(m_Working.ControlScheme);
    if (m_ControlSchemeRow.ValueLabel) {
        m_ControlSchemeRow.ValueLabel->text = FormatControlSchemeText(m_Working.ControlScheme);
    }
    ENGINE_DEBUG("SettingsMenuOverlay: Control scheme changed to '{}' ({})",
                 FormatControlSchemeText(m_Working.ControlScheme), static_cast<int>(m_Working.ControlScheme));
}

void SettingsMenuOverlay::CycleKeyboardPreset(int direction) {
    ENGINE_TRACE_FUNC();
    constexpr int kCount = 2;
    const int cur = static_cast<int>(m_Working.KeyboardPreset);
    const int next = ((cur + direction) % kCount + kCount) % kCount;
    m_Working.KeyboardPreset = static_cast<Engine::KeyboardLayoutPreset>(next);
    Engine::Input::ApplyKeyboardLayoutPreset(m_Working.KeyboardPreset);
    const std::string bindingsJson = Engine::Input::SerializeBindingsToString();
    if (!bindingsJson.empty()) {
        m_Working.CustomActionBindings = nlohmann::json::parse(bindingsJson, nullptr, false);
    } else {
        ENGINE_WARN("SettingsMenuOverlay::CycleKeyboardPreset failed to serialize action bindings");
    }
    if (m_KeyboardPresetRow.ValueLabel) {
        m_KeyboardPresetRow.ValueLabel->text = FormatKeyboardPresetText(m_Working.KeyboardPreset);
    }
    ENGINE_DEBUG("SettingsMenuOverlay: Keyboard preset changed to '{}' ({})",
                 FormatKeyboardPresetText(m_Working.KeyboardPreset), static_cast<int>(m_Working.KeyboardPreset));
}

void SettingsMenuOverlay::ResetDefaultControls() {
    ENGINE_TRACE_FUNC();
    m_Working.ControlScheme = Engine::ControlSchemePreference::Auto;
    m_Working.KeyboardPreset = Engine::KeyboardLayoutPreset::TwinStick;
    Engine::Input::ResetDefaultBindings();
    Engine::Input::SetControlSchemePreference(m_Working.ControlScheme);
    m_Working.CustomActionBindings = nlohmann::json::object();

    if (m_ControlSchemeRow.ValueLabel) {
        m_ControlSchemeRow.ValueLabel->text = FormatControlSchemeText(m_Working.ControlScheme);
    }
    if (m_KeyboardPresetRow.ValueLabel) {
        m_KeyboardPresetRow.ValueLabel->text = FormatKeyboardPresetText(m_Working.KeyboardPreset);
    }
    ENGINE_INFO("SettingsMenuOverlay: Reset controls to defaults");
}

void SettingsMenuOverlay::ApplyAndClose() {
    ENGINE_TRACE_FUNC();
    m_Committed = true;
    const std::string bindingsJson = Engine::Input::SerializeBindingsToString();
    if (!bindingsJson.empty()) {
        auto parsed = nlohmann::json::parse(bindingsJson, nullptr, false);
        if (!parsed.is_discarded()) {
            m_Working.CustomActionBindings = std::move(parsed);
        } else {
            ENGINE_WARN("SettingsMenuOverlay::ApplyAndClose discarded invalid serialized bindings JSON");
        }
    }

    Engine::SaveManager::ApplyUserSettings(m_Working);
    const bool saved = Engine::SaveManager::SaveUserSettingsAtomic(m_Working);
    if (saved) {
        m_SavedSnapshot = m_Working;
        ENGINE_INFO("SettingsMenuOverlay: Applied and saved user settings");
    } else {
        ENGINE_ERROR("SettingsMenuOverlay: Applied settings in memory, but SaveUserSettingsAtomic failed");
    }

    auto cb = OnApplied;
    auto* owner = OwnerStack;
    auto* sc = m_Scene;
    if (sc) {
        ToastNotificationOverlay::ShowTransient(
            *sc,
            saved ? "Settings Saved" : "Save Failed — Check Disk Permissions",
            !saved);
    }
    if (owner && sc && owner->Top() == this) {
        owner->Pop(*sc);
    } else {
        Close(sc);
    }
    if (cb) {
        cb();
    }
}

void SettingsMenuOverlay::CancelAndClose() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("SettingsMenuOverlay: Cancel requested; reverting changes");
    RevertUnsavedChanges();
    m_Committed = false;
    auto cb = OnCancelled;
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

void SettingsMenuOverlay::RevertUnsavedChanges() {
    ENGINE_TRACE_FUNC();
    m_Working = m_SavedSnapshot;
    Engine::SaveManager::ApplyUserSettings(m_SavedSnapshot);
    ENGINE_DEBUG("SettingsMenuOverlay: Reverted working settings to saved snapshot");
}

std::string SettingsMenuOverlay::FormatPercentText(float vol01) {
    const int pct = static_cast<int>(std::lround(std::clamp(vol01, 0.0f, 1.0f) * 100.0f));
    return std::to_string(pct) + "%";
}

std::string SettingsMenuOverlay::FormatControlSchemeText(Engine::ControlSchemePreference scheme) {
    switch (scheme) {
    case Engine::ControlSchemePreference::Auto:          return "Auto";
    case Engine::ControlSchemePreference::KeyboardMouse: return "Mouse + KB";
    case Engine::ControlSchemePreference::KeyboardOnly:  return "Keyboard-Only";
    case Engine::ControlSchemePreference::Gamepad:       return "Gamepad";
    }
    return "Auto";
}

std::string SettingsMenuOverlay::FormatKeyboardPresetText(Engine::KeyboardLayoutPreset preset) {
    switch (preset) {
    case Engine::KeyboardLayoutPreset::TwinStick:     return "Twin-Stick";
    case Engine::KeyboardLayoutPreset::ClassicSingle: return "Classic Single";
    }
    return "Twin-Stick";
}

} // namespace Sandbox::UI
