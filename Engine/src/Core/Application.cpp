#include "Engine/Core/Application.h"
#include "Engine/Core/Time.h"
#include "Engine/Core/Profiling/FrameProfiler.h"
#include "Engine/Core/Profiling/ScopedProfileTimer.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Renderer/PostProcessor.h"
#include "Engine/Renderer/Shadows/ShadowMap.h"
#include "Engine/Renderer/Shadows/TorchShadowMap.h"
#include "Engine/Renderer/Terrain/TerrainRenderer.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/SpriteAtlas.h"
#include "Engine/UI/Font.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Utils/Logger.h"

#ifdef ENGINE_BUILD_EDITOR
#include "Engine/ImGui/ImGuiLayer.h"
#endif

namespace Engine {

namespace {

void ClearBackbuffer(const Window& window, const glm::vec4& color = {0.1f, 0.1f, 0.1f, 1.0f}) {
    const int fbW = window.GetFramebufferWidth() > 0 ? window.GetFramebufferWidth() : window.GetWidth();
    const int fbH = window.GetFramebufferHeight() > 0 ? window.GetFramebufferHeight() : window.GetHeight();
    Renderer::SetViewport(
        0, 0,
        static_cast<uint32_t>(fbW),
        static_cast<uint32_t>(fbH)
    );
    Renderer::SetClearColor(color);
    Renderer::Clear();
}

} // namespace

Application* Application::s_Instance = nullptr;

Application& Application::Get() {
    return *s_Instance;
}

Application* Application::TryGet() noexcept {
    return s_Instance;
}

Application::Application() {
    s_Instance = this;
    ENGINE_CORE_TRACE("Application constructor called");
    Initialize();
}

Application::~Application() {
    ENGINE_CORE_TRACE("Application destructor called");
    Shutdown();
    if (s_Instance == this) {
        s_Instance = nullptr;
    }
}

void Application::Initialize() {
    Logger::Init();
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Initializing Isometric Engine...");

    ResourceManager::DiscoverAssetRoot("Sandbox");

    m_Window = std::make_unique<Window>("Isometric Engine", 1280, 720);
    if (!m_Window->IsInitialized()) {
        ENGINE_CORE_CRITICAL("Failed to initialize engine window!");
        m_Running = false;
        m_Window.reset();
        return;
    }
    Time::Init();
    Input::Init();
    Input::SetViewportRect(
        { 0.0f, 0.0f },
        { static_cast<float>(m_Window->GetWidth()), static_cast<float>(m_Window->GetHeight()) }
    );
    JobSystem::Init();
    AudioManager::Init();
    Renderer::Init();
    Renderer2D::Init();
    TerrainRenderer::Init();
    ShadowMap::Init(2048);
    TorchShadowMap::Init(512);
    PostProcessor::Init();

#ifdef ENGINE_BUILD_EDITOR
    ImGuiLayer::Init(m_Window->GetSDLWindow(), m_Window->GetGLContext());
#endif

    m_Initialized = true;
    ENGINE_CORE_INFO("Isometric Engine initialized successfully");
}

void Application::PushLayer(std::unique_ptr<Layer> layer) {
    ENGINE_CORE_TRACE_FUNC();
    if (!layer) {
        ENGINE_CORE_WARN("Application::PushLayer ignored null layer");
        return;
    }
    ENGINE_CORE_INFO("Application: Pushing layer '{}'", layer->GetName());
    layer->OnAttach();
    m_Layers.push_back(std::move(layer));
}

void Application::Run() {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_Initialized || !m_Running || !m_Window || !m_Window->IsInitialized()) {
        ENGINE_CORE_WARN("Application::Run aborted: application or window not ready (init={}, running={})",
                         m_Initialized, m_Running);
        return;
    }
    ENGINE_CORE_INFO("Starting application run loop");

    while (m_Running) {
        FrameProfiler::Get().BeginFrame();
        // 1. Process Events
        m_Window->PollEvents();
        if (m_Window->ShouldClose()) {
            ENGINE_CORE_INFO("Window close requested, terminating run loop");
            m_Running = false;
            break;
        }

        if (m_Window->IsMinimized() ||
            m_Window->GetWidth() <= 0 || m_Window->GetHeight() <= 0 ||
            m_Window->GetFramebufferWidth() <= 0 || m_Window->GetFramebufferHeight() <= 0) {
            SDL_Delay(16);
            FrameProfiler::Get().EndFrame();
            continue;
        }

        // 2. Update Engine / Layers
        Time::Update();
        ResourceManager::ProcessPendingUploads(4);
        AudioManager::Update();
        MusicDirector::Update(Time::GetUnscaledDeltaTime());
        const float deltaTime = Time::GetDeltaTime();

        if (!m_Layers.empty()) {
#ifdef ENGINE_BUILD_EDITOR
            for (auto& layer : m_Layers) {
                layer->OnUpdate(deltaTime);
            }

            // Prepare default window backbuffer for ImGui presentation
            ClearBackbuffer(*m_Window);
#else
            // Distribution mode: prepare default OS window backbuffer before layers render directly to it
            ClearBackbuffer(*m_Window);

            for (auto& layer : m_Layers) {
                layer->OnUpdate(deltaTime);
            }
#endif
        } else {
            Update();
            ClearBackbuffer(*m_Window);
            Renderer2D::ResetStats();
            SceneManager::Render();
        }

#ifdef ENGINE_BUILD_EDITOR
        // 3. Render UI Layer & Dockspace
        if (ImGuiLayer::IsInitialized()) {
            ImGuiLayer::Begin();
            ImGuiLayer::BeginDockspace();

            {
                ENGINE_PROFILE_SCOPE(ProfileCategory::EditorUI);
                for (auto& layer : m_Layers) {
                    layer->OnImGuiRender();
                }
                if (m_ImGuiRenderCallback) {
                    m_ImGuiRenderCallback();
                }
            }

            ImGuiLayer::EndDockspace();
            ImGuiLayer::End();
        }
#endif

        // 4. Swap Buffers
        {
            ENGINE_PROFILE_SCOPE(ProfileCategory::SwapBuffers);
            m_Window->SwapBuffers();
        }
        FrameProfiler::Get().EndFrame();
    }
    ENGINE_CORE_INFO("Application run loop finished");
}

void Application::Update() {
    SceneManager::Update(Time::GetDeltaTime());
}

void Application::Render() {
    Renderer::SetClearColor({0.1f, 0.1f, 0.1f, 1.0f});
    Renderer::Clear();

    SceneManager::Render();
    m_Window->SwapBuffers();
}

bool Application::IsRunning() const {
    return m_Running && !m_Window->ShouldClose();
}

Window& Application::GetWindow() {
    return *m_Window;
}

const Window& Application::GetWindow() const {
    return *m_Window;
}

bool Application::IsInitialized() const noexcept {
    return m_Initialized;
}

#ifdef ENGINE_BUILD_EDITOR
void Application::SetImGuiRenderCallback(std::function<void()> callback) {
    ENGINE_CORE_DEBUG("Application: ImGui render callback {}", callback ? "registered" : "cleared");
    m_ImGuiRenderCallback = std::move(callback);
}
#endif

void Application::Close() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Application close requested");
    m_Running = false;
}

void Application::Shutdown() {
    if (!m_Initialized) {
        return;
    }
    ENGINE_CORE_INFO("Shutting down Isometric Engine...");

    // Detach and destroy layers first while OpenGL context and subsystems are still active
    ENGINE_CORE_DEBUG("Application: Detaching {} layers", m_Layers.size());
    for (auto it = m_Layers.rbegin(); it != m_Layers.rend(); ++it) {
        if (*it) {
            (*it)->OnDetach();
        }
    }
    m_Layers.clear();

    SceneManager::Shutdown();

    // Drain pending async texture decodes and join workers before clearing caches
    ResourceManager::WaitForPendingUploads();
    JobSystem::Shutdown();

    // Clear caches to gracefully destroy OpenGL textures, audio buffers, fonts and atlases
    ResourceManager::ClearType<Texture>();
    ResourceManager::ClearType<AudioClip>();
    ResourceManager::ClearType<SpriteAtlas>();
    ResourceManager::ClearType<Font>();
    ResourceManager::ClearPathCache();

#ifdef ENGINE_BUILD_EDITOR
    ImGuiLayer::Shutdown();
#endif

    PostProcessor::Shutdown();
    TorchShadowMap::Shutdown();
    ShadowMap::Shutdown();
    TerrainRenderer::Shutdown();
    Renderer2D::Shutdown();
    Renderer::Shutdown();
    MusicDirector::Shutdown();
    AudioManager::Shutdown();
    Input::Shutdown();
    m_Window.reset();
    ENGINE_CORE_INFO("Isometric Engine shutdown complete");
    Logger::Shutdown();
    m_Initialized = false;
}
} // namespace Engine
