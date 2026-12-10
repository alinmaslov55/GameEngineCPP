#ifndef SANDBOX_UI_WIDGET_BUILDER_H
#define SANDBOX_UI_WIDGET_BUILDER_H

#include <Engine/UI/Font.h>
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

struct StepperRowWidgets {
    Engine::GameObject* Root = nullptr;
    Engine::GameObject* DecrementButton = nullptr;
    Engine::GameObject* IncrementButton = nullptr;
    Engine::UILabel* ValueLabel = nullptr;
};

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
                                      float scale = 1.0f,
                                      Engine::TextAlignH alignH = Engine::TextAlignH::Left,
                                      Engine::TextAlignV alignV = Engine::TextAlignV::Top);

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

    static Engine::GameObject* MakeToggleButton(Engine::Scene& scene,
                                                const std::string& name,
                                                Engine::GameObject* parent,
                                                const glm::vec2& offset,
                                                const glm::vec2& size,
                                                int zOrder,
                                                const glm::vec4& color,
                                                const std::string& labelPrefix,
                                                bool initialState,
                                                float labelScale,
                                                std::function<void(bool newState)> onToggle);

    static StepperRowWidgets MakeStepperRow(Engine::Scene& scene,
                                            const std::string& name,
                                            Engine::GameObject* parent,
                                            const glm::vec2& offset,
                                            const glm::vec2& rowSize,
                                            int zOrder,
                                            const glm::vec4& color,
                                            const std::string& titleText,
                                            const std::string& initialValueText,
                                            float labelScale,
                                            std::function<void(Engine::UILabel* valueLabel)> onDecrement,
                                            std::function<void(Engine::UILabel* valueLabel)> onIncrement);

    static void WireHorizontalFocus(const std::vector<Engine::GameObject*>& buttons);
    static void WireVerticalFocus(const std::vector<Engine::GameObject*>& buttons, bool wrapAround = true);
    static void WireGridFocus(const std::vector<std::vector<Engine::GameObject*>>& rows,
                              bool wrapHorizontal = false,
                              bool wrapVertical = false);
};

} // namespace Sandbox::UI

#endif // SANDBOX_UI_WIDGET_BUILDER_H
