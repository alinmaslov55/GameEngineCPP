#include "Scripts/UI/Overlays/BranchDraftOverlay.h"

#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UIPanel.h>

namespace Sandbox::UI {

void BranchDraftOverlay::Open(Engine::Scene& scene) {
    Close(&scene);
    m_Open = true;
    SimulationPauseStack::Acquire();

    m_Root = scene.CreateGameObject("BranchDraftOverlay");
    WidgetBuilder::MakePanel(*m_Root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 200, { 0.04f, 0.04f, 0.08f, 0.78f }, true);

    for (size_t i = 0; i < Cards.size(); ++i) {
        const auto& card = Cards[i];
        auto* btnGo = WidgetBuilder::MakeButton(
            scene,
            "BranchCard_" + std::to_string(i),
            m_Root,
            { (static_cast<float>(i) - 1.0f) * 250.0f, 0.0f },
            { 220.0f, 300.0f },
            201,
            RarityTint(card.Rarity),
            card.Name + " [" + card.Rarity + "]",
            1.0f,
            [this, i]() {
                if (OnCardSelected) {
                    OnCardSelected(i);
                }
            });
        m_CardButtonObjects.push_back(btnGo);
    }

    WidgetBuilder::WireHorizontalFocus(m_CardButtonObjects);
    Engine::UIButtonComponent::SetFocusedButton(nullptr);
}

void BranchDraftOverlay::Close(Engine::Scene* scene) {
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
    }
    m_CardButtonObjects.clear();
    if (m_Root) {
        Engine::Scene* targetScene = scene ? scene : m_Root->GetScene();
        if (targetScene) {
            targetScene->DestroyGameObject(m_Root);
        }
        m_Root = nullptr;
    }
}

bool BranchDraftOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool BranchDraftOverlay::PausesSimulation() const noexcept {
    return true;
}

const std::vector<Engine::GameObject*>& BranchDraftOverlay::GetCardButtons() const noexcept {
    return m_CardButtonObjects;
}

glm::vec4 BranchDraftOverlay::RarityTint(const std::string& rarity) noexcept {
    if (rarity == "Rare") return { 0.16f, 0.36f, 0.68f, 0.94f };
    if (rarity == "Epic") return { 0.48f, 0.18f, 0.68f, 0.94f };
    if (rarity == "Legendary") return { 0.85f, 0.62f, 0.12f, 0.96f };
    return { 0.24f, 0.24f, 0.28f, 0.92f };
}

} // namespace Sandbox::UI
