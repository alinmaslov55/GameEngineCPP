#include "Scripts/UI/Overlays/PauseMenuOverlay.h"

#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UIButtonComponent.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>

namespace Sandbox::UI {

void PauseMenuOverlay::Open(Engine::Scene& scene) {
    if (m_Open) {
        return;
    }
    m_Open = true;
    m_Scene = &scene;
    SimulationPauseStack::Acquire();

    auto* backdrop = scene.CreateGameObject("PauseOverlayBackdrop");
    m_RootUUID = backdrop ? backdrop->GetUUID() : 0;
    WidgetBuilder::MakePanel(*backdrop, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 240,
                             { 0.02f, 0.02f, 0.04f, 0.72f }, /*ignoreSafeArea=*/true);

    auto* card = scene.CreateGameObject("PauseOverlayCard");
    card->GetTransform()->SetParent(backdrop->GetTransform(), false);
    if (auto* cardPanel = WidgetBuilder::MakePanel(*card, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 480.0f, 300.0f },
                                                   241, { 0.07f, 0.06f, 0.11f, 0.95f })) {
        cardPanel->rectTransform.UsePortraitOverride = true;
        cardPanel->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::Center;
    }

    auto* headerGo = scene.CreateGameObject("PauseHeader");
    m_HeaderLabelUUID = headerGo ? headerGo->GetUUID() : 0;
    headerGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* headerLbl = WidgetBuilder::MakeLabel(
            *headerGo, "PAUSED", 1.3f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        headerLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        headerLbl->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::Center;
        headerLbl->rectTransform.UsePortraitOverride = true;
        headerLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        headerLbl->rectTransform.AnchoredOffset = { 0.0f, 92.0f };
        headerLbl->rectTransform.Size = { 420.0f, 44.0f };
        headerLbl->rectTransform.ZOrder = 242;
        headerLbl->dropShadow = true;
        headerLbl->color = { 1.0f, 0.88f, 0.56f, 1.0f };
    }

    auto* resumeGo = WidgetBuilder::MakeButton(
        scene,
        "Btn_PauseResume",
        card,
        { 0.0f, 0.0f },
        { 280.0f, 46.0f },
        242,
        { 0.24f, 0.20f, 0.30f, 0.96f },
        "Resume",
        0.85f,
        [this]() {
            if (OnResumeRequested) {
                OnResumeRequested();
            } else if (OwnerStack && m_Scene && OwnerStack->Top() == this) {
                OwnerStack->Pop(*m_Scene);
            } else {
                Close(m_Scene);
            }
        });
    if (resumeGo) {
        if (auto* p = resumeGo->GetComponent<Engine::UIPanel>()) {
            p->rectTransform.UsePortraitOverride = true;
            p->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::Center;
        }
        if (auto* l = resumeGo->GetComponent<Engine::UILabel>()) {
            l->rectTransform.UsePortraitOverride = true;
            l->rectTransform.PortraitAnchorOverride = Engine::UIAnchor::Center;
        }
        WidgetBuilder::WireVerticalFocus({ resumeGo }, true);
    }
    m_ResumeButtonUUID = resumeGo ? resumeGo->GetUUID() : 0;
}

void PauseMenuOverlay::Close(Engine::Scene* scene) {
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (m_Open) {
        m_Open = false;
        SimulationPauseStack::Release();
    }
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_HeaderLabelUUID = 0;
    m_ResumeButtonUUID = 0;
    m_Scene = nullptr;
}

bool PauseMenuOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool PauseMenuOverlay::PausesSimulation() const noexcept {
    return true;
}

bool PauseMenuOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* PauseMenuOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    return GetResumeButton(scene);
}

Engine::GameObject* PauseMenuOverlay::GetRootBackdrop(Engine::Scene& scene) const noexcept {
    return (m_RootUUID != 0) ? scene.FindGameObjectByUUID(m_RootUUID) : nullptr;
}

Engine::UILabel* PauseMenuOverlay::GetHeaderLabel(Engine::Scene& scene) const noexcept {
    auto* go = (m_HeaderLabelUUID != 0) ? scene.FindGameObjectByUUID(m_HeaderLabelUUID) : nullptr;
    return go ? go->GetComponent<Engine::UILabel>() : nullptr;
}

Engine::GameObject* PauseMenuOverlay::GetResumeButton(Engine::Scene& scene) const noexcept {
    return (m_ResumeButtonUUID != 0) ? scene.FindGameObjectByUUID(m_ResumeButtonUUID) : nullptr;
}

} // namespace Sandbox::UI
