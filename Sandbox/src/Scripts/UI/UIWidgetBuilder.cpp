#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/Utils/Logger.h>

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
    ENGINE_TRACE_FUNC();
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
                                          float scale,
                                          Engine::TextAlignH alignH,
                                          Engine::TextAlignV alignV) {
    ENGINE_TRACE_FUNC();
    auto* label = go.AddComponent<Engine::UILabel>();
    label->text = text;
    label->scale = scale;
    label->font = Engine::Font::GetDefault();
    label->useRectTransform = true;
    label->alignment = alignH;
    label->alignmentV = alignV;
    if (auto* panel = go.GetComponent<Engine::UIPanel>()) {
        label->rectTransform = panel->rectTransform;
        label->rectTransform.ZOrder = panel->rectTransform.ZOrder + 1;
    } else {
        label->rectTransform.Anchor = Engine::UIAnchor::Center;
        label->rectTransform.Pivot = { 0.5f, 0.5f };
        label->rectTransform.ZOrder = 1;
    }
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
    ENGINE_TRACE_FUNC();
    auto* bGo = scene.CreateGameObject(name);
    if (!bGo) {
        ENGINE_ERROR("UIWidgetBuilder::MakeButton failed to create GameObject '{}'", name);
        return nullptr;
    }
    if (parent) {
        bGo->GetTransform()->SetParent(parent->GetTransform(), false);
    }
    MakePanel(*bGo, Engine::UIAnchor::Center, offset, size, zOrder, color);
    MakeLabel(*bGo, labelText, labelScale, Engine::TextAlignH::Center, Engine::TextAlignV::Middle);
    auto* btn = bGo->AddComponent<Engine::UIButtonComponent>();
    btn->OnClick = std::move(onClick);
    return bGo;
}

Engine::GameObject* WidgetBuilder::MakeToggleButton(Engine::Scene& scene,
                                                    const std::string& name,
                                                    Engine::GameObject* parent,
                                                    const glm::vec2& offset,
                                                    const glm::vec2& size,
                                                    int zOrder,
                                                    const glm::vec4& color,
                                                    const std::string& labelPrefix,
                                                    bool initialState,
                                                    float labelScale,
                                                    std::function<void(bool newState)> onToggle) {
    ENGINE_TRACE_FUNC();
    auto statePtr = std::make_shared<bool>(initialState);
    auto makeText = [labelPrefix](bool on) {
        return labelPrefix + (on ? ": [ON]" : ": [OFF]");
    };
    Engine::GameObject* bGo = MakeButton(scene, name, parent, offset, size, zOrder, color,
                                         makeText(initialState), labelScale, nullptr);
    if (!bGo) {
        return nullptr;
    }
    if (auto* btn = bGo->GetComponent<Engine::UIButtonComponent>()) {
        btn->OnClick = [bGo, statePtr, makeText, onToggle = std::move(onToggle)]() {
            *statePtr = !(*statePtr);
            ENGINE_DEBUG("UIWidgetBuilder: Toggle '{}' switched to {}", bGo->GetName(), *statePtr ? "ON" : "OFF");
            if (auto* lbl = bGo->GetComponent<Engine::UILabel>()) {
                lbl->text = makeText(*statePtr);
            }
            if (onToggle) {
                onToggle(*statePtr);
            }
        };
    }
    return bGo;
}

StepperRowWidgets WidgetBuilder::MakeStepperRow(Engine::Scene& scene,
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
                                                std::function<void(Engine::UILabel* valueLabel)> onIncrement) {
    ENGINE_TRACE_FUNC();
    StepperRowWidgets widgets;
    auto* rowGo = scene.CreateGameObject(name);
    if (!rowGo) {
        ENGINE_ERROR("UIWidgetBuilder::MakeStepperRow failed to create GameObject '{}'", name);
        return widgets;
    }
    widgets.Root = rowGo;
    if (parent) {
        rowGo->GetTransform()->SetParent(parent->GetTransform(), false);
    }
    MakePanel(*rowGo, Engine::UIAnchor::Center, offset, rowSize, zOrder, color);

    const float btnSize = std::max(28.0f, rowSize.y - 6.0f);
    const float leftTitleW = rowSize.x * 0.48f;

    auto* titleGo = scene.CreateGameObject(name + "_Title");
    titleGo->GetTransform()->SetParent(rowGo->GetTransform(), false);
    auto* titleLbl = MakeLabel(*titleGo, titleText, labelScale, Engine::TextAlignH::Left, Engine::TextAlignV::Middle);
    titleLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
    titleLbl->rectTransform.Pivot = { 0.5f, 0.5f };
    titleLbl->rectTransform.AnchoredOffset = { offset.x - rowSize.x * 0.5f + leftTitleW * 0.5f + 12.0f, offset.y };
    titleLbl->rectTransform.Size = { leftTitleW, rowSize.y };
    titleLbl->rectTransform.ZOrder = zOrder + 1;

    const float decX = offset.x + 24.0f;
    const float incX = offset.x + rowSize.x * 0.5f - btnSize * 0.5f - 8.0f;
    const float valX = 0.5f * (decX + incX);
    const float valW = std::max(40.0f, incX - decX - btnSize);

    auto* valGo = scene.CreateGameObject(name + "_Value");
    valGo->GetTransform()->SetParent(rowGo->GetTransform(), false);
    auto* valLbl = MakeLabel(*valGo, initialValueText, labelScale, Engine::TextAlignH::Center, Engine::TextAlignV::Middle);
    valLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
    valLbl->rectTransform.Pivot = { 0.5f, 0.5f };
    valLbl->rectTransform.AnchoredOffset = { valX, offset.y };
    valLbl->rectTransform.Size = { valW, rowSize.y };
    valLbl->rectTransform.ZOrder = zOrder + 1;
    widgets.ValueLabel = valLbl;

    const glm::vec4 stepBtnColor{
        std::min(1.0f, color.r + 0.12f),
        std::min(1.0f, color.g + 0.12f),
        std::min(1.0f, color.b + 0.15f),
        0.95f
    };
    widgets.DecrementButton = MakeButton(scene, name + "_Dec", rowGo, { decX, offset.y }, { btnSize, btnSize },
                                         zOrder + 1, stepBtnColor, "<", labelScale,
                                         [valLbl, cb = std::move(onDecrement)]() { if (cb) cb(valLbl); });
    widgets.IncrementButton = MakeButton(scene, name + "_Inc", rowGo, { incX, offset.y }, { btnSize, btnSize },
                                         zOrder + 1, stepBtnColor, ">", labelScale,
                                         [valLbl, cb = std::move(onIncrement)]() { if (cb) cb(valLbl); });
    WireHorizontalFocus({ widgets.DecrementButton, widgets.IncrementButton });
    return widgets;
}

void WidgetBuilder::WireHorizontalFocus(const std::vector<Engine::GameObject*>& buttons) {
    ENGINE_TRACE_FUNC();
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

void WidgetBuilder::WireVerticalFocus(const std::vector<Engine::GameObject*>& buttons, bool wrapAround) {
    ENGINE_TRACE_FUNC();
    const size_t count = buttons.size();
    for (size_t i = 0; i < count; ++i) {
        if (!buttons[i]) {
            continue;
        }
        if (auto* btn = buttons[i]->GetComponent<Engine::UIButtonComponent>()) {
            uint64_t upUUID = 0;
            uint64_t downUUID = 0;
            if (i > 0 && buttons[i - 1]) {
                upUUID = buttons[i - 1]->GetUUID();
            } else if (wrapAround && count > 1 && buttons.back()) {
                upUUID = buttons.back()->GetUUID();
            }
            if (i + 1 < count && buttons[i + 1]) {
                downUUID = buttons[i + 1]->GetUUID();
            } else if (wrapAround && count > 1 && buttons.front()) {
                downUUID = buttons.front()->GetUUID();
            }
            btn->SetNeighbors(upUUID, downUUID, btn->LeftNeighborUUID, btn->RightNeighborUUID);
        }
    }
}

void WidgetBuilder::WireGridFocus(const std::vector<std::vector<Engine::GameObject*>>& rows,
                                  bool wrapHorizontal,
                                  bool wrapVertical) {
    ENGINE_TRACE_FUNC();
    const size_t rowCount = rows.size();
    for (size_t r = 0; r < rowCount; ++r) {
        const size_t colCount = rows[r].size();
        for (size_t c = 0; c < colCount; ++c) {
            Engine::GameObject* cell = rows[r][c];
            if (!cell) continue;
            auto* btn = cell->GetComponent<Engine::UIButtonComponent>();
            if (!btn) continue;

            uint64_t upUUID = 0, downUUID = 0, leftUUID = 0, rightUUID = 0;
            if (colCount > 1) {
                if (c > 0 && rows[r][c - 1]) leftUUID = rows[r][c - 1]->GetUUID();
                else if (wrapHorizontal && rows[r].back()) leftUUID = rows[r].back()->GetUUID();
                if (c + 1 < colCount && rows[r][c + 1]) rightUUID = rows[r][c + 1]->GetUUID();
                else if (wrapHorizontal && rows[r].front()) rightUUID = rows[r].front()->GetUUID();
            }
            if (rowCount > 1) {
                auto resolveRowNeighbor = [&](size_t targetRow) -> uint64_t {
                    if (rows[targetRow].empty()) {
                        return 0;
                    }
                    const size_t targetCol = std::min(c, rows[targetRow].size() - 1);
                    return rows[targetRow][targetCol] ? rows[targetRow][targetCol]->GetUUID() : 0;
                };

                if (r > 0) {
                    upUUID = resolveRowNeighbor(r - 1);
                } else if (wrapVertical) {
                    upUUID = resolveRowNeighbor(rowCount - 1);
                }
                if (r + 1 < rowCount) {
                    downUUID = resolveRowNeighbor(r + 1);
                } else if (wrapVertical) {
                    downUUID = resolveRowNeighbor(0);
                }
            }
            btn->SetNeighbors(upUUID, downUUID, leftUUID, rightUUID);
        }
    }
}

} // namespace Sandbox::UI
