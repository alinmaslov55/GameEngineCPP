#include "Editor/EditorLayer.h"
#include "Scripts/Utils/SceneContext.h"

#include "Scene/AlphaRunScene.h"
#include "Scene/DemoScene.h"
#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/UI/PauseControllerComponent.h"

#include <Engine/Animation/Animator.h>
#include <Engine/Audio/AudioManager.h>
#include <Engine/Audio/MusicDirector.h>
#include <Engine/Core/Application.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Core/Time.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/ImGui/ImGuiLayer.h>
#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Renderer/RHI/Renderer.h>
#include <Engine/Renderer/Renderer2D.h>
#include <Engine/Renderer/SceneRenderer.h>
#include <Engine/Renderer/Terrain/TerrainRenderer.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/Scene/Serialization/SceneSerializer.h>
#include <Engine/Utils/Logger.h>

#include <imgui.h>
#include <string>

namespace Sandbox {

EditorLayer::EditorLayer()
    : Engine::Layer("EditorLayer") {}

void EditorLayer::OnAttach() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("Attaching EditorLayer...");
    PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(false);
    Engine::ResourceManager::DiscoverAssetRoot("Sandbox");
    Engine::ImGuiLayer::SetIniFilePath(Engine::ResourceManager::GetAssetRoot() / "editor_layout.ini");

    m_EditorScene = DemoScene::CreateVillageScene();
    if (!m_EditorScene) {
        ENGINE_ERROR("EditorLayer::OnAttach failed to create initial Village scene!");
    }
    m_ActiveScene = m_EditorScene;
    m_SceneState = SceneState::Edit;
    Engine::SceneManager::LoadScene(m_ActiveScene);

    Engine::FramebufferSpecification fbSpec;
    fbSpec.Width = 1280;
    fbSpec.Height = 720;
    m_Framebuffer = std::make_shared<Engine::Framebuffer>(fbSpec);

    m_ContentBrowserPanel.SetRootDirectory(Engine::ResourceManager::GetAssetRoot() / "assets");

    std::filesystem::path dataDir = Engine::ResourceManager::GetAssetRoot() / "assets" / "data";
    if (!std::filesystem::exists(dataDir)) {
        ENGINE_WARN("EditorLayer: Asset data directory '{}' missing; falling back to 'Sandbox/assets/data'", dataDir.string());
        dataDir = "Sandbox/assets/data";
    }
    Engine::GameplayData::Init(dataDir.string());
    ENGINE_DEBUG("EditorLayer: Attached (assetRoot='{}', scene='{}', dataDir='{}')",
                 Engine::ResourceManager::GetAssetRoot().string(),
                 m_EditorScene ? m_EditorScene->GetName() : "<null>",
                 dataDir.string());
}

void EditorLayer::OnDetach() {
    ENGINE_TRACE_FUNC();
    ENGINE_INFO("Detaching EditorLayer...");
    if (m_SceneState == SceneState::Play) {
        ENGINE_DEBUG("EditorLayer::OnDetach stopping active Play session");
        OnSceneStop();
    }
    RunTransitionService::ClearQuitHandler();
    RunSessionManager::ResetAudioAndInputPauseState();
    Sandbox::SceneContext::ClearAll();
    Engine::GameplayData::Shutdown();

    m_SelectedEntityUUID = 0;
    m_RuntimeScene.reset();
    m_ActiveScene.reset();
    m_EditorScene.reset();
    m_Framebuffer.reset();
}

void EditorLayer::OnUpdate(float deltaTime) {
    // 1. Resize Framebuffer and Camera projections if the Scene viewport panel changed dimensions
    const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
    if (m_Framebuffer && viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
        const auto spec = m_Framebuffer->GetSpecification();
        const uint32_t vpW = static_cast<uint32_t>(viewportSize.x);
        const uint32_t vpH = static_cast<uint32_t>(viewportSize.y);
        if (spec.Width != vpW || spec.Height != vpH) {
            ENGINE_DEBUG("EditorLayer: Resizing viewport framebuffer from {}x{} to {}x{}", spec.Width, spec.Height, vpW, vpH);
            m_Framebuffer->Resize(vpW, vpH);
            m_EditorCamera.OnViewportResize(vpW, vpH);
            if (m_ActiveScene) {
                m_ActiveScene->OnViewportResize(vpW, vpH);
            }
        }
    }

    // 2. Step Runtime Simulation (when in Play Mode) or Ambient Particles (in Edit Mode)
    // Note: Engine::Input::Update() is already called once per frame inside Window::PollEvents().
    if (Engine::Input::IsKeyJustPressed(SDL_SCANCODE_F5)) {
        ENGINE_INFO("EditorLayer: Reloading all GameplayData tables (F5)");
        Engine::GameplayData::ReloadAll();
    }
    if (m_SceneState == SceneState::Play && m_ActiveScene) {
        Engine::SceneManager::UpdateRuntime(deltaTime);
        auto nextScene = Engine::SceneManager::GetActiveScene();
        if (nextScene != m_ActiveScene) {
            ENGINE_INFO("EditorLayer: Runtime scene transitioned from '{}' to '{}'",
                        m_ActiveScene ? m_ActiveScene->GetName() : "<null>",
                        nextScene ? nextScene->GetName() : "<null>");
            m_ActiveScene = nextScene;
            m_RuntimeScene = nextScene;
            if (m_ActiveScene) {
                BindPlayQuitHooks(*m_ActiveScene);
                if (viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
                    m_ActiveScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                                    static_cast<uint32_t>(viewportSize.y));
                }
            }
        }
        if (m_StopPlayRequested) {
            ENGINE_DEBUG("EditorLayer: Processing deferred Play stop request");
            m_StopPlayRequested = false;
            OnSceneStop();
        }
    } else if (m_SceneState == SceneState::Edit && m_ActiveScene) {
        for (const auto& go : m_ActiveScene->GetGameObjects()) {
            if (!go || go->IsPooled() || !go->IsActiveInHierarchy()) {
                continue;
            }
            if (auto* ps = go->GetComponent<Engine::ParticleSystem>()) {
                ps->Update(deltaTime);
            }
            if (auto* ss = go->GetComponent<Engine::SquashStretchComponent>()) {
                ss->Update(deltaTime);
            }
            if (auto* anim = go->GetComponent<Engine::Animator>()) {
                if (anim->IsPreviewPlaying()) {
                    anim->Update(deltaTime);
                }
            }
        }
    }

    // 3. Render Scene into Offscreen Framebuffer
    if (m_Framebuffer) {
        Engine::Renderer2D::ResetStats();
        m_Framebuffer->Bind();
        Engine::Renderer::SetClearColor({0.1f, 0.1f, 0.1f, 1.0f});
        Engine::Renderer::Clear();

        if (m_SceneState == SceneState::Edit) {
            Engine::SceneManager::Render(&m_EditorCamera.GetCamera());
        } else {
            Engine::SceneManager::Render(nullptr);
        }

        m_Framebuffer->Unbind();
    }
}

void EditorLayer::OnImGuiRender() {
    RenderMenuBar();
    RenderSaveLoadModals();
    RenderToolbar();

    Engine::GameObject* selectedEntity = m_ActiveScene
        ? m_ActiveScene->FindGameObjectByUUID(m_SelectedEntityUUID)
        : nullptr;
    if (!selectedEntity) {
        if (m_SelectedEntityUUID != 0) {
            ENGINE_DEBUG("EditorLayer: Cleared stale selected entity UUID {}", m_SelectedEntityUUID);
        }
        m_SelectedEntityUUID = 0;
    }

    m_ViewportPanel.OnImGuiRender(
        m_Framebuffer,
        m_ActiveScene,
        m_EditorCamera,
        m_SceneState == SceneState::Edit,
        selectedEntity,
        m_TilePalettePanel,
        m_ContentBrowserPanel
    );

    m_HierarchyPanel.OnImGuiRender(m_ActiveScene, selectedEntity, &m_ShowHierarchy);
    m_SelectedEntityUUID = selectedEntity ? selectedEntity->GetUUID() : 0;
    selectedEntity = m_ActiveScene ? m_ActiveScene->FindGameObjectByUUID(m_SelectedEntityUUID) : nullptr;

    m_InspectorPanel.OnImGuiRender(selectedEntity, &m_ShowInspector);
    m_TilePalettePanel.OnImGuiRender(m_ActiveScene, selectedEntity, &m_ShowTilePalette);
    m_ContentBrowserPanel.OnImGuiRender(m_ActiveScene, &m_ShowAssetBrowser);
    m_ProfilerPanel.OnImGuiRender(&m_ShowProfiler, m_ActiveScene);
    m_ConsolePanel.OnImGuiRender(&m_ShowConsole);
}

void EditorLayer::OnScenePlay() {
    ENGINE_TRACE_FUNC();
    if (m_SceneState == SceneState::Play || !m_EditorScene) {
        ENGINE_WARN("EditorLayer::OnScenePlay ignored (state={}, hasEditorScene={})",
                    static_cast<int>(m_SceneState), m_EditorScene != nullptr);
        return;
    }

    Engine::TerrainRenderer::ClearBrushPreview();

    // Snapshot editorScene directly via in-memory JSON (skips pooled procedural props & string dump/parse)
    const nlohmann::json snapshot = Engine::SceneSerializer(m_EditorScene).SerializeToJson();
    m_RuntimeScene = std::make_shared<Engine::Scene>(m_EditorScene->GetName());
    if (!Engine::SceneSerializer(m_RuntimeScene).DeserializeFromJson(snapshot)) {
        ENGINE_ERROR("Failed to clone scene for Play Mode!");
        m_RuntimeScene.reset();
        return;
    }
    ENGINE_DEBUG("EditorLayer: Cloned runtime scene '{}' ({} entities)",
                 m_RuntimeScene->GetName(), m_RuntimeScene->GetGameObjects().size());

    const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
    if (viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
        m_RuntimeScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                         static_cast<uint32_t>(viewportSize.y));
    }

    Sandbox::SceneBootstrapRegistry::BindScene(m_RuntimeScene);

    m_StopPlayRequested = false;
    RunTransitionService::RegisterQuitHandler([this]() {
        m_StopPlayRequested = true;
    });
    if (m_RuntimeScene) {
        BindPlayQuitHooks(*m_RuntimeScene);
    }

    m_ActiveScene = m_RuntimeScene;
    Engine::SceneManager::LoadScene(m_ActiveScene);
    m_ActiveScene->OnRuntimeStart();
    if (m_SelectedEntityUUID != 0 && !m_ActiveScene->FindGameObjectByUUID(m_SelectedEntityUUID)) {
        m_SelectedEntityUUID = 0;
    }
    m_SceneState = SceneState::Play;
    ENGINE_INFO("Entered PLAY mode");
}

void EditorLayer::BindPlayQuitHooks(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    for (const auto& go : scene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy()) {
            continue;
        }
        if (auto* pauseCtrl = go->GetComponent<PauseControllerComponent>()) {
            pauseCtrl->OnQuitRequested = [this]() {
                m_StopPlayRequested = true;
            };
            ENGINE_DEBUG("EditorLayer: Bound Play quit hook on PauseController '{}'", go->GetName());
        }
        if (auto* station = go->GetComponent<SanctuaryStationComponent>();
            station && (station->Kind == SanctuaryStationKind::TitleOverlay ||
                        station->Kind == SanctuaryStationKind::StartMenu)) {
            station->OnQuitRequested = [this]() {
                m_StopPlayRequested = true;
            };
            ENGINE_DEBUG("EditorLayer: Bound Play quit hook on SanctuaryStation '{}'", go->GetName());
        }
    }
}

void EditorLayer::OnSceneStop() {
    ENGINE_TRACE_FUNC();
    if (m_SceneState == SceneState::Edit) {
        ENGINE_DEBUG("EditorLayer::OnSceneStop ignored (already in Edit mode)");
        return;
    }

    m_StopPlayRequested = false;
    RunTransitionService::ClearQuitHandler();
    RunSessionManager::ResetAudioAndInputPauseState();

    Engine::SceneManager::CancelTransition();
    if (m_ActiveScene && m_ActiveScene != m_EditorScene && m_ActiveScene->IsRuntimeRunning()) {
        m_ActiveScene->OnRuntimeStop();
    }
    if (m_RuntimeScene && m_RuntimeScene != m_ActiveScene && m_RuntimeScene->IsRuntimeRunning()) {
        m_RuntimeScene->OnRuntimeStop();
    }

    Engine::Time::Reset();
    Engine::MusicDirector::Shutdown();
    Engine::AudioManager::StopBus(Engine::AudioBus::Master);
    Engine::SceneRenderer::ClearDebugHitboxes();

    m_ActiveScene = m_EditorScene;
    const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
    if (m_ActiveScene && viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
        m_ActiveScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                        static_cast<uint32_t>(viewportSize.y));
    }

    Engine::SceneManager::LoadScene(m_ActiveScene);
    m_RuntimeScene.reset();

    if (m_SelectedEntityUUID != 0 && (!m_ActiveScene || !m_ActiveScene->FindGameObjectByUUID(m_SelectedEntityUUID))) {
        m_SelectedEntityUUID = 0;
    }
    m_SceneState = SceneState::Edit;
    ENGINE_INFO("Stopped PLAY mode and restored pre-play Editor scene");
}

void EditorLayer::RenderMenuBar() {
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Save Scene As...", nullptr, false, m_SceneState == SceneState::Edit)) {
                ENGINE_DEBUG("EditorLayer: Opening Save Scene modal");
                m_OpenSavePopup = true;
            }
            if (ImGui::MenuItem("Load Scene...")) {
                ENGINE_DEBUG("EditorLayer: Opening Load Scene modal");
                m_OpenLoadPopup = true;
            }
            if (ImGui::MenuItem("Open Alpha Test Scene")) {
                ENGINE_INFO("EditorLayer: Opening Alpha Test scene");
                if (m_SceneState == SceneState::Play) {
                    OnSceneStop();
                }
                const std::string resolvedAlpha = Engine::ResourceManager::ResolvePath("assets/AlphaTest.scene");
                if (!std::filesystem::exists(resolvedAlpha)) {
                    ENGINE_INFO("EditorLayer: Generating missing 'assets/AlphaTest.scene'");
                    if (!AlphaRunScene::SaveAlphaTestScene("assets/AlphaTest.scene", 42ULL)) {
                        ENGINE_ERROR("EditorLayer: Failed to generate 'assets/AlphaTest.scene'");
                    }
                }
                auto alphaScene = std::make_shared<Engine::Scene>("AlphaTest");
                Engine::SceneSerializer deserializer(alphaScene);
                if (deserializer.Deserialize("assets/AlphaTest.scene")) {
                    m_EditorScene = alphaScene;
                    m_ActiveScene = m_EditorScene;
                    const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
                    if (viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
                        m_ActiveScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                                        static_cast<uint32_t>(viewportSize.y));
                    }
                    Engine::SceneManager::LoadScene(m_ActiveScene);
                    m_SelectedEntityUUID = 0;
                    ENGINE_INFO("EditorLayer: Loaded 'assets/AlphaTest.scene'");
                } else {
                    ENGINE_ERROR("EditorLayer: Failed to deserialize 'assets/AlphaTest.scene'");
                }
            }
            if (ImGui::MenuItem("Open Sanctuary Hub")) {
                ENGINE_INFO("EditorLayer: Opening Sanctuary Hub scene");
                if (m_SceneState == SceneState::Play) {
                    OnSceneStop();
                }
                m_EditorScene = AlphaRunScene::CreateSanctuaryHubScene();
                if (!m_EditorScene) {
                    ENGINE_ERROR("EditorLayer: Failed to create Sanctuary Hub scene");
                }
                m_ActiveScene = m_EditorScene;
                const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
                if (m_ActiveScene && viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
                    m_ActiveScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                                    static_cast<uint32_t>(viewportSize.y));
                }
                Engine::SceneManager::LoadScene(m_ActiveScene);
                m_SelectedEntityUUID = 0;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit")) {
                ENGINE_INFO("EditorLayer: Exit requested from File menu");
                Engine::Application::Get().Close();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            ImGui::MenuItem("Hierarchy", nullptr, &m_ShowHierarchy);
            ImGui::MenuItem("Inspector", nullptr, &m_ShowInspector);
            ImGui::MenuItem("Tile Palette", nullptr, &m_ShowTilePalette);
            ImGui::MenuItem("Asset Browser", nullptr, &m_ShowAssetBrowser);
            ImGui::MenuItem("Profiler", nullptr, &m_ShowProfiler);
            ImGui::MenuItem("Console", nullptr, &m_ShowConsole);
            ImGui::Separator();
            if (ImGui::MenuItem("Reset Default Workspace")) {
                ENGINE_INFO("EditorLayer: Resetting workspace layout to defaults");
                m_ShowHierarchy = true;
                m_ShowInspector = true;
                m_ShowTilePalette = true;
                m_ShowAssetBrowser = true;
                m_ShowProfiler = true;
                m_ShowConsole = true;
                Engine::ImGuiLayer::ResetWorkspaceLayout();
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Data")) {
            if (ImGui::MenuItem("Reload All Data Tables", "F5")) {
                ENGINE_INFO("EditorLayer: Reloading all GameplayData tables from Data menu");
                Engine::GameplayData::ReloadAll();
            }
            ImGui::EndMenu();
        }

        ImGui::EndMenuBar();
    }
}

void EditorLayer::RenderSaveLoadModals() {
    if (m_OpenSavePopup) {
        ImGui::OpenPopup("Save Scene");
        m_OpenSavePopup = false;
    }

    if (ImGui::BeginPopupModal("Save Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Enter filepath:");
        ImGui::InputText("##savepath", m_FilepathBuffer, sizeof(m_FilepathBuffer));

        if (ImGui::Button("Save", ImVec2(120, 0))) {
            Engine::SceneSerializer saveSerializer(m_EditorScene);
            if (saveSerializer.Serialize(m_FilepathBuffer)) {
                ENGINE_INFO("Saved scene to: '{}'", m_FilepathBuffer);
            } else {
                ENGINE_ERROR("Failed to save scene to: '{}'", m_FilepathBuffer);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            ENGINE_DEBUG("EditorLayer: Cancelled Save Scene modal");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (m_OpenLoadPopup) {
        ImGui::OpenPopup("Load Scene");
        m_OpenLoadPopup = false;
    }

    if (ImGui::BeginPopupModal("Load Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Enter filepath:");
        ImGui::InputText("##loadpath", m_FilepathBuffer, sizeof(m_FilepathBuffer));

        if (ImGui::Button("Load", ImVec2(120, 0))) {
            if (m_SceneState == SceneState::Play) {
                OnSceneStop();
            }

            auto loadedScene = std::make_shared<Engine::Scene>("Loaded Level");
            Engine::SceneSerializer deserializer(loadedScene);
            if (deserializer.Deserialize(m_FilepathBuffer)) {
                m_EditorScene = loadedScene;
                m_ActiveScene = m_EditorScene;
                const glm::vec2 viewportSize = m_ViewportPanel.GetViewportSize();
                if (viewportSize.x > 0.0f && viewportSize.y > 0.0f) {
                    m_ActiveScene->OnViewportResize(static_cast<uint32_t>(viewportSize.x),
                                                    static_cast<uint32_t>(viewportSize.y));
                }
                Engine::SceneManager::LoadScene(m_ActiveScene);
                m_SelectedEntityUUID = 0;
                ENGINE_INFO("Loaded scene from: '{}'", m_FilepathBuffer);
            } else {
                ENGINE_ERROR("Failed to load scene from: '{}'", m_FilepathBuffer);
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            ENGINE_DEBUG("EditorLayer: Cancelled Load Scene modal");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EditorLayer::RenderToolbar() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
    ImGui::Begin("Toolbar", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    {
        if (m_SceneState == SceneState::Edit) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.55f, 0.25f, 1.0f));
            if (ImGui::Button("Play", ImVec2(80.0f, 0.0f))) {
                ENGINE_DEBUG("EditorLayer: Toolbar Play button clicked");
                OnScenePlay();
            }
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.20f, 0.20f, 1.0f));
            if (ImGui::Button("Stop", ImVec2(80.0f, 0.0f))) {
                ENGINE_DEBUG("EditorLayer: Toolbar Stop button clicked");
                OnSceneStop();
            }
            ImGui::PopStyleColor();
        }

        ImGui::SameLine();
        if (m_SceneState == SceneState::Edit) {
            ImGui::TextColored(ImVec4(0.5f, 0.85f, 1.0f, 1.0f), "[EDIT MODE]");
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset Camera")) {
                ENGINE_DEBUG("EditorLayer: Toolbar Reset Camera clicked");
                m_EditorCamera.Reset();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("| MMB/RMB: Pan | Alt+Drag or Q/E: Orbit (Yaw %.0f°, Pitch %.0f°) | Scroll: Dist %.1f",
                                m_EditorCamera.GetYawDegrees(),
                                m_EditorCamera.GetPitchDegrees(),
                                m_EditorCamera.GetDistance());
        } else {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.4f, 1.0f), "[PLAY MODE]");
            ImGui::SameLine();
            ImGui::TextDisabled("| WASD: Move | SPACE: Jump | Changes revert on Stop");
        }
    }
    ImGui::End();
    ImGui::PopStyleVar();
}

} // namespace Sandbox

