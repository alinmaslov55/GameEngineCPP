#include "Scripts/UI/Overlays/BranchDraftOverlay.h"

#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox::UI {

void BranchDraftOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);
    m_Open = true;
    SimulationPauseStack::Acquire();

    m_Scene = &scene;
    auto* root = scene.CreateGameObject("BranchDraftOverlay");
    if (!root) {
        ENGINE_ERROR("BranchDraftOverlay::Open failed to create root GameObject");
        Close(&scene);
        return;
    }
    m_RootUUID = root->GetUUID();
    WidgetBuilder::MakePanel(*root, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 200, { 0.04f, 0.04f, 0.08f, 0.78f }, true);

    if (Cards.empty()) {
        ENGINE_WARN("BranchDraftOverlay::Open opened with 0 draft cards");
    }

    for (size_t i = 0; i < Cards.size(); ++i) {
        const auto& card = Cards[i];
        auto* btnGo = WidgetBuilder::MakeButton(
            scene,
            "BranchCard_" + std::to_string(i),
            root,
            { (static_cast<float>(i) - 1.0f) * 250.0f, 0.0f },
            { 220.0f, 300.0f },
            201,
            RarityTint(card.Rarity),
            card.Name + " [" + card.Rarity + "]",
            1.0f,
            [this, i]() {
                ENGINE_DEBUG("BranchDraftOverlay: Draft card index {} selected", i);
                if (OnCardSelected) {
                    OnCardSelected(i);
                }
            });
        m_CardButtonObjects.push_back(btnGo);
    }

    WidgetBuilder::WireHorizontalFocus(m_CardButtonObjects);
    Engine::UIButtonComponent::SetFocusedButton(nullptr);
    ENGINE_INFO("BranchDraftOverlay: Opened with {} card(s)", Cards.size());
}

void BranchDraftOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
        ENGINE_INFO("BranchDraftOverlay: Closed");
    }
    m_CardButtonObjects.clear();
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_Scene = nullptr;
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
