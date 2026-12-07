#include "Scripts/Runes/RuneCasterComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Runes/IRuneStrategy.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Runes/RuneRegistry.h"
#include "Scripts/World/TorchComponent.h"

#include <Engine/Core/Input/Input.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void RuneCasterComponent::Awake() {
    Engine::Input::BindActionIfUnbound("CastRune", {
        .PrimaryKey = SDL_SCANCODE_Q,
        .SecondaryKey = SDL_SCANCODE_UNKNOWN,
        .MouseButton = SDL_BUTTON_RIGHT,
        .PadButton = SDL_GAMEPAD_BUTTON_INVALID,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER
    });

    EquipRune(m_EquippedRune.Id.empty() ? "rune_ignite" : m_EquippedRune.Id);
}

bool RuneCasterComponent::EquipRune(const std::string& runeId) {
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Runes().Find(runeId)) {
            m_EquippedRune = *def;
            return true;
        }
    }
    return Sandbox::RuneRegistry::TryGetFallbackDefinition(runeId, m_EquippedRune);
}

const Engine::RuneDefinition& RuneCasterComponent::GetEquippedRune() const noexcept {
    return m_EquippedRune;
}

float RuneCasterComponent::GetCooldownRemaining() const noexcept {
    return m_CooldownTimer;
}

bool RuneCasterComponent::TryCastRune() {
    if (m_CooldownTimer > 0.0f) {
        return false;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* torch = ResolveTorch();
    if (!go || !scene || !torch) {
        return false;
    }
    if (torch->Fuel < m_EquippedRune.FuelCost) {
        return false;
    }

    float cooldownMult = 1.0f;
    if (auto* pStats = go->GetComponent<PlayerStatsComponent>()) {
        if (std::isfinite(pStats->RuneCooldownMultiplier) && pStats->RuneCooldownMultiplier > 0.0f) {
            cooldownMult = pStats->RuneCooldownMultiplier;
        }
    }
    torch->Fuel = std::max(0.0f, torch->Fuel - m_EquippedRune.FuelCost);
    m_CooldownTimer = m_EquippedRune.CooldownSec * cooldownMult;

    const glm::vec3 origin = go->GetTransform()->GetWorldPosition();
    if (const auto* strategy = Sandbox::RuneRegistry::FindStrategy(m_EquippedRune.Id)) {
        const Sandbox::RuneCastContext ctx{ *scene, *go, m_EquippedRune, origin };
        strategy->Cast(ctx);
    }
    Engine::SoundPlayParams runeParams;
    runeParams.Bus = Engine::AudioBus::SFX;
    runeParams.Volume = 0.95f;
    runeParams.SpatializedXZ = true;
    runeParams.WorldPos = origin;
    Sandbox::PlaySfxCue("assets/audio/sfx_rune_cast.wav", runeParams);
    return true;
}

void RuneCasterComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    if (m_CooldownTimer > 0.0f) {
        m_CooldownTimer = std::max(0.0f, m_CooldownTimer - deltaTime);
    }
    if (!Engine::Input::IsGameplayInputBlocked() && Engine::Input::IsActionJustPressed("CastRune")) {
        TryCastRune();
    }
}

TorchComponent* RuneCasterComponent::ResolveTorch() const noexcept {
    return TorchComponent::FindOnEntityOrChildren(GetGameObject());
}

} // namespace Sandbox
