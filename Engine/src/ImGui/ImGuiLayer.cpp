#include "Engine/ImGui/ImGuiLayer.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <system_error>
#include <utility>

namespace Engine {

namespace {
std::string s_IniFilePath;
bool s_ResetLayoutRequested = false;
bool s_Initialized = false;
ImGuiLayer::LayoutBuilderFn s_LayoutBuilder = nullptr;
} // namespace

bool ImGuiLayer::IsInitialized() noexcept {
    return s_Initialized;
}

void ImGuiLayer::Init(SDL_Window* window, SDL_GLContext glContext) {
    ENGINE_CORE_TRACE_FUNC();
    if (s_Initialized) {
        ENGINE_CORE_WARN("ImGuiLayer::Init: Already initialized");
        return;
    }
    if (!window || !glContext) {
        ENGINE_CORE_ERROR("ImGuiLayer::Init called with invalid window ({}) or glContext ({})",
                          static_cast<const void*>(window), static_cast<const void*>(glContext));
        return;
    }

    ENGINE_CORE_INFO("Initializing ImGuiLayer...");
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();

    // Enable Keyboard Controls and Docking
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    // Optional: io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable; // Enables tearing off windows outside the main window

    if (!s_IniFilePath.empty()) {
        io.IniFilename = s_IniFilePath.c_str();
    }
    s_ResetLayoutRequested = false;

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();

    // Setup Platform/Renderer backends
    if (!ImGui_ImplSDL3_InitForOpenGL(window, glContext)) {
        ENGINE_CORE_ERROR("Failed to initialize ImGui SDL3 backend for OpenGL");
        ImGui::DestroyContext();
        return;
    }
    if (!ImGui_ImplOpenGL3_Init("#version 410 core")) {
        ENGINE_CORE_ERROR("Failed to initialize ImGui OpenGL3 backend");
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return;
    }

    s_Initialized = true;
    ENGINE_CORE_INFO("ImGuiLayer initialized successfully (Keyboard Nav & Docking enabled)");
}

void ImGuiLayer::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    s_ResetLayoutRequested = false;
    s_LayoutBuilder = nullptr;

    if (!s_Initialized && !ImGui::GetCurrentContext()) {
        return;
    }

    ENGINE_CORE_INFO("Shutting down ImGuiLayer...");

    if (ImGui::GetCurrentContext() != nullptr) {
        ImGuiIO& io = ImGui::GetIO();
        if (io.BackendRendererUserData != nullptr) {
            ImGui_ImplOpenGL3_Shutdown();
        }
        if (io.BackendPlatformUserData != nullptr) {
            ImGui_ImplSDL3_Shutdown();
        }
        ImGui::DestroyContext();
    }
    s_Initialized = false;
    ENGINE_CORE_INFO("ImGuiLayer shut down");
}

void ImGuiLayer::Begin() {
    if (!ImGui::GetCurrentContext()) {
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    if (io.BackendRendererUserData != nullptr) {
        ImGui_ImplOpenGL3_NewFrame();
    }
    if (io.BackendPlatformUserData != nullptr) {
        ImGui_ImplSDL3_NewFrame();
    }
    ImGui::NewFrame();
}

void ImGuiLayer::End() {
    if (!ImGui::GetCurrentContext()) {
        return;
    }
    ImGui::Render();
    ImGuiIO& io = ImGui::GetIO();
    if (io.BackendRendererUserData != nullptr) {
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        Renderer::RestoreBaselineState();
    }
}

void ImGuiLayer::SetIniFilePath(const std::filesystem::path& filepath) {
    ENGINE_CORE_TRACE_FUNC();
    if (filepath.empty()) {
        s_IniFilePath.clear();
        if (ImGui::GetCurrentContext()) {
            ImGui::GetIO().IniFilename = nullptr;
        }
        ENGINE_CORE_DEBUG("ImGuiLayer: Cleared workspace layout ini filepath");
        return;
    }

    s_IniFilePath = filepath.lexically_normal().generic_string();
    if (ImGui::GetCurrentContext()) {
        ImGui::GetIO().IniFilename = s_IniFilePath.c_str();
        std::error_code ec;
        if (GImGui && GImGui->SettingsLoaded && std::filesystem::exists(filepath, ec)) {
            ImGui::LoadIniSettingsFromDisk(s_IniFilePath.c_str());
        }
    }
    ENGINE_CORE_INFO("ImGuiLayer: Workspace layout file set to '{}'", s_IniFilePath);
}

const std::string& ImGuiLayer::GetIniFilePath() {
    return s_IniFilePath;
}

void ImGuiLayer::ResetWorkspaceLayout() {
    ENGINE_CORE_TRACE_FUNC();
    s_ResetLayoutRequested = true;
    ENGINE_CORE_INFO("ImGuiLayer: Scheduled reset to Default Workspace layout");
}

void ImGuiLayer::SetLayoutBuilder(LayoutBuilderFn builder) {
    s_LayoutBuilder = std::move(builder);
    ENGINE_CORE_DEBUG("ImGuiLayer: Custom layout builder {}", s_LayoutBuilder ? "set" : "cleared");
}

void ImGuiLayer::ApplyDefaultWorkspaceLayout(unsigned int dockspaceId, float width, float height) {
    ENGINE_CORE_TRACE_FUNC();
    const ImVec2 workSize(std::max(width, 640.0f), std::max(height, 360.0f));

    ImGui::DockBuilderRemoveNode(dockspaceId);
    if (GImGui && GImGui->CurrentWindow != nullptr) {
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
    } else {
        ImGui::DockBuilderAddNode(dockspaceId, 0);
        if (ImGuiDockNode* rootNode = ImGui::DockBuilderGetNode(dockspaceId)) {
            rootNode->SetLocalFlags(ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_CentralNode);
        }
    }
    ImGui::DockBuilderSetNodeSize(dockspaceId, workSize);

    ImGuiID dockMainId = dockspaceId;

    // 1. Top Toolbar strip (~40px height across resolutions, tabless, fixed vertical height)
    const float toolbarRatio = std::clamp(40.0f / workSize.y, 0.025f, 0.07f);
    ImGuiID dockTopId = ImGui::DockBuilderSplitNode(dockMainId, ImGuiDir_Up, toolbarRatio, nullptr, &dockMainId);
    if (ImGuiDockNode* topNode = ImGui::DockBuilderGetNode(dockTopId)) {
        topNode->SetLocalFlags(topNode->LocalFlags | ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoDockingSplit | ImGuiDockNodeFlags_NoResizeY);
    }

    // 2. Left Column (18% width): Hierarchy (top 62%) + Tile Palette (bottom 38%)
    ImGuiID dockLeftId = ImGui::DockBuilderSplitNode(dockMainId, ImGuiDir_Left, 0.18f, nullptr, &dockMainId);
    ImGuiID dockLeftBottomId = ImGui::DockBuilderSplitNode(dockLeftId, ImGuiDir_Down, 0.38f, nullptr, &dockLeftId);

    // 3. Right Column (29% of remaining ~82% = ~23.8% total width): Inspector (top 76%) + Profiler (bottom 24%)
    ImGuiID dockRightId = ImGui::DockBuilderSplitNode(dockMainId, ImGuiDir_Right, 0.29f, nullptr, &dockMainId);
    ImGuiID dockRightBottomId = ImGui::DockBuilderSplitNode(dockRightId, ImGuiDir_Down, 0.24f, nullptr, &dockRightId);

    // 4. Center Column: Bottom Dock (28% height for Asset Browser & Console tabs) + Scene (72% Central Node)
    ImGuiID dockBottomId = ImGui::DockBuilderSplitNode(dockMainId, ImGuiDir_Down, 0.28f, nullptr, &dockMainId);

    // 5. Dock all 8 editor panels
    ImGui::DockBuilderDockWindow("Toolbar", dockTopId);
    ImGui::DockBuilderDockWindow("Hierarchy", dockLeftId);
    ImGui::DockBuilderDockWindow("Tile Palette", dockLeftBottomId);
    ImGui::DockBuilderDockWindow("Inspector", dockRightId);
    ImGui::DockBuilderDockWindow("Profiler", dockRightBottomId);
    ImGui::DockBuilderDockWindow("Asset Browser", dockBottomId);
    ImGui::DockBuilderDockWindow("Console", dockBottomId);
    ImGui::DockBuilderDockWindow("Scene", dockMainId);

    ImGui::DockBuilderFinish(dockspaceId);
    ENGINE_CORE_INFO("ImGuiLayer: Applied Default Workspace layout ({:.0f}x{:.0f})", workSize.x, workSize.y);
}

void ImGuiLayer::BeginDockspace() {
    if (!ImGui::GetCurrentContext()) {
        return;
    }
    // Create a fullscreen window with no title bar or borders to act as the dockspace host
    ImGuiWindowFlags window_flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    window_flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    window_flags |= ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

    ImGui::Begin("Editor Dockspace", nullptr, window_flags);
    ImGui::PopStyleVar(2);

    // Submit the actual DockSpace (building the Default Workspace first if needed)
    ImGuiIO& io = ImGui::GetIO();
    if (io.ConfigFlags & ImGuiConfigFlags_DockingEnable) {
        ImGuiID dockspace_id = ImGui::GetID("MainDockSpace");
        const bool needsLayoutBuild = (ImGui::DockBuilderGetNode(dockspace_id) == nullptr) || s_ResetLayoutRequested;
        if (needsLayoutBuild) {
            ENGINE_CORE_DEBUG("ImGuiLayer: Building workspace dockspace layout ({:.0f}x{:.0f})",
                              viewport->WorkSize.x, viewport->WorkSize.y);
            s_ResetLayoutRequested = false;
            if (s_LayoutBuilder) {
                s_LayoutBuilder(dockspace_id, viewport->WorkSize.x, viewport->WorkSize.y);
            } else {
                ApplyDefaultWorkspaceLayout(dockspace_id, viewport->WorkSize.x, viewport->WorkSize.y);
            }
            ImGui::MarkIniSettingsDirty();
        }
        ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);
    }
}

void ImGuiLayer::EndDockspace() {
    if (!ImGui::GetCurrentContext()) {
        return;
    }
    ImGui::End();
}

} // namespace Engine
