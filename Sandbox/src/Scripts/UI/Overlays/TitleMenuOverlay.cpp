#include "Scripts/UI/Overlays/TitleMenuOverlay.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Core/Application.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/UI/Widgets/UIPanel.h>

#include <algorithm>

namespace Sandbox::UI {

void TitleMenuOverlay::Open(Engine::Scene& scene) {
    if (m_Built) {
        return;
    }
    m_Built = true;
    m_Open = true;

    m_Root = scene.CreateGameObject("TitleOverlayRoot");
    WidgetBuilder::MakePanel(*m_Root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 520.0f, 360.0f }, 220, { 0.06f, 0.05f, 0.10f, 0.90f });
    WidgetBuilder::MakeLabel(*m_Root, "CULT OF THE LANTERN", 1.2f);

    WidgetBuilder::MakeButton(scene, "Btn_Play", m_Root, { 0.0f, 40.0f }, { 260.0f, 44.0f }, 221,
                              { 0.24f, 0.20f, 0.30f, 0.95f }, "Play / Continue", 0.85f,
                              [this]() { Dismiss(); });
    WidgetBuilder::MakeButton(scene, "Btn_Settings", m_Root, { 0.0f, -16.0f }, { 260.0f, 44.0f }, 221,
                              { 0.24f, 0.20f, 0.30f, 0.95f }, "Settings", 0.85f,
                              [this]() { ToggleSettings(); });
    WidgetBuilder::MakeButton(scene, "Btn_Quit", m_Root, { 0.0f, -72.0f }, { 260.0f, 44.0f }, 221,
                              { 0.24f, 0.20f, 0.30f, 0.95f }, "Quit", 0.85f,
                              [this]() {
                                  if (OnQuitRequested) {
                                      OnQuitRequested();
                                  } else {
                                      Engine::Application::Get().Close();
                                  }
                              });

    m_SettingsPanel = scene.CreateGameObject("TitleSettingsPanel");
    m_SettingsPanel->GetTransform()->SetParent(m_Root->GetTransform(), false);
    WidgetBuilder::MakePanel(*m_SettingsPanel, Engine::UIAnchor::Center, { 0.0f, -145.0f }, { 340.0f, 70.0f }, 222, { 0.12f, 0.10f, 0.18f, 0.95f });
    m_SettingsPanel->SetActive(false);
}

void TitleMenuOverlay::Close(Engine::Scene* scene) {
    m_Open = false;
    m_SettingsOpen = false;
    if (m_Root) {
        Engine::Scene* targetScene = scene ? scene : m_Root->GetScene();
        if (targetScene) {
            targetScene->DestroyGameObject(m_Root);
        }
        m_Root = nullptr;
        m_SettingsPanel = nullptr;
    }
}

bool TitleMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool TitleMenuOverlay::IsSettingsOpen() const noexcept {
    return m_SettingsOpen;
}

void TitleMenuOverlay::Dismiss() {
    m_Open = false;
    if (m_Root) {
        m_Root->SetActive(false);
    }
}

void TitleMenuOverlay::ToggleSettings() {
    m_SettingsOpen = !m_SettingsOpen;
    if (m_SettingsPanel) {
        m_SettingsPanel->SetActive(m_SettingsOpen);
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
