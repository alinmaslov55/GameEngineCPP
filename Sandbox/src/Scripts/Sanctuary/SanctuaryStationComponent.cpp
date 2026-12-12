#include "Scripts/Sanctuary/SanctuaryStationComponent.h"

#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Sanctuary/PlayerInteractionSensor.h"
#include "Scripts/Sanctuary/RootAltarBehavior.h"
#include "Scripts/Sanctuary/RunePedestalBehavior.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Sanctuary/UmbralGateBehavior.h"
#include "Scripts/Sanctuary/WeaponRackBehavior.h"

#include <Engine/Core/Application.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Time.h>
#include <Engine/Data/SaveManager.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void SanctuaryStationComponent::Awake() {
    ENGINE_TRACE_FUNC();
    if (Kind == SanctuaryStationKind::StartMenu) {
        Engine::Input::SetGameplayInputBlocked(true);
        ENGINE_INFO("SanctuaryStation: Awoke StartMenu controller (gameplay input blocked)");
        return;
    }
    Engine::Input::BindActionIfUnbound("Interact", {
        .PrimaryKey = SDL_SCANCODE_E,
        .SecondaryKey = SDL_SCANCODE_UNKNOWN,
        .MouseButton = 0,
        .PadButton = SDL_GAMEPAD_BUTTON_EAST,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_INVALID
    });
    EnsureBehavior();
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::RegisterStation(*go->GetScene(), this);
    }
    ENGINE_INFO("SanctuaryStation: Awoke station kind={} (radius={:.2f})",
        static_cast<int>(Kind), InteractRadius);
}

void SanctuaryStationComponent::OnEnable() {
    ENGINE_TRACE_FUNC();
    if (Kind == SanctuaryStationKind::StartMenu) {
        return;
    }
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::RegisterStation(*go->GetScene(), this);
    }
    ENGINE_DEBUG("SanctuaryStation: Enabled station kind={}", static_cast<int>(Kind));
}

void SanctuaryStationComponent::OnDisable() {
    ENGINE_TRACE_FUNC();
    if (Kind == SanctuaryStationKind::StartMenu) {
        Engine::Input::SetGameplayInputBlocked(false);
        ENGINE_DEBUG("SanctuaryStation: Disabled StartMenu controller (unblocked gameplay input)");
        return;
    }
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::UnregisterStation(*go->GetScene(), this);
    }
    ENGINE_DEBUG("SanctuaryStation: Disabled station kind={}", static_cast<int>(Kind));
}

void SanctuaryStationComponent::Start() {
    ENGINE_TRACE_FUNC();
    if (Kind == SanctuaryStationKind::StartMenu) {
        if (auto* go = GetGameObject(); go && go->GetScene()) {
            SceneContext::UnregisterStation(*go->GetScene(), this);
        }
        m_Behavior.reset();
        Engine::Input::SetGameplayInputBlocked(true);
        EnsureTitleOpened();
        ENGINE_DEBUG("SanctuaryStation: Started StartMenu orbit & overlay");
        return;
    }
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::RegisterStation(*go->GetScene(), this);
    }
    if (Kind == SanctuaryStationKind::TitleOverlay) {
        EnsureTitleOpened();
    } else {
        EnsureBehavior();
    }
    ENGINE_DEBUG("SanctuaryStation: Started station kind={}", static_cast<int>(Kind));
}

bool SanctuaryStationComponent::IsOpen() const noexcept {
    return m_TitleOverlay.IsOpen();
}

bool SanctuaryStationComponent::IsSettingsOpen() const noexcept {
    return m_TitleOverlay.IsSettingsOpen();
}

bool SanctuaryStationComponent::IsPlayerInRange() const noexcept {
    return m_PlayerInRange;
}

const char* SanctuaryStationComponent::GetPromptText() {
    EnsureBehavior();
    return m_Behavior ? m_Behavior->GetPromptText() : "";
}

bool SanctuaryStationComponent::CanInteract(Engine::Scene& scene, Engine::GameObject& player) {
    if (Kind == SanctuaryStationKind::TitleOverlay || Kind == SanctuaryStationKind::StartMenu) {
        return false;
    }
    EnsureBehavior();
    return m_Behavior ? m_Behavior->CanInteract(scene, player) : false;
}

void SanctuaryStationComponent::DismissTitle() {
    ENGINE_TRACE_FUNC();
    m_TitleOverlay.Dismiss();
    ENGINE_INFO("SanctuaryStation: Dismissed title overlay");
}

void SanctuaryStationComponent::ToggleSettings() {
    ENGINE_TRACE_FUNC();
    m_TitleOverlay.ToggleSettings();
    ENGINE_DEBUG("SanctuaryStation: Toggled settings overlay (open={})", m_TitleOverlay.IsSettingsOpen());
}

void SanctuaryStationComponent::ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync) {
    ENGINE_TRACE_FUNC();
    m_TitleOverlay.ApplySettings(masterVol, sfxVol, musicVol, fullscreen, vsync);
    ENGINE_INFO("SanctuaryStation: Applied settings (master={:.2f}, sfx={:.2f}, music={:.2f}, fullscreen={}, vsync={})",
        masterVol, sfxVol, musicVol, fullscreen, vsync);
}

bool SanctuaryStationComponent::Interact() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* player = scene ? SceneContext::GetPlayer(*scene) : nullptr;
    if (!scene || !player || Kind == SanctuaryStationKind::TitleOverlay || Kind == SanctuaryStationKind::StartMenu) {
        ENGINE_WARN("SanctuaryStation::Interact: Rejected interaction (kind={}, hasScene={}, hasPlayer={})",
            static_cast<int>(Kind), scene != nullptr, player != nullptr);
        return false;
    }
    EnsureBehavior();
    if (!m_Behavior) {
        ENGINE_ERROR("SanctuaryStation::Interact: Missing behavior for kind={}", static_cast<int>(Kind));
        return false;
    }
    const bool result = m_Behavior->Interact(*scene, *player);
    ENGINE_INFO("SanctuaryStation: Interaction on kind={} completed (success={})", static_cast<int>(Kind), result);
    return result;
}

void SanctuaryStationComponent::Update(float deltaTime) {
    if (Kind == SanctuaryStationKind::StartMenu) {
        const float unscaledDt = Engine::Time::GetUnscaledDeltaTime();
        const float stepDt = (unscaledDt > 0.0f) ? unscaledDt : std::max(0.0f, deltaTime);
        Engine::Input::AdvanceDeviceIdleTimers(stepDt);

        EnsureTitleOpened();
        if (auto* go = GetGameObject(); go && go->GetScene()) {
            Engine::Scene& scene = *go->GetScene();
            m_DioramaOrbitTime += stepDt;
            const float orbitYaw = std::sin(m_DioramaOrbitTime * 0.22f) * 4.5f;
            const glm::vec3 orbitFocal{
                std::sin(m_DioramaOrbitTime * 0.17f) * 0.55f,
                0.0f,
                0.2f + std::sin(m_DioramaOrbitTime * 0.13f) * 0.30f
            };
            Engine::GameObject* menuCamGo = (m_MenuCameraUUID != 0)
                ? scene.FindGameObjectByUUID(m_MenuCameraUUID)
                : nullptr;
            if (!menuCamGo) {
                for (const auto& candidate : scene.GetGameObjects()) {
                    if (candidate && candidate->GetName() == "MenuCamera") {
                        menuCamGo = candidate.get();
                        m_MenuCameraUUID = menuCamGo->GetUUID();
                        ENGINE_DEBUG("SanctuaryStation: Bound StartMenu orbit camera '{}' (UUID={})",
                            menuCamGo->GetName(), m_MenuCameraUUID);
                        break;
                    }
                }
            }
            if (menuCamGo) {
                if (auto* camTransform = menuCamGo->GetTransform()) {
                    camTransform->position = orbitFocal;
                }
                if (auto* camComp = menuCamGo->GetComponent<Engine::CameraComponent>()) {
                    camComp->Yaw = orbitYaw;
                    camComp->ApplySettings();
                    camComp->ForceSyncFromTransform(menuCamGo->GetTransform());
                }
            }
            auto& activeCam = scene.GetCamera();
            activeCam.SetYawDegrees(orbitYaw);
            activeCam.SetFocalPoint(orbitFocal);

            m_MenuOverlayStack.Update(scene);
            m_TitleOverlay.UpdateControlPrompts();
        }
        return;
    }
    if (Kind == SanctuaryStationKind::TitleOverlay) {
        EnsureTitleOpened();
        return;
    }

    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* player = scene ? SceneContext::GetPlayer(*scene) : nullptr;
    if (!go || !scene || !player) {
        if (m_PlayerInRange) {
            m_PlayerInRange = false;
            ENGINE_DEBUG("SanctuaryStation: Player left range of kind={} (missing scene/player)", static_cast<int>(Kind));
        }
        return;
    }

    const glm::vec3 playerPos3 = player->GetTransform()->GetWorldPosition();
    const auto nearest = Sandbox::PlayerInteractionSensor::FindNearest(
        *scene, glm::vec2(playerPos3.x, playerPos3.z), player);
    const bool inRangeNow = (nearest.Station == this);
    if (inRangeNow != m_PlayerInRange) {
        m_PlayerInRange = inRangeNow;
        ENGINE_DEBUG("SanctuaryStation: Player {} range of station kind={}",
            m_PlayerInRange ? "entered" : "exited", static_cast<int>(Kind));
    }

    if (m_PlayerInRange && Engine::Input::IsActionJustPressed("Interact")) {
        Interact();
    }
}

void SanctuaryStationComponent::OnDestroy() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (Kind == SanctuaryStationKind::StartMenu) {
        m_MenuOverlayStack.Clear(scene);
        m_TitleBuilt = false;
        Engine::Input::SetGameplayInputBlocked(false);
        ENGINE_DEBUG("SanctuaryStation::OnDestroy: Cleared StartMenu stack and unblocked gameplay input");
        return;
    }
    if (scene) {
        SceneContext::UnregisterStation(*scene, this);
    }
    m_TitleOverlay.Close(scene);
    m_TitleBuilt = false;
    ENGINE_DEBUG("SanctuaryStation::OnDestroy: Destroyed station kind={}", static_cast<int>(Kind));
}

void SanctuaryStationComponent::EnsureBehavior() {
    if (m_Behavior && m_BuiltKind == Kind) {
        return;
    }
    m_BuiltKind = Kind;
    switch (Kind) {
    case SanctuaryStationKind::WeaponRack:
        m_Behavior = std::make_unique<Sandbox::WeaponRackBehavior>();
        break;
    case SanctuaryStationKind::RunePedestal:
        m_Behavior = std::make_unique<Sandbox::RunePedestalBehavior>();
        break;
    case SanctuaryStationKind::RootAltar:
        m_Behavior = std::make_unique<Sandbox::RootAltarBehavior>(&ActiveRootId);
        break;
    case SanctuaryStationKind::UmbralGate:
        m_Behavior = std::make_unique<Sandbox::UmbralGateBehavior>();
        break;
    case SanctuaryStationKind::TitleOverlay:
    case SanctuaryStationKind::StartMenu:
        m_Behavior.reset();
        break;
    }
    ENGINE_DEBUG("SanctuaryStation: Built behavior for kind={}", static_cast<int>(Kind));
}

void SanctuaryStationComponent::EnsureTitleOpened() {
    if (m_TitleBuilt) {
        return;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_WARN("SanctuaryStation::EnsureTitleOpened: Missing scene for kind={}", static_cast<int>(Kind));
        return;
    }
    m_TitleBuilt = true;
    if (Kind == SanctuaryStationKind::StartMenu) {
        m_TitleOverlay.OwnerStack = &m_MenuOverlayStack;
        m_TitleOverlay.OnContinueRequested = []() {
            ENGINE_INFO("SanctuaryStation: StartMenu Continue requested");
            Engine::Input::SetGameplayInputBlocked(false);
            RunSessionManager::Get().ContinueGame();
        };
        m_TitleOverlay.OnQuitRequested = OnQuitRequested ? OnQuitRequested : []() {
            ENGINE_INFO("SanctuaryStation: StartMenu Quit requested");
            RunSessionManager::Get().SaveAndExitToDesktop(nullptr, false);
        };
        Engine::Input::SetGameplayInputBlocked(true);
        m_MenuOverlayStack.Push(&m_TitleOverlay, *scene, /*cancellable=*/false);
        ENGINE_INFO("SanctuaryStation: Opened StartMenu overlay stack");
    } else {
        m_TitleOverlay.OnQuitRequested = OnQuitRequested;
        m_TitleOverlay.Open(*scene);
        ENGINE_INFO("SanctuaryStation: Opened TitleOverlay");
    }
}

} // namespace Sandbox
