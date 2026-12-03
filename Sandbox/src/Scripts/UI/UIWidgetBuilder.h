#ifndef SANDBOX_UI_WIDGET_BUILDER_H
#define SANDBOX_UI_WIDGET_BUILDER_H

#include <Engine/UI/Widgets/UIPanel.h>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <functional>
#include <string>
#include <vector>

namespace Engine {
class GameObject;
class Scene;
class UILabel;
} // namespace Engine

namespace Sandbox::UI {

/// @brief Shared factory helpers for native screen-space UIPanel / UILabel / UIButtonComponent widgets.
class WidgetBuilder {
public:
    static Engine::UIPanel* MakePanel(Engine::GameObject& go,
                                      Engine::UIAnchor anchor,
                                      const glm::vec2& offset,
                                      const glm::vec2& size,
                                      int zOrder,
                                      const glm::vec4& color,
                                      bool ignoreSafeArea = false);

    static Engine::UILabel* MakeLabel(Engine::GameObject& go,
                                      const std::string& text,
                                      float scale = 1.0f);

    static Engine::GameObject* MakeButton(Engine::Scene& scene,
                                          const std::string& name,
                                          Engine::GameObject* parent,
                                          const glm::vec2& offset,
                                          const glm::vec2& size,
                                          int zOrder,
                                          const glm::vec4& color,
                                          const std::string& labelText,
                                          float labelScale,
                                          std::function<void()> onClick);

    static void WireHorizontalFocus(const std::vector<Engine::GameObject*>& buttons);
};

} // namespace Sandbox::UI

#endif // SANDBOX_UI_WIDGET_BUILDER_H
