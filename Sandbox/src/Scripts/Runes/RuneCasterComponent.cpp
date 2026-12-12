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
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void RuneCasterComponent::Awake() {
    ENGINE_TRACE_FUNC();
    Engine::Input::BindActionIfUnbound("CastRune", {
        .PrimaryKey = SDL_SCANCODE_Q,
        .SecondaryKey = SDL_SCANCODE_UNKNOWN,
        .MouseButton = SDL_BUTTON_RIGHT,
        .PadButton = SDL_GAMEPAD_BUTTON_INVALID,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER
    });

    if (!EquipRune(m_EquippedRune.Id.empty() ? "rune_ignite" : m_EquippedRune.Id)) {
        ENGINE_WARN("RuneCaster::Awake: Failed to equip initial rune '{}'", m_EquippedRune.Id);
    }
}

bool RuneCasterComponent::EquipRune(const std::string& runeId) {
    ENGINE_TRACE_FUNC();
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Runes().Find(runeId)) {
            m_EquippedRune = *def;
            ENGINE_INFO("RuneCaster: Equipped rune '{}' (fuelCost={:.1f}, cooldown={:.2f}s)",
                m_EquippedRune.Id, m_EquippedRune.FuelCost, m_EquippedRune.CooldownSec);
            return true;
        }
    }
    if (Sandbox::RuneRegistry::TryGetFallbackDefinition(runeId, m_EquippedRune)) {
        ENGINE_WARN("RuneCaster: Equipped fallback rune '{}' (GameplayData unavailable or entry missing)", runeId);
        return true;
    }
    ENGINE_ERROR("RuneCaster::EquipRune: Unknown runeId '{}'", runeId);
    return false;
}

const Engine::RuneDefinition& RuneCasterComponent::GetEquippedRune() const noexcept {
    return m_EquippedRune;
}

float RuneCasterComponent::GetCooldownRemaining() const noexcept {
    return m_CooldownTimer;
}

bool RuneCasterComponent::TryCastRune() {
    ENGINE_TRACE_FUNC();
    if (m_CooldownTimer > 0.0f) {
        ENGINE_DEBUG("RuneCaster: Cast '{}' rejected on cooldown ({:.2f}s remaining)",
            m_EquippedRune.Id, m_CooldownTimer);
        return false;
    }
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* torch = ResolveTorch();
    if (!go || !scene || !torch) {
        ENGINE_WARN("RuneCaster::TryCastRune: Missing dependency (go={}, scene={}, torch={})",
            go != nullptr, scene != nullptr, torch != nullptr);
        return false;
    }
    if (torch->Fuel < m_EquippedRune.FuelCost) {
        ENGINE_DEBUG("RuneCaster: Cast '{}' rejected due to insufficient fuel ({:.1f}/{:.1f})",
            m_EquippedRune.Id, torch->Fuel, m_EquippedRune.FuelCost);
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
        ENGINE_INFO("RuneCaster: Cast rune '{}' at ({:.2f}, {:.2f}, {:.2f}) (fuelRemaining={:.1f}, cooldown={:.2f}s)",
            m_EquippedRune.Id, origin.x, origin.y, origin.z, torch->Fuel, m_CooldownTimer);
    } else {
        ENGINE_ERROR("RuneCaster::TryCastRune: No strategy registered for rune '{}'", m_EquippedRune.Id);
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
        if (m_CooldownTimer == 0.0f) {
            ENGINE_DEBUG("RuneCaster: Rune '{}' cooldown finished", m_EquippedRune.Id);
        }
    }
    if (!Engine::Input::IsGameplayInputBlocked() && Engine::Input::IsActionJustPressed("CastRune")) {
        TryCastRune();
    }
}

TorchComponent* RuneCasterComponent::ResolveTorch() const noexcept {
    return TorchComponent::FindOnEntityOrChildren(GetGameObject());
}

} // namespace Sandbox
