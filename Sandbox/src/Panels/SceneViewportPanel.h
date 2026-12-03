#ifndef SANDBOX_SCENEVIEWPORTPANEL_H
#define SANDBOX_SCENEVIEWPORTPANEL_H

#include "Panels/ContentBrowserPanel.h"
#include "Panels/TilePalettePanel.h"

#include <Engine/Renderer/Cameras/EditorCamera.h>
#include <Engine/Renderer/RHI/Framebuffer.h>
#include <Engine/Renderer/Cameras/ViewportAspectSimulator.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>

#include <cstdint>
#include <glm/glm.hpp>
#include <memory>

namespace Sandbox {

class SceneViewportPanel {
public:
    void OnImGuiRender(const std::shared_ptr<Engine::Framebuffer>& framebuffer,
                       const std::shared_ptr<Engine::Scene>& activeScene,
                       Engine::EditorCamera& editorCamera,
                       bool isEditMode,
                       Engine::GameObject*& selectedEntity,
                       TilePalettePanel& palettePanel,
                       const ContentBrowserPanel& contentBrowser);

    void SetAspectMode(Engine::ViewportAspectMode mode) noexcept;
    [[nodiscard]] Engine::ViewportAspectMode GetAspectMode() const noexcept;

    void SetShowSafeArea(bool show) noexcept;
    [[nodiscard]] bool IsShowingSafeArea() const noexcept;

    [[nodiscard]] const glm::vec2& GetViewportSize() const noexcept;
    [[nodiscard]] const glm::vec2& GetViewportOffset() const noexcept;

private:
    glm::vec2 m_ViewportSize = { 1280.0f, 720.0f };
    glm::vec2 m_ViewportOffset = { 0.0f, 0.0f };
    Engine::ViewportAspectMode m_AspectMode = Engine::ViewportAspectMode::Free;
    bool m_ShowSafeArea = false;
    bool m_HasActiveSplatStroke = false;
    glm::vec2 m_LastSplatStrokeXZ = { 0.0f, 0.0f };
};

} // namespace Sandbox

#endif // SANDBOX_SCENEVIEWPORTPANEL_H
