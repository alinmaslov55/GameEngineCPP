#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>

#include <cstdint>
#include <utility>

namespace Sandbox::UI {

Engine::UIPanel* WidgetBuilder::MakePanel(Engine::GameObject& go,
                                          Engine::UIAnchor anchor,
                                          const glm::vec2& offset,
                                          const glm::vec2& size,
                                          int zOrder,
                                          const glm::vec4& color,
                                          bool ignoreSafeArea) {
    auto* panel = go.AddComponent<Engine::UIPanel>();
    panel->useRectTransform = true;
    panel->rectTransform.Anchor = anchor;
    panel->rectTransform.Pivot = { 0.5f, 0.5f };
    panel->rectTransform.AnchoredOffset = offset;
    panel->rectTransform.Size = size;
    panel->rectTransform.ZOrder = zOrder;
    panel->rectTransform.IgnoreSafeArea = ignoreSafeArea;
    panel->color = color;
    return panel;
}

Engine::UILabel* WidgetBuilder::MakeLabel(Engine::GameObject& go,
                                          const std::string& text,
                                          float scale) {
    auto* label = go.AddComponent<Engine::UILabel>();
    label->text = text;
    label->scale = scale;
    return label;
}

Engine::GameObject* WidgetBuilder::MakeButton(Engine::Scene& scene,
                                              const std::string& name,
                                              Engine::GameObject* parent,
                                              const glm::vec2& offset,
                                              const glm::vec2& size,
                                              int zOrder,
                                              const glm::vec4& color,
                                              const std::string& labelText,
                                              float labelScale,
                                              std::function<void()> onClick) {
    auto* bGo = scene.CreateGameObject(name);
    if (parent) {
        bGo->GetTransform()->SetParent(parent->GetTransform(), false);
    }
    MakePanel(*bGo, Engine::UIAnchor::Center, offset, size, zOrder, color);
    MakeLabel(*bGo, labelText, labelScale);
    auto* btn = bGo->AddComponent<Engine::UIButtonComponent>();
    btn->OnClick = std::move(onClick);
    return bGo;
}

void WidgetBuilder::WireHorizontalFocus(const std::vector<Engine::GameObject*>& buttons) {
    for (size_t i = 0; i < buttons.size(); ++i) {
        if (!buttons[i]) {
            continue;
        }
        if (auto* btn = buttons[i]->GetComponent<Engine::UIButtonComponent>()) {
            const uint64_t leftUUID = (i > 0 && buttons[i - 1]) ? buttons[i - 1]->GetUUID() : 0;
            const uint64_t rightUUID = (i + 1 < buttons.size() && buttons[i + 1]) ? buttons[i + 1]->GetUUID() : 0;
            btn->SetNeighbors(0, 0, leftUUID, rightUUID);
        }
    }
}

} // namespace Sandbox::UI
