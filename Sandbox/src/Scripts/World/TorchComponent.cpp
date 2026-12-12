#include "Scripts/World/TorchComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Combat/StatusEffectsComponent.h"

#include <Engine/Audio/AudioClip.h>
#include <Engine/Audio/AudioManager.h>
#include <Engine/Audio/MusicDirector.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Core/Time.h>
#include <Engine/Particles/ParticleSystem.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/Components/PostProcessComponent.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

TorchComponent* TorchComponent::FindOnEntityOrChildren(Engine::GameObject* entity) noexcept {
    if (!entity || entity->IsPendingDestroy()) {
        return nullptr;
    }
    if (auto* direct = entity->GetComponent<TorchComponent>()) {
        return direct;
    }
    if (auto* transform = entity->GetTransform()) {
        for (Engine::Transform* child = transform->GetFirstChild(); child != nullptr; child = child->GetNextSibling()) {
            if (child->GetGameObject() && !child->GetGameObject()->IsPendingDestroy()) {
                if (auto* torch = child->GetGameObject()->GetComponent<TorchComponent>()) {
                    return torch;
                }
            }
        }
    }
    return nullptr;
}

void TorchComponent::Awake() {
    ENGINE_TRACE_FUNC();
    Engine::Input::BindActionIfUnbound("StokeTorch", {
        .PrimaryKey = SDL_SCANCODE_F,
        .SecondaryKey = SDL_SCANCODE_UNKNOWN,
        .MouseButton = 0,
        .PadButton = SDL_GAMEPAD_BUTTON_NORTH,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_INVALID
    });
    ENGINE_DEBUG("TorchComponent::Awake: Bound StokeTorch action (fuel={:.1f}/{:.1f})", Fuel, MaxFuel);
}

bool TorchComponent::StokeTorch() {
    ENGINE_TRACE_FUNC();
    auto* player = ResolvePlayer();
    auto* stats = player ? player->GetComponent<PlayerStatsComponent>() : nullptr;
    if (!stats || stats->Wood < StokeWoodCost) {
        ENGINE_DEBUG("TorchComponent::StokeTorch denied (hasStats={}, wood={}, cost={})",
                     stats != nullptr, stats ? stats->Wood : 0, StokeWoodCost);
        return false;
    }

    const bool wasExtinguished = (Fuel <= 0.0f);
    stats->Wood -= StokeWoodCost;
    Fuel = std::min(MaxFuel, Fuel + StokeFuelRestore);
    m_FlarePulse = 1.0f;
    if (wasExtinguished && Fuel > 0.0f) {
        ENGINE_INFO("TorchComponent: Torch RELIT by stoking (spent {} wood, remaining={}, fuel={:.1f}/{:.1f})",
                    StokeWoodCost, stats->Wood, Fuel, MaxFuel);
    } else {
        ENGINE_INFO("TorchComponent: Stoked torch (spent {} wood, remaining={}, fuel={:.1f}/{:.1f})",
                    StokeWoodCost, stats->Wood, Fuel, MaxFuel);
    }

    if (auto* go = GetGameObject()) {
        if (auto* scene = go->GetScene()) {
            const glm::vec3 pos = go->GetTransform()->GetWorldPosition();
            scene->IgniteAtXZ({ pos.x, pos.z }, StokeIgniteRadius);
            if (stats->SolarFlareBlindSec > 0.0f) {
                const float blindRSq = m_CurrentRadius * m_CurrentRadius;
                for (Engine::GameObject* enemy : scene->GetActiveEntitiesWithTag(Engine::EntityTag::Enemy)) {
                    if (!enemy || enemy->IsPendingDestroy()) continue;
                    const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
                    const float dx = ePos.x - pos.x;
                    const float dz = ePos.z - pos.z;
                    if ((dx * dx + dz * dz) <= blindRSq) {
                        if (auto* eStatus = enemy->GetComponent<StatusEffectsComponent>()) {
                            eStatus->ApplyBlind(stats->SolarFlareBlindSec);
                        }
                    }
                }
            }
        }
        if (auto* ps = (player ? player->GetComponent<Engine::ParticleSystem>() : nullptr)) {
            Engine::ParticleProps flare;
            flare.position = go->GetTransform()->GetWorldPosition() + glm::vec3(0.0f, 0.6f, 0.0f);
            flare.colorBegin = { 1.0f, 0.78f, 0.30f, 1.0f };
            flare.colorEnd = { 1.0f, 0.35f, 0.08f, 0.0f };
            flare.sizeBegin = 0.22f;
            flare.sizeEnd = 0.05f;
            flare.lifeTime = 0.45f;
            flare.velocity = { 0.0f, 2.8f, 0.0f };
            flare.velocityVariation = { 2.4f, 1.4f, 2.4f };
            ps->EmitBurst(flare, 12u);
        }
        std::shared_ptr<Engine::AudioClip> stokeClip = StokeClip;
        if (!stokeClip) {
            stokeClip = Sandbox::GetCachedAudioClip("assets/audio/sfx_torch_stoke.wav");
        }
        if (stokeClip && Engine::AudioManager::IsInitialized()) {
            Engine::SoundPlayParams params;
            params.Bus = Engine::AudioBus::SFX;
            params.PitchMin = 0.96f;
            params.PitchMax = 1.06f;
            params.SpatializedXZ = true;
            params.WorldPos = go->GetTransform()->GetWorldPosition();
            Engine::AudioManager::PlayOneShot(stokeClip, params);
        }
    }
    return true;
}

void TorchComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }

    if (Engine::Input::IsActionJustPressed("StokeTorch")) {
        ENGINE_DEBUG("TorchComponent: StokeTorch input triggered");
        StokeTorch();
    }

    const float prevFuel = Fuel;
    const bool prevFrenzy = IsAshFrenzy();
    const float burnMult = std::max(0.0f, std::isfinite(BurnRateMultiplier) ? BurnRateMultiplier : 1.0f);
    float passiveRegen = 0.0f;
    if (auto* p = ResolvePlayer()) {
        if (auto* pStats = p->GetComponent<PlayerStatsComponent>(); pStats && pStats->BeaconRegenRate > 0.0f) {
            passiveRegen = pStats->BeaconRegenRate;
        }
    }
    Fuel = std::clamp(Fuel + (passiveRegen - BaseBurnRate * burnMult) * deltaTime, 0.0f, MaxFuel);

    if (prevFuel > 0.0f && Fuel <= 0.0f) {
        ENGINE_WARN("TorchComponent: Torch EXTINGUISHED — Darkness Dread active (dreadRadius={:.2f})", DreadRadius);
    } else if (prevFuel <= 0.0f && Fuel > 0.0f) {
        ENGINE_INFO("TorchComponent: Torch relit (fuel={:.1f}/{:.1f})", Fuel, MaxFuel);
    }
    const bool nowFrenzy = IsAshFrenzy();
    if (nowFrenzy != prevFrenzy) {
        if (nowFrenzy) {
            ENGINE_INFO("TorchComponent: Entered Ash Frenzy (fuel={:.1f}/{:.1f}, speedBonus=+{:.0f}%)",
                        Fuel, MaxFuel, AshFrenzySpeedBonus * 100.0f);
        } else {
            ENGINE_INFO("TorchComponent: Exited Ash Frenzy (fuel={:.1f}/{:.1f})", Fuel, MaxFuel);
        }
    }

    if (m_FlarePulse > 0.0f) {
        m_FlarePulse = std::max(0.0f, m_FlarePulse - deltaTime * 2.2f);
    }

    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* player = ResolvePlayer();
    if (!go || !scene) {
        return;
    }

    // 1. Update dynamic PointLightComponent radius & intensity
    const float fuel01 = GetFuel01();
    if (Fuel <= 0.0f) {
        m_CurrentRadius = DreadRadius;
    } else {
        m_CurrentRadius = MinRadius + (MaxRadius - MinRadius) * fuel01 + m_FlarePulse * 2.0f;
    }

    if (auto* light = ResolveTorchLight(player)) {
        if (Fuel <= 0.0f) {
            light->Radius = DreadRadius;
            light->Intensity = DreadIntensity;
        } else {
            light->Radius = m_CurrentRadius;
            light->Intensity = MinIntensity + (MaxIntensity - MinIntensity) * fuel01 + m_FlarePulse * 0.85f;
        }
    }

    // 2. Searing Rim ([0.75 * R, 1.05 * R]) & nearby enemy count
    const glm::vec3 torchPos = go->GetTransform()->GetWorldPosition();
    if (Fuel > 0.0f && player) {
        if (auto* pc = player->GetComponent<PlayerController>(); pc && pc->IsDodging()) {
            scene->IgniteAtXZ({ torchPos.x, torchPos.z }, DashIgniteRadius);
        }
    }
    const uint32_t nearbyEnemies = UpdateSearingRim(*scene, torchPos, deltaTime);

    // 3. Ash Frenzy (0 < Fuel <= 20%)
    const bool frenzy = IsAshFrenzy();
    if (player) {
        if (auto* stats = player->GetComponent<PlayerStatsComponent>()) {
            const float frenzyMult = frenzy ? (1.0f + AshFrenzySpeedBonus) : 1.0f;
            stats->MoveSpeed.SetTransientMultiplier(frenzyMult);
            stats->AttackSpeed.SetTransientMultiplier(frenzyMult);
        }
    }
    UpdateAshFrenzyVignette(*scene, frenzy, deltaTime);
    const uint32_t musicEnemies = frenzy ? std::max(nearbyEnemies, 6u) : nearbyEnemies;
    Engine::MusicDirector::UpdateCombatState(fuel01, musicEnemies, Engine::Time::GetUnscaledDeltaTime() > 0.0f ? Engine::Time::GetUnscaledDeltaTime() : deltaTime);

    // 4. Darkness Dread (Fuel <= 0%)
    if (Fuel <= 0.0f && player) {
        if (!IsShelteredBySafeLifeline(*scene, player)) {
            const float dreadDmg = DreadDamagePerSec * deltaTime;
            ApplyPlayerOrTargetDamage(player, GetGameObject(), dreadDmg, true);
        }
    }
}

void TorchComponent::OnDestroy() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (auto* player = ResolvePlayer()) {
        if (auto* stats = player->GetComponent<PlayerStatsComponent>()) {
            stats->MoveSpeed.SetTransientMultiplier(1.0f);
            stats->AttackSpeed.SetTransientMultiplier(1.0f);
        }
    }
    if (scene && m_SavedBaselineVignette) {
        UpdateAshFrenzyVignette(*scene, false, 0.0f);
    }
    ENGINE_DEBUG("TorchComponent: OnDestroy cleaned up transient multipliers and vignette");
}

Engine::GameObject* TorchComponent::ResolvePlayer() const noexcept {
    auto* go = GetGameObject();
    if (!go) {
        return nullptr;
    }
    if (go->GetTag() == Engine::EntityTag::Player) {
        return go;
    }
    if (auto* parent = go->GetTransform()->GetParent()) {
        return parent->GetGameObject();
    }
    return nullptr;
}

Engine::PointLightComponent* TorchComponent::ResolveTorchLight(Engine::GameObject* player) const noexcept {
    if (auto* go = GetGameObject()) {
        if (auto* selfLight = go->GetComponent<Engine::PointLightComponent>()) {
            return selfLight;
        }
    }
    if (player) {
        return player->GetComponent<Engine::PointLightComponent>();
    }
    return nullptr;
}

uint32_t TorchComponent::UpdateSearingRim(Engine::Scene& scene, const glm::vec3& torchPos, float deltaTime) {
    m_SearingTimer += deltaTime;
    if (m_SearingTimer < SearingTickInterval) {
        return m_LastNearbyEnemyCount;
    }
    const float tickDt = m_SearingTimer;
    m_SearingTimer = 0.0f;

    const float rMin = m_CurrentRadius * 0.75f;
    const float rMax = m_CurrentRadius * 1.05f;
    const float rMinSq = rMin * rMin;
    const float rMaxSq = rMax * rMax;
    const float nearbyRadiusSq = (m_CurrentRadius + 3.0f) * (m_CurrentRadius + 3.0f);

    uint32_t nearbyCount = 0;
    const auto enemies = scene.GetActiveEntitiesWithTag(Engine::EntityTag::Enemy);
    for (Engine::GameObject* enemy : enemies) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        const glm::vec3 ePos = enemy->GetTransform()->GetWorldPosition();
        const float dx = ePos.x - torchPos.x;
        const float dz = ePos.z - torchPos.z;
        const float distSq = dx * dx + dz * dz;
        if (distSq <= nearbyRadiusSq) {
            ++nearbyCount;
        }

        if (Fuel <= 0.0f || distSq < rMinSq || distSq > rMaxSq) {
            continue;
        }

        if (auto* health = enemy->GetComponent<HealthComponent>()) {
            const float vuln = std::max(0.0f, health->LightVulnerability);
            DamageEvent evt;
            evt.Amount = AuraDamage * tickDt * vuln;
            evt.Source = ResolvePlayer();
            evt.IsFire = true;
            evt.IsRadiant = true;
            evt.BypassInvuln = true;
            CombatDamage::Apply(enemy, evt);
        }

        if (auto* ps = enemy->GetComponent<Engine::ParticleSystem>()) {
            Engine::ParticleProps ember;
            ember.position = ePos + glm::vec3(0.0f, 0.45f, 0.0f);
            ember.colorBegin = { 1.0f, 0.65f, 0.22f, 0.95f };
            ember.colorEnd = { 0.95f, 0.20f, 0.05f, 0.0f };
            ember.sizeBegin = 0.10f;
            ember.sizeEnd = 0.03f;
            ember.lifeTime = 0.35f;
            ember.velocity = { 0.0f, 1.8f, 0.0f };
            ember.velocityVariation = { 0.8f, 0.6f, 0.8f };
            ps->EmitBurst(ember, 3u);
        }
    }
    m_LastNearbyEnemyCount = nearbyCount;
    return nearbyCount;
}

void TorchComponent::UpdateAshFrenzyVignette(Engine::Scene& scene, bool frenzyActive, float deltaTime) {
    Engine::PostProcessComponent* pp = SceneContext::GetPostProcess<Engine::PostProcessComponent>(scene);
    if (!pp) {
        return;
    }

    if (frenzyActive) {
        if (!m_SavedBaselineVignette) {
            m_BaselineVignetteEnabled = pp->VignetteEnabled;
            m_BaselineVignetteColor = pp->VignetteColor;
            m_BaselineVignetteIntensity = pp->VignetteIntensity;
            m_SavedBaselineVignette = true;
            ENGINE_DEBUG("TorchComponent: Activated Ash Frenzy vignette");
        }
        m_FrenzyPulseTime += deltaTime * 6.0f;
        const float pulse = 0.5f + 0.5f * std::sin(m_FrenzyPulseTime);
        pp->VignetteEnabled = true;
        pp->VignetteColor = { 0.55f, 0.06f, 0.08f };
        pp->VignetteIntensity = std::clamp(m_BaselineVignetteIntensity + 0.14f + 0.12f * pulse, 0.0f, 1.0f);
    } else if (m_SavedBaselineVignette) {
        pp->VignetteEnabled = m_BaselineVignetteEnabled;
        pp->VignetteColor = m_BaselineVignetteColor;
        pp->VignetteIntensity = m_BaselineVignetteIntensity;
        m_SavedBaselineVignette = false;
        m_FrenzyPulseTime = 0.0f;
        ENGINE_DEBUG("TorchComponent: Restored baseline vignette");
    }
}

bool TorchComponent::IsShelteredBySafeLifeline(Engine::Scene& scene, Engine::GameObject* player) const noexcept {
    const glm::vec3 pPos = player->GetTransform()->GetWorldPosition();
    for (Engine::GameObject* go : scene.GetPointLightEntities()) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy() || go == player || go == GetGameObject()) {
            continue;
        }
        auto* light = go->GetComponent<Engine::PointLightComponent>();
        if (!light || !light->IsEnabled() || light->Semantic != Engine::LightSemantic::SafeLifeline || light->Intensity <= 0.3f) {
            continue;
        }
        const glm::vec3 lPos = go->GetTransform()->GetWorldPosition();
        const float dx = pPos.x - lPos.x;
        const float dz = pPos.z - lPos.z;
        if ((dx * dx + dz * dz) <= (light->Radius * light->Radius)) {
            return true;
        }
    }
    return false;
}

float TorchComponent::GetFuel01() const noexcept {
    return (MaxFuel > 1e-4f) ? std::clamp(Fuel / MaxFuel, 0.0f, 1.0f) : 0.0f;
}

bool TorchComponent::IsAshFrenzy() const noexcept {
    return Fuel > 0.0f && GetFuel01() <= AshFrenzyThreshold;
}

bool TorchComponent::IsDarknessDread() const noexcept {
    return Fuel <= 0.0f;
}

float TorchComponent::GetCurrentRadius() const noexcept {
    return m_CurrentRadius;
}

} // namespace Sandbox
