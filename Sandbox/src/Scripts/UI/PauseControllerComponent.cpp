#include "Scripts/UI/PauseControllerComponent.h"

#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/SceneManager.h>
#include <Engine/UI/Widgets/UIRadialWheelComponent.h>

namespace Sandbox {

bool PauseControllerComponent::HasBlockingGameplayOverlayOrWheel(Engine::Scene& scene) {
    if (Engine::SceneManager::IsTransitioning()) {
        return true;
    }

    for (const auto& go : scene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy()) {
            continue;
        }
        if (const auto* prog = go->GetComponent<RunProgressionComponent>(); prog && prog->IsDraftOpen()) {
            return true;
        }
        if (const auto* hud = go->GetComponent<AlphaHUDController>(); hud && hud->IsSummaryOpen()) {
            return true;
        }
        if (const auto* station = go->GetComponent<SanctuaryStationComponent>();
            station && station->Kind == SanctuaryStationKind::TitleOverlay && station->IsOpen()) {
            return true;
        }
        if (const auto* wheel = go->GetComponent<Engine::UIRadialWheelComponent>();
            wheel && (wheel->IsOpen || wheel->WasClosedByCancelThisFrame())) {
            return true;
        }
    }

    return false;
}

void PauseControllerComponent::Update(float /*deltaTime*/) {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (HasBlockingGameplayOverlayOrWheel(*scene)) {
        return;
    }

    if (!m_OverlayStack.IsEmpty()) {
        if (m_OverlayStack.Update(*scene)) {
            return;
        }
        if (Engine::Input::IsActionJustPressed("Pause") && m_OverlayStack.Top() == &m_PauseOverlay) {
            ClosePause();
        }
        return;
    }

    if (Engine::Input::IsActionJustPressed("Pause") ||
        (s_AutoPauseOnFocusLossAllowed &&
         Engine::Input::IsPauseOnFocusLossEnabled() &&
         Engine::Input::WasWindowFocusLostThisFrame())) {
        OpenPause();
    }
}

void PauseControllerComponent::OnDisable() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    const bool hadOverlays = !m_OverlayStack.IsEmpty();
    m_OverlayStack.Clear(scene);
    if (hadOverlays) {
        UI::SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
    }
}

void PauseControllerComponent::OnDestroy() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    const bool hadOverlays = !m_OverlayStack.IsEmpty();
    m_OverlayStack.Clear(scene);
    if (hadOverlays) {
        UI::SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
    }
}

bool PauseControllerComponent::OpenPause() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene || HasBlockingGameplayOverlayOrWheel(*scene) || !m_OverlayStack.IsEmpty()) {
        return false;
    }

    m_PauseOverlay.OwnerStack = &m_OverlayStack;
    m_PauseOverlay.OnResumeRequested = [this]() { ClosePause(); };
    m_PauseOverlay.OnQuitRequested = OnQuitRequested;
    return m_OverlayStack.Push(&m_PauseOverlay, *scene, /*cancellable=*/true);
}

bool PauseControllerComponent::ClosePause() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return false;
    }

    if (m_OverlayStack.Top() == &m_PauseOverlay) {
        return m_OverlayStack.Pop(*scene);
    }
    if (m_OverlayStack.Contains(&m_PauseOverlay)) {
        m_OverlayStack.Clear(scene);
        return true;
    }
    return false;
}

bool PauseControllerComponent::IsPaused() const noexcept {
    return m_PauseOverlay.IsOpen();
}

void PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(bool allowed) noexcept {
    s_AutoPauseOnFocusLossAllowed = allowed;
}

bool PauseControllerComponent::IsAutoPauseOnFocusLossAllowed() noexcept {
    return s_AutoPauseOnFocusLossAllowed;
}

} // namespace Sandbox
