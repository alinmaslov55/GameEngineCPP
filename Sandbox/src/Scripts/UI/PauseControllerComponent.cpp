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
#include <Engine/Utils/Logger.h>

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
            ENGINE_DEBUG("PauseControllerComponent: Pause input closing pause menu");
            ClosePause();
        }
        return;
    }

    const bool pausePressed = Engine::Input::IsActionJustPressed("Pause");
    const bool focusLost = !pausePressed &&
        s_AutoPauseOnFocusLossAllowed &&
        Engine::Input::IsPauseOnFocusLossEnabled() &&
        Engine::Input::WasWindowFocusLostThisFrame();
    if (pausePressed || focusLost) {
        if (focusLost) {
            ENGINE_INFO("PauseControllerComponent: Window focus lost — triggering auto-pause");
        } else {
            ENGINE_DEBUG("PauseControllerComponent: Pause input opening pause menu");
        }
        OpenPause();
    }
}

void PauseControllerComponent::OnDisable() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    const bool hadOverlays = !m_OverlayStack.IsEmpty();
    m_OverlayStack.Clear(scene);
    if (hadOverlays) {
        UI::SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
        ENGINE_INFO("PauseControllerComponent: OnDisable cleared active overlay stack and unblocked gameplay input");
    }
}

void PauseControllerComponent::OnDestroy() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    const bool hadOverlays = !m_OverlayStack.IsEmpty();
    m_OverlayStack.Clear(scene);
    if (hadOverlays) {
        UI::SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
        ENGINE_INFO("PauseControllerComponent: OnDestroy cleared active overlay stack and unblocked gameplay input");
    }
}

bool PauseControllerComponent::OpenPause() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene || HasBlockingGameplayOverlayOrWheel(*scene) || !m_OverlayStack.IsEmpty()) {
        ENGINE_DEBUG("PauseControllerComponent::OpenPause blocked (hasScene={}, stackEmpty={})",
                     scene != nullptr, m_OverlayStack.IsEmpty());
        return false;
    }

    m_PauseOverlay.OwnerStack = &m_OverlayStack;
    m_PauseOverlay.OnResumeRequested = [this]() { ClosePause(); };
    m_PauseOverlay.OnQuitRequested = OnQuitRequested;
    const bool pushed = m_OverlayStack.Push(&m_PauseOverlay, *scene, /*cancellable=*/true);
    if (pushed) {
        ENGINE_INFO("PauseControllerComponent: Opened pause menu");
    } else {
        ENGINE_WARN("PauseControllerComponent: Failed to push PauseMenuOverlay");
    }
    return pushed;
}

bool PauseControllerComponent::ClosePause() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_WARN("PauseControllerComponent::ClosePause skipped: no active scene");
        return false;
    }

    if (m_OverlayStack.Top() == &m_PauseOverlay) {
        const bool popped = m_OverlayStack.Pop(*scene);
        if (popped) {
            ENGINE_INFO("PauseControllerComponent: Closed pause menu");
        }
        return popped;
    }
    if (m_OverlayStack.Contains(&m_PauseOverlay)) {
        ENGINE_WARN("PauseControllerComponent::ClosePause clearing stack because PauseMenuOverlay was not top");
        m_OverlayStack.Clear(scene);
        return true;
    }
    return false;
}

bool PauseControllerComponent::IsPaused() const noexcept {
    return m_PauseOverlay.IsOpen();
}

void PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(bool allowed) noexcept {
    ENGINE_DEBUG("PauseControllerComponent: AutoPauseOnFocusLossAllowed set to {}", allowed);
    s_AutoPauseOnFocusLossAllowed = allowed;
}

bool PauseControllerComponent::IsAutoPauseOnFocusLossAllowed() noexcept {
    return s_AutoPauseOnFocusLossAllowed;
}

} // namespace Sandbox
