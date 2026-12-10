#include "Scripts/UI/Overlays/TitleMenuOverlay.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Core/Application.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UIPanel.h>

#include <algorithm>

namespace Sandbox::UI {

void TitleMenuOverlay::Open(Engine::Scene& scene) {
    if (m_Built) {
        return;
    }
    m_Built = true;
    m_Open = true;
    m_Scene = &scene;

    auto* root = scene.CreateGameObject("TitleOverlayRoot");
    m_RootUUID = root ? root->GetUUID() : 0;
    WidgetBuilder::MakePanel(*root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 520.0f, 360.0f }, 220, { 0.06f, 0.05f, 0.10f, 0.90f });
    WidgetBuilder::MakeLabel(*root, "CULT OF THE LANTERN", 1.2f);

    auto* playGo = WidgetBuilder::MakeButton(scene, "Btn_Play", root, { 0.0f, 40.0f }, { 260.0f, 44.0f }, 221,
                                             { 0.24f, 0.20f, 0.30f, 0.95f }, "Play / Continue", 0.85f,
                                             [this]() { Dismiss(); });
    auto* settingsGo = WidgetBuilder::MakeButton(scene, "Btn_Settings", root, { 0.0f, -16.0f }, { 260.0f, 44.0f }, 221,
                                                 { 0.24f, 0.20f, 0.30f, 0.95f }, "Settings", 0.85f,
                                                 [this]() { ToggleSettings(); });
    auto* quitGo = WidgetBuilder::MakeButton(scene, "Btn_Quit", root, { 0.0f, -72.0f }, { 260.0f, 44.0f }, 221,
                                             { 0.24f, 0.20f, 0.30f, 0.95f }, "Quit", 0.85f,
                                             [this]() {
                                                 if (OnQuitRequested) {
                                                     OnQuitRequested();
                                                 } else {
                                                     Engine::Application::Get().Close();
                                                 }
                                             });
    m_PlayButtonUUID = playGo ? playGo->GetUUID() : 0;
    m_SettingsButtonUUID = settingsGo ? settingsGo->GetUUID() : 0;
    m_QuitButtonUUID = quitGo ? quitGo->GetUUID() : 0;
    WidgetBuilder::WireVerticalFocus({ playGo, settingsGo, quitGo }, true);
    if (playGo) {
        Engine::UIButtonComponent::EnsureDefaultFocusInNonPointerMode(
            scene, playGo->GetComponent<Engine::UIButtonComponent>());
    }

    auto* settingsPanel = scene.CreateGameObject("TitleSettingsPanel");
    m_SettingsPanelUUID = settingsPanel ? settingsPanel->GetUUID() : 0;
    settingsPanel->GetTransform()->SetParent(root->GetTransform(), false);
    WidgetBuilder::MakePanel(*settingsPanel, Engine::UIAnchor::Center, { 0.0f, -145.0f }, { 340.0f, 70.0f }, 222, { 0.12f, 0.10f, 0.18f, 0.95f });
    settingsPanel->SetActive(false);
}

void TitleMenuOverlay::Close(Engine::Scene* scene) {
    m_Built = false;
    m_Open = false;
    m_SettingsOpen = false;
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_SettingsPanelUUID = 0;
    m_PlayButtonUUID = 0;
    m_SettingsButtonUUID = 0;
    m_QuitButtonUUID = 0;
    m_Scene = nullptr;
}

bool TitleMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool TitleMenuOverlay::IsCancellable() const noexcept {
    return false;
}

Engine::GameObject* TitleMenuOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    return GetPlayButton(scene);
}

Engine::GameObject* TitleMenuOverlay::GetPlayButton(Engine::Scene& scene) const noexcept {
    return (m_PlayButtonUUID != 0) ? scene.FindGameObjectByUUID(m_PlayButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetSettingsButton(Engine::Scene& scene) const noexcept {
    return (m_SettingsButtonUUID != 0) ? scene.FindGameObjectByUUID(m_SettingsButtonUUID) : nullptr;
}

Engine::GameObject* TitleMenuOverlay::GetQuitButton(Engine::Scene& scene) const noexcept {
    return (m_QuitButtonUUID != 0) ? scene.FindGameObjectByUUID(m_QuitButtonUUID) : nullptr;
}

bool TitleMenuOverlay::IsSettingsOpen() const noexcept {
    return m_SettingsOpen;
}

void TitleMenuOverlay::Dismiss() {
    m_Open = false;
    if (m_Scene && m_RootUUID != 0) {
        if (auto* root = m_Scene->FindGameObjectByUUID(m_RootUUID)) {
            root->SetActive(false);
        }
    }
}

void TitleMenuOverlay::ToggleSettings() {
    m_SettingsOpen = !m_SettingsOpen;
    if (m_Scene && m_SettingsPanelUUID != 0) {
        if (auto* panel = m_Scene->FindGameObjectByUUID(m_SettingsPanelUUID)) {
            panel->SetActive(m_SettingsOpen);
        }
    }
}

void TitleMenuOverlay::ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync) {
    auto& session = RunSessionManager::Get();
    session.Profile.BusVolumes[0] = std::clamp(masterVol, 0.0f, 1.0f);
    session.Profile.BusVolumes[1] = std::clamp(musicVol, 0.0f, 1.0f);
    session.Profile.BusVolumes[2] = std::clamp(sfxVol, 0.0f, 1.0f);
    session.Profile.Fullscreen = fullscreen;
    session.Profile.VSync = vsync;
    Engine::SaveManager::ApplyAudioAndVideoSettings(session.Profile);
    session.SaveProfile();
}

} // namespace Sandbox::UI
