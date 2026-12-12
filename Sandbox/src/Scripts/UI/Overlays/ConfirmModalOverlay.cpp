#include "Scripts/UI/Overlays/ConfirmModalOverlay.h"

#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/UIWidgetBuilder.h"

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/UI/Widgets/UILabel.h>
#include <Engine/UI/Widgets/UIPanel.h>
#include <Engine/Utils/Logger.h>

namespace Sandbox::UI {

namespace {

void EnablePortraitCenterOverride(Engine::UIRectTransform& rect) noexcept {
    rect.UsePortraitOverride = true;
    rect.PortraitAnchorOverride = Engine::UIAnchor::Center;
}

void ApplyPortraitOverrideToButton(Engine::GameObject* go) {
    if (!go) {
        return;
    }
    if (auto* p = go->GetComponent<Engine::UIPanel>()) {
        EnablePortraitCenterOverride(p->rectTransform);
    }
    if (auto* l = go->GetComponent<Engine::UILabel>()) {
        EnablePortraitCenterOverride(l->rectTransform);
    }
}

} // namespace

void ConfirmModalOverlay::Open(Engine::Scene& scene) {
    ENGINE_TRACE_FUNC();
    Close(&scene);
    m_Open = true;
    if (PauseSimulation) {
        SimulationPauseStack::Acquire();
    }
    m_Scene = &scene;

    const bool hasTertiary = !TertiaryLabel.empty();
    const glm::vec2 cardSize = hasTertiary ? glm::vec2{ 620.0f, 250.0f } : glm::vec2{ 500.0f, 250.0f };

    auto* backdrop = scene.CreateGameObject("ConfirmModalBackdrop");
    if (!backdrop) {
        ENGINE_ERROR("ConfirmModalOverlay::Open failed to create backdrop GameObject for '{}'", Title);
        Close(&scene);
        return;
    }
    m_RootUUID = backdrop->GetUUID();
    WidgetBuilder::MakePanel(*backdrop, Engine::UIAnchor::Center, { 0.0f, 0.0f }, { 1920.0f, 1080.0f }, 260,
                             { 0.02f, 0.02f, 0.04f, 0.72f }, /*ignoreSafeArea=*/true);

    auto* card = scene.CreateGameObject("ConfirmModalCard");
    card->GetTransform()->SetParent(backdrop->GetTransform(), false);
    if (auto* cardPanel = WidgetBuilder::MakePanel(
            *card, Engine::UIAnchor::Center, { 0.0f, 0.0f }, cardSize, 261, { 0.08f, 0.07f, 0.12f, 0.96f })) {
        EnablePortraitCenterOverride(cardPanel->rectTransform);
    }

    auto* titleGo = scene.CreateGameObject("ConfirmModalTitle");
    titleGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* titleLbl = WidgetBuilder::MakeLabel(
            *titleGo, Title, 1.05f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        titleLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        titleLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        titleLbl->rectTransform.AnchoredOffset = { 0.0f, 82.0f };
        titleLbl->rectTransform.Size = { cardSize.x - 60.0f, 38.0f };
        titleLbl->rectTransform.ZOrder = 262;
        EnablePortraitCenterOverride(titleLbl->rectTransform);
    }

    auto* bodyGo = scene.CreateGameObject("ConfirmModalBody");
    bodyGo->GetTransform()->SetParent(card->GetTransform(), false);
    if (auto* bodyLbl = WidgetBuilder::MakeLabel(
            *bodyGo, Body, 0.78f, Engine::TextAlignH::Center, Engine::TextAlignV::Middle)) {
        bodyLbl->rectTransform.Anchor = Engine::UIAnchor::Center;
        bodyLbl->rectTransform.Pivot = { 0.5f, 0.5f };
        bodyLbl->rectTransform.AnchoredOffset = { 0.0f, 18.0f };
        bodyLbl->rectTransform.Size = { cardSize.x - 60.0f, 76.0f };
        bodyLbl->rectTransform.ZOrder = 262;
        bodyLbl->maxWrapWidth = cardSize.x - 80.0f;
        EnablePortraitCenterOverride(bodyLbl->rectTransform);
    }

    auto invokeModalAction = [this](const char* actionName, const std::function<void()>& action) {
        (void)actionName;
        ENGINE_DEBUG("ConfirmModalOverlay: Action '{}' clicked for '{}'", actionName, Title);
        auto cb = action;
        auto* owner = OwnerStack;
        auto* sc = m_Scene;
        if (owner && sc && owner->Top() == this) {
            owner->Pop(*sc);
        } else {
            Close(sc);
        }
        if (cb) {
            cb();
        }
    };

    if (hasTertiary) {
        auto* primaryGo = WidgetBuilder::MakeButton(
            scene, "Btn_ModalConfirm", card, { -188.0f, -72.0f }, { 172.0f, 44.0f }, 262,
            { 0.24f, 0.34f, 0.24f, 0.96f }, PrimaryLabel, 0.78f,
            [this, invokeModalAction]() { invokeModalAction("Primary", OnConfirm); });
        auto* secondaryGo = WidgetBuilder::MakeButton(
            scene, "Btn_ModalSecondary", card, { 0.0f, -72.0f }, { 172.0f, 44.0f }, 262,
            { 0.42f, 0.18f, 0.22f, 0.96f }, SecondaryLabel, 0.78f,
            [this, invokeModalAction]() { invokeModalAction("Secondary", OnCancel); });
        auto* tertiaryGo = WidgetBuilder::MakeButton(
            scene, "Btn_ModalCancel", card, { 188.0f, -72.0f }, { 172.0f, 44.0f }, 262,
            { 0.22f, 0.21f, 0.30f, 0.96f }, TertiaryLabel, 0.78f,
            [this, invokeModalAction]() { invokeModalAction("Tertiary", OnTertiary); });

        ApplyPortraitOverrideToButton(primaryGo);
        ApplyPortraitOverrideToButton(secondaryGo);
        ApplyPortraitOverrideToButton(tertiaryGo);
        m_PrimaryButtonUUID = primaryGo ? primaryGo->GetUUID() : 0;
        m_SecondaryButtonUUID = secondaryGo ? secondaryGo->GetUUID() : 0;
        m_TertiaryButtonUUID = tertiaryGo ? tertiaryGo->GetUUID() : 0;
        WidgetBuilder::WireHorizontalFocus({ primaryGo, secondaryGo, tertiaryGo });
    } else {
        auto* primaryGo = WidgetBuilder::MakeButton(
            scene, "Btn_ModalConfirm", card, { -108.0f, -72.0f }, { 190.0f, 44.0f }, 262,
            { 0.42f, 0.18f, 0.22f, 0.96f }, PrimaryLabel, 0.85f,
            [this, invokeModalAction]() { invokeModalAction("Confirm", OnConfirm); });
        auto* secondaryGo = WidgetBuilder::MakeButton(
            scene, "Btn_ModalCancel", card, { 108.0f, -72.0f }, { 190.0f, 44.0f }, 262,
            { 0.22f, 0.21f, 0.30f, 0.96f }, SecondaryLabel, 0.85f,
            [this, invokeModalAction]() { invokeModalAction("Cancel", OnCancel); });

        ApplyPortraitOverrideToButton(primaryGo);
        ApplyPortraitOverrideToButton(secondaryGo);
        m_PrimaryButtonUUID = primaryGo ? primaryGo->GetUUID() : 0;
        m_SecondaryButtonUUID = secondaryGo ? secondaryGo->GetUUID() : 0;
        m_TertiaryButtonUUID = 0;
        WidgetBuilder::WireHorizontalFocus({ primaryGo, secondaryGo });
    }
    ENGINE_INFO("ConfirmModalOverlay: Opened '{}' (tertiary={}, pauseSim={})", Title, hasTertiary, PauseSimulation);
}

void ConfirmModalOverlay::Close(Engine::Scene* scene) {
    ENGINE_TRACE_FUNC();
    if (m_Open) {
        m_Open = false;
        if (PauseSimulation) {
            SimulationPauseStack::Release();
        }
        ENGINE_INFO("ConfirmModalOverlay: Closed '{}'", Title);
    }
    Engine::Scene* targetScene = scene ? scene : m_Scene;
    if (targetScene && m_RootUUID != 0) {
        if (auto* root = targetScene->FindGameObjectByUUID(m_RootUUID)) {
            targetScene->DestroyGameObject(root);
        }
    }
    m_RootUUID = 0;
    m_PrimaryButtonUUID = 0;
    m_SecondaryButtonUUID = 0;
    m_TertiaryButtonUUID = 0;
    m_Scene = nullptr;
}

bool ConfirmModalOverlay::IsOpen() const noexcept {
    return m_Open;
}

bool ConfirmModalOverlay::PausesSimulation() const noexcept {
    return PauseSimulation;
}

bool ConfirmModalOverlay::IsCancellable() const noexcept {
    return true;
}

Engine::GameObject* ConfirmModalOverlay::GetInitialFocusButton(Engine::Scene& scene) const noexcept {
    if (FocusCancelByDefault) {
        if (!TertiaryLabel.empty()) {
            return GetTertiaryButton(scene);
        }
        return GetSecondaryButton(scene);
    }
    return GetPrimaryButton(scene);
}

Engine::GameObject* ConfirmModalOverlay::GetPrimaryButton(Engine::Scene& scene) const noexcept {
    return (m_PrimaryButtonUUID != 0) ? scene.FindGameObjectByUUID(m_PrimaryButtonUUID) : nullptr;
}

Engine::GameObject* ConfirmModalOverlay::GetSecondaryButton(Engine::Scene& scene) const noexcept {
    return (m_SecondaryButtonUUID != 0) ? scene.FindGameObjectByUUID(m_SecondaryButtonUUID) : nullptr;
}

Engine::GameObject* ConfirmModalOverlay::GetTertiaryButton(Engine::Scene& scene) const noexcept {
    return (m_TertiaryButtonUUID != 0) ? scene.FindGameObjectByUUID(m_TertiaryButtonUUID) : nullptr;
}

} // namespace Sandbox::UI
