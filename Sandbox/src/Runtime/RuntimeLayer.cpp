#include "Runtime/RuntimeLayer.h"

#include "Scene/AlphaRunScene.h"
#include "Scene/DemoScene.h"
#include "Scene/StartMenuScene.h"
#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/PauseControllerComponent.h"
#include "Scripts/Utils/SceneContext.h"

#include <Engine/Core/Application.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Renderer/Renderer2D.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/Scene/Serialization/SceneSerializer.h>
#include <Engine/Utils/Logger.h>

#include <filesystem>
#include <utility>

namespace Sandbox {

RuntimeLayer::RuntimeLayer(std::string startupScenePath)
    : Engine::Layer("RuntimeLayer"),
      m_StartupScenePath(std::move(startupScenePath)) {}

void RuntimeLayer::OnAttach() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("Attaching RuntimeLayer (Standalone Distribution Mode)...");
    PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(true);
    Engine::ResourceManager::DiscoverAssetRoot("Sandbox");

    Engine::UserSettingsData userSettings;
    if (Engine::SaveManager::LoadUserSettings(userSettings)) {
        Engine::SaveManager::ApplyUserSettings(userSettings);
        ENGINE_DEBUG("RuntimeLayer: Loaded and applied user settings");
    } else {
        ENGINE_DEBUG("RuntimeLayer: No saved user settings found; using defaults");
    }

    std::filesystem::path dataDir = Engine::ResourceManager::GetAssetRoot() / "assets" / "data";
    if (!std::filesystem::exists(dataDir)) {
        ENGINE_WARN("RuntimeLayer: Data directory '{}' not found; falling back to 'Sandbox/assets/data'", dataDir.string());
        dataDir = "Sandbox/assets/data";
    }
    Engine::GameplayData::Init(dataDir.string());

    Sandbox::StartMenuScene::EnsureFactoryRegistered();

    if (m_StartupScenePath.empty()) {
        ENGINE_DEBUG("RuntimeLayer: Creating default StartMenuScene");
        m_ActiveScene = Sandbox::StartMenuScene::Create();
        if (!m_ActiveScene) {
            ENGINE_CRITICAL("Fatal Error: Failed to create standalone StartMenuScene!");
            m_StartupFailed = true;
            Engine::Application::Get().Close();
            return;
        }
    } else {
        ENGINE_INFO("RuntimeLayer: Deserializing startup scene '{}'", m_StartupScenePath);
        m_ActiveScene = std::make_shared<Engine::Scene>("Runtime Level");
        Engine::SceneSerializer deserializer(m_ActiveScene);
        if (!deserializer.Deserialize(m_StartupScenePath)) {
            ENGINE_CRITICAL("Fatal Error: Could not load initial scene '{}'!", m_StartupScenePath);
            m_ActiveScene.reset();
            m_StartupFailed = true;
            Engine::Application::Get().Close();
            return;
        }
    }

    const auto& window = Engine::Application::Get().GetWindow();
    if (window.GetWidth() > 0 && window.GetHeight() > 0) {
        m_ViewportWidth = static_cast<uint32_t>(window.GetWidth());
        m_ViewportHeight = static_cast<uint32_t>(window.GetHeight());
        m_ActiveScene->OnViewportResize(m_ViewportWidth, m_ViewportHeight);
        Engine::Input::SetViewportRect(
            { 0.0f, 0.0f },
            { static_cast<float>(m_ViewportWidth), static_cast<float>(m_ViewportHeight) }
        );
    }

    if (!m_StartupScenePath.empty()) {
        Sandbox::SceneBootstrapRegistry::BindScene(m_ActiveScene);
    }
    Engine::SceneManager::LoadScene(m_ActiveScene);
    m_ActiveScene->OnRuntimeStart();

    ENGINE_INFO("Standalone game started: scene '{}' ({}x{})",
                m_ActiveScene->GetName(), m_ViewportWidth, m_ViewportHeight);
}

void RuntimeLayer::OnDetach() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("Detaching RuntimeLayer...");
    PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(false);
    RunSessionManager::FlushUserSettings();
    RunSessionManager::ResetAudioAndInputPauseState();
    if (m_ActiveScene && m_ActiveScene->IsRuntimeRunning()) {
        ENGINE_DEBUG("RuntimeLayer: Stopping active scene '{}'", m_ActiveScene->GetName());
        m_ActiveScene->OnRuntimeStop();
    }
    if (m_ActiveScene) {
        Sandbox::SceneContext::Invalidate(*m_ActiveScene);
    }
    m_ActiveScene.reset();
    Engine::GameplayData::Shutdown();
}

void RuntimeLayer::OnUpdate(float deltaTime) {
    if (!m_ActiveScene) {
        return;
    }

    // 1. Keep scene camera & UI projection synced with OS window size
    const auto& window = Engine::Application::Get().GetWindow();
    if (window.GetWidth() > 0 && window.GetHeight() > 0) {
        const uint32_t winW = static_cast<uint32_t>(window.GetWidth());
        const uint32_t winH = static_cast<uint32_t>(window.GetHeight());
        if (winW != m_ViewportWidth || winH != m_ViewportHeight) {
            m_ViewportWidth = winW;
            m_ViewportHeight = winH;
            m_ActiveScene->OnViewportResize(m_ViewportWidth, m_ViewportHeight);
            ENGINE_DEBUG("RuntimeLayer: Resized viewport to {}x{}", m_ViewportWidth, m_ViewportHeight);
        }
        Engine::Input::SetViewportRect(
            { 0.0f, 0.0f },
            { static_cast<float>(m_ViewportWidth), static_cast<float>(m_ViewportHeight) }
        );
    }

    // 2. Step Runtime Physics/Scripts (via SceneManager to drive SAV-02 fade transitions)
    // Note: Engine::Input::Update() is already called once per frame inside Window::PollEvents().
    auto prevScene = m_ActiveScene;
    Engine::SceneManager::UpdateRuntime(deltaTime);
    m_ActiveScene = Engine::SceneManager::GetActiveScene();
    if (m_ActiveScene && m_ActiveScene != prevScene) {
        ENGINE_INFO("RuntimeLayer: Transitioned active scene to '{}'", m_ActiveScene->GetName());
        if (m_ViewportWidth > 0 && m_ViewportHeight > 0) {
            m_ActiveScene->OnViewportResize(m_ViewportWidth, m_ViewportHeight);
        }
    } else if (!m_ActiveScene && prevScene) {
        ENGINE_WARN("RuntimeLayer: Active scene became null after UpdateRuntime");
    }

    // 3. Render Directly to the OS Window Backbuffer (No Offscreen Framebuffer)
    Engine::Renderer2D::ResetStats();
    Engine::SceneManager::Render(nullptr);
}

bool RuntimeLayer::HasStartupFailed() const {
    return m_StartupFailed;
}

} // namespace Sandbox

