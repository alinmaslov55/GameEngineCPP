#include "Scripts/Sanctuary/SanctuaryStationComponent.h"

#include "Scripts/Sanctuary/PlayerInteractionSensor.h"
#include "Scripts/Sanctuary/RootAltarBehavior.h"
#include "Scripts/Sanctuary/RunePedestalBehavior.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Sanctuary/UmbralGateBehavior.h"
#include "Scripts/Sanctuary/WeaponRackBehavior.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

namespace Sandbox {

void SanctuaryStationComponent::Awake() {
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
}

void SanctuaryStationComponent::OnEnable() {
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::RegisterStation(*go->GetScene(), this);
    }
}

void SanctuaryStationComponent::OnDisable() {
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::UnregisterStation(*go->GetScene(), this);
    }
}

void SanctuaryStationComponent::Start() {
    if (auto* go = GetGameObject(); go && go->GetScene()) {
        SceneContext::RegisterStation(*go->GetScene(), this);
    }
    if (Kind == SanctuaryStationKind::TitleOverlay) {
        EnsureTitleOpened();
    } else {
        EnsureBehavior();
    }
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
    if (Kind == SanctuaryStationKind::TitleOverlay) {
        return false;
    }
    EnsureBehavior();
    return m_Behavior ? m_Behavior->CanInteract(scene, player) : false;
}

void SanctuaryStationComponent::DismissTitle() {
    m_TitleOverlay.Dismiss();
}

void SanctuaryStationComponent::ToggleSettings() {
    m_TitleOverlay.ToggleSettings();
}

void SanctuaryStationComponent::ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync) {
    m_TitleOverlay.ApplySettings(masterVol, sfxVol, musicVol, fullscreen, vsync);
}

bool SanctuaryStationComponent::Interact() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* player = scene ? SceneContext::GetPlayer(*scene) : nullptr;
    if (!scene || !player || Kind == SanctuaryStationKind::TitleOverlay) {
        return false;
    }
    EnsureBehavior();
    return m_Behavior ? m_Behavior->Interact(*scene, *player) : false;
}

void SanctuaryStationComponent::Update(float /*deltaTime*/) {
    if (Kind == SanctuaryStationKind::TitleOverlay) {
        EnsureTitleOpened();
        return;
    }

    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* player = scene ? SceneContext::GetPlayer(*scene) : nullptr;
    if (!go || !scene || !player) {
        m_PlayerInRange = false;
        return;
    }

    const glm::vec3 playerPos3 = player->GetTransform()->GetWorldPosition();
    const auto nearest = Sandbox::PlayerInteractionSensor::FindNearest(
        *scene, glm::vec2(playerPos3.x, playerPos3.z), player);
    m_PlayerInRange = (nearest.Station == this);

    if (m_PlayerInRange && Engine::Input::IsActionJustPressed("Interact")) {
        Interact();
    }
}

void SanctuaryStationComponent::OnDestroy() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (scene) {
        SceneContext::UnregisterStation(*scene, this);
    }
    m_TitleOverlay.Close(scene);
    m_TitleBuilt = false;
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
        m_Behavior.reset();
        break;
    }
}

void SanctuaryStationComponent::EnsureTitleOpened() {
    if (m_TitleBuilt) {
        return;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return;
    }
    m_TitleBuilt = true;
    m_TitleOverlay.OnQuitRequested = OnQuitRequested;
    m_TitleOverlay.Open(*scene);
}

} // namespace Sandbox
