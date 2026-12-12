#include "Scripts/Weapons/WeaponController.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Weapons/IWeaponBehavior.h"
#include "Scripts/Combat/KineticBowlingComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Weapons/WeaponArchetypeRegistry.h"

#include <Engine/Audio/AudioSource.h>
#include <Engine/Core/Input/Input.h>
#include <Engine/Core/Time.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Physics/PhysicsQueries.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void WeaponController::Awake() {
    ENGINE_TRACE_FUNC();
    Engine::Input::BindActionIfUnbound("Attack", {
        .PrimaryKey = SDL_SCANCODE_J,
        .SecondaryKey = SDL_SCANCODE_RETURN,
        .MouseButton = SDL_BUTTON_LEFT,
        .PadButton = SDL_GAMEPAD_BUTTON_WEST,
        .PadTriggerAxis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER
    });
    ENGINE_DEBUG("WeaponController::Awake: Bound Attack input (InitialWeaponId='{}')", InitialWeaponId);
    if (m_Weapon.Id.empty()) {
        EquipWeapon(InitialWeaponId);
    }
}

bool WeaponController::EquipWeapon(std::string_view weaponId) {
    ENGINE_TRACE_FUNC();
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::FindWeapon(weaponId)) {
            m_Weapon = *def;
            InitialWeaponId = m_Weapon.Id;
            m_Behavior = &WeaponArchetypeRegistry::Resolve(m_Weapon.WeaponType);
            m_FrenzyStacks = 0;
            ENGINE_INFO("WeaponController: Equipped '{}' (type='{}', dmg={:.1f}, arc={:.1f}deg, reach={:.2f}, rate={:.2f})",
                        m_Weapon.Id, m_Weapon.WeaponType, m_Weapon.Damage,
                        m_Weapon.SwingArcDeg, m_Weapon.Reach, m_Weapon.AttackRate);
            return true;
        }
    }
    // Fallback defaults matching weapons.json weapon_maul_t1 if registry isn't loaded
    m_Weapon = Engine::WeaponDefinition{};
    m_Weapon.Id = std::string(weaponId);
    InitialWeaponId = m_Weapon.Id;
    m_Weapon.WeaponType = "Maul";
    m_Weapon.Tier = 1;
    m_Weapon.Name = "Rough Iron Maul";
    m_Weapon.Damage = 35.0f;
    m_Weapon.SwingArcDeg = 130.0f;
    m_Weapon.Reach = 2.2f;
    m_Weapon.KnockbackImpulse = 22.0f;
    m_Weapon.AttackRate = 0.9f;
    m_Behavior = &WeaponArchetypeRegistry::Resolve(m_Weapon.WeaponType);
    ENGINE_WARN("WeaponController::EquipWeapon: Could not resolve '{}' from GameplayData (initialized={}); using Rough Iron Maul fallback",
                weaponId, Engine::GameplayData::IsInitialized());
    return false;
}

const Engine::WeaponDefinition& WeaponController::GetEquippedWeapon() const noexcept {
    return m_Weapon;
}

WeaponController::SwingPhase WeaponController::GetSwingPhase() const noexcept {
    return m_Phase;
}

bool WeaponController::IsAttackBuffered() const noexcept {
    return m_AttackBuffered;
}

uint32_t WeaponController::GetLastHitCount() const noexcept {
    return m_LastHitCount;
}

int WeaponController::GetFrenzyStacks() const noexcept {
    return m_FrenzyStacks;
}

float WeaponController::GetMovementSpeedMultiplier() const noexcept {
    if (m_Phase == SwingPhase::Windup || m_Phase == SwingPhase::ActiveCleave) {
        const auto& cfg = (m_Behavior ? *m_Behavior : WeaponArchetypeRegistry::Resolve(m_Weapon.WeaponType)).GetConfig();
        return cfg.WindupMoveSpeedMultiplier;
    }
    return 1.0f;
}

bool WeaponController::IsFacingLocked() const noexcept {
    return m_Phase == SwingPhase::Windup || m_Phase == SwingPhase::ActiveCleave;
}

void WeaponController::AddSwingArcBonus(float extraDeg) noexcept {
    if (std::isfinite(extraDeg) && extraDeg > 0.0f) {
        m_Weapon.SwingArcDeg = std::min(360.0f, m_Weapon.SwingArcDeg + extraDeg);
        ENGINE_DEBUG("WeaponController: Added swing arc bonus +{:.1f}deg (newArc={:.1f}deg)",
                     extraDeg, m_Weapon.SwingArcDeg);
    } else {
        ENGINE_WARN("WeaponController::AddSwingArcBonus ignored non-positive/invalid extraDeg={}", extraDeg);
    }
}

void WeaponController::SetAimOverrideXZ(const glm::vec2& aimXZ) noexcept {
    m_HasAimOverride = true;
    m_AimOverrideXZ = aimXZ;
}

void WeaponController::ClearAimOverrideXZ() noexcept {
    m_HasAimOverride = false;
}

bool WeaponController::RequestAttack() {
    ENGINE_TRACE_FUNC();
    if (auto* go = GetGameObject()) {
        if (auto* pc = go->GetComponent<PlayerController>(); pc && pc->IsDodging()) {
            m_AttackBuffered = true;
            ENGINE_DEBUG("WeaponController::RequestAttack buffered during dodge");
            return false;
        }
    }
    if (m_Phase == SwingPhase::Idle) {
        ENGINE_DEBUG("WeaponController::RequestAttack starting swing");
        StartSwing();
        return true;
    }
    m_AttackBuffered = true;
    ENGINE_DEBUG("WeaponController::RequestAttack buffered during swing phase {}", static_cast<int>(m_Phase));
    return false;
}

bool WeaponController::CancelForDodge() noexcept {
    ENGINE_TRACE_FUNC();
    if (m_Phase == SwingPhase::Recovery || m_Phase == SwingPhase::Windup) {
        ENGINE_DEBUG("WeaponController: Swing cancelled for dodge (was phase {})", static_cast<int>(m_Phase));
        m_Phase = SwingPhase::Idle;
        m_PhaseTimer = 0.0f;
        m_AttackBuffered = false;
        m_HasCommittedSwingAim = false;
        return true;
    }
    return false;
}

void WeaponController::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }

    if (!Engine::Input::IsGameplayInputBlocked() && Engine::Input::IsActionJustPressed("Attack")) {
        RequestAttack();
    }

    if (m_FrenzyDecayTimer > 0.0f) {
        m_FrenzyDecayTimer = std::max(0.0f, m_FrenzyDecayTimer - deltaTime);
        if (m_FrenzyDecayTimer <= 0.0f) {
            if (m_FrenzyStacks > 0) {
                ENGINE_DEBUG("WeaponController: Frenzy stacks decayed to 0 (was {})", m_FrenzyStacks);
            }
            m_FrenzyStacks = 0;
        }
    }

    if (m_Phase == SwingPhase::Idle) {
        if (m_AttackBuffered) {
            auto* go = GetGameObject();
            auto* pc = go ? go->GetComponent<PlayerController>() : nullptr;
            if (!pc || !pc->IsDodging()) {
                m_AttackBuffered = false;
                ENGINE_DEBUG("WeaponController: Executing buffered attack from Idle");
                StartSwing();
            }
        }
        return;
    }

    m_PhaseTimer -= deltaTime;
    if (m_Phase == SwingPhase::Windup && m_PhaseTimer <= 0.0f) {
        m_Phase = SwingPhase::ActiveCleave;
        ENGINE_DEBUG("WeaponController: Swing phase Windup -> ActiveCleave");
        ExecuteActiveCleave();
        m_Phase = SwingPhase::Recovery;
        m_PhaseTimer = m_RecoveryDuration;
        ENGINE_DEBUG("WeaponController: Swing phase ActiveCleave -> Recovery ({:.3f}s)", m_RecoveryDuration);
    } else if (m_Phase == SwingPhase::Recovery && m_PhaseTimer <= 0.0f) {
        m_Phase = SwingPhase::Idle;
        m_PhaseTimer = 0.0f;
        m_HasCommittedSwingAim = false;
        ENGINE_DEBUG("WeaponController: Swing phase Recovery -> Idle");
        if (m_AttackBuffered) {
            auto* go = GetGameObject();
            auto* pc = go ? go->GetComponent<PlayerController>() : nullptr;
            if (!pc || !pc->IsDodging()) {
                m_AttackBuffered = false;
                ENGINE_DEBUG("WeaponController: Chaining buffered attack from Recovery");
                StartSwing();
            }
        }
    }
}

void WeaponController::StartSwing() {
    ENGINE_TRACE_FUNC();
    float statsAttackMult = 1.0f;
    if (auto* go = GetGameObject()) {
        if (auto* stats = go->GetComponent<PlayerStatsComponent>()) {
            const float effectiveAtk = stats->GetEffectiveAttackSpeedMultiplier();
            if (std::isfinite(effectiveAtk) && effectiveAtk > 0.0f) {
                statsAttackMult = effectiveAtk;
            }
        }
    }
    const float frenzyMult = (1.0f + 0.05f * static_cast<float>(m_FrenzyStacks)) * statsAttackMult;
    const float effectiveRate = std::max(0.25f, m_Weapon.AttackRate * frenzyMult);
    const float cycleSec = 1.0f / effectiveRate;

    const auto& cfg = WeaponArchetypeRegistry::Resolve(m_Weapon.WeaponType).GetConfig();
    const float windupFrac = cfg.WindupFraction;

    m_WindupDuration = cycleSec * windupFrac;
    m_RecoveryDuration = std::max(0.05f, cycleSec * (1.0f - windupFrac));
    m_Phase = SwingPhase::Windup;
    m_PhaseTimer = m_WindupDuration;
    m_AttackBuffered = false;

    if (m_HasAimOverride) {
        m_CommittedSwingAimXZ = m_AimOverrideXZ;
        m_HasCommittedSwingAim = true;
    } else if (auto* go = GetGameObject()) {
        if (auto* pc = go->GetComponent<PlayerController>()) {
            m_CommittedSwingAimXZ = pc->GetAimDirectionXZ();
            m_HasCommittedSwingAim = true;
        }
    }

    if (auto* go = GetGameObject()) {
        if (auto* ss = go->GetComponent<Engine::SquashStretchComponent>()) {
            ss->TriggerImpulse(-1.6f, 6.0f);
        }
        Engine::SoundPlayParams swingParams;
        swingParams.Bus = Engine::AudioBus::SFX;
        swingParams.Volume = 0.85f;
        swingParams.PitchMin = 0.92f;
        swingParams.PitchMax = 1.08f;
        swingParams.SpatializedXZ = true;
        swingParams.WorldPos = go->GetTransform()->GetWorldPosition();
        PlaySfxCue(cfg.SwingSfxPath, swingParams);
    }
    ENGINE_DEBUG("WeaponController: Started swing '{}' (windup={:.3f}s, recovery={:.3f}s, rate={:.2f}, frenzy={})",
                 m_Weapon.Id, m_WindupDuration, m_RecoveryDuration, effectiveRate, m_FrenzyStacks);
}

void WeaponController::ExecuteActiveCleave() {
    ENGINE_TRACE_FUNC();
    m_LastHitCount = 0;
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* transform = go ? go->GetTransform() : nullptr;
    if (!go || !scene || !transform) {
        ENGINE_WARN("WeaponController::ExecuteActiveCleave aborted: missing GameObject/Scene/Transform");
        return;
    }

    const glm::vec3 worldPos = transform->GetWorldPosition();
    const glm::vec2 originXZ{ worldPos.x, worldPos.z };
    glm::vec2 aimXZ{ 1.0f, 0.0f };
    if (m_HasAimOverride) {
        aimXZ = m_AimOverrideXZ;
    } else if (m_HasCommittedSwingAim) {
        aimXZ = m_CommittedSwingAimXZ;
    } else if (auto* pc = go->GetComponent<PlayerController>()) {
        aimXZ = pc->GetAimDirectionXZ();
    }
    aimXZ = SafeNormalizeXZ(aimXZ);

    const auto activeMode = Engine::Input::GetActiveDeviceMode();
    if (!m_HasAimOverride &&
        (activeMode == Engine::InputDeviceMode::KeyboardOnly || activeMode == Engine::InputDeviceMode::Gamepad)) {
        const float coneHalfDeg = (activeMode == Engine::InputDeviceMode::Gamepad) ? 14.0f : 20.0f;
        m_HitScratch.clear();
        Engine::PhysicsQueries::OverlapArcXZ(
            *scene, originXZ, aimXZ, m_Weapon.Reach + 0.5f, coneHalfDeg, Engine::PhysicsLayer::Enemy, m_HitScratch);
        float bestDistSq = std::numeric_limits<float>::max();
        glm::vec2 bestDir = aimXZ;
        for (Engine::GameObject* candidate : m_HitScratch) {
            if (!candidate || candidate == go || candidate->IsPendingDestroy()) continue;
            if (auto* t = candidate->GetTransform()) {
                const glm::vec3 cwp = t->GetWorldPosition();
                const glm::vec2 d{ cwp.x - originXZ.x, cwp.z - originXZ.y };
                const float dSq = d.x * d.x + d.y * d.y;
                if (dSq > 1e-5f && dSq < bestDistSq) {
                    bestDistSq = dSq;
                    bestDir = SafeNormalizeXZ(d, aimXZ);
                }
            }
        }
        aimXZ = bestDir;
    }

    const auto& behavior = m_Behavior ? *m_Behavior : WeaponArchetypeRegistry::Resolve(m_Weapon.WeaponType);
    const auto& cfg = behavior.GetConfig();

    if (cfg.CleaveLungeImpulse > 0.0f) {
        if (auto* rb = go->GetComponent<Engine::Rigidbody2D>();
            rb && rb->Type == Engine::Rigidbody2D::BodyType::Dynamic && rb->RuntimeBody.IsValid()) {
            rb->ApplyImpulseXZ(aimXZ * cfg.CleaveLungeImpulse);
        }
    }

    m_HitScratch.clear();
    const uint64_t hitMask = Engine::PhysicsLayer::Enemy |
                             Engine::PhysicsLayer::Environment |
                             Engine::PhysicsLayer::LowObstacle;
    Engine::PhysicsQueries::OverlapArcXZ(
        *scene, originXZ, aimXZ, m_Weapon.Reach, m_Weapon.SwingArcDeg * 0.5f, hitMask, m_HitScratch);

    float bonusDamage = 0.0f;
    float bonusKnockback = 0.0f;
    float burnDPS = cfg.InnateBurnDPS;
    if (auto* pStats = go->GetComponent<PlayerStatsComponent>()) {
        bonusDamage = pStats->BonusDamage;
        bonusKnockback = pStats->BonusKnockbackImpulse;
        if (pStats->BurnDamageOnHit > 0.0f) {
            burnDPS = std::max(burnDPS, pStats->BurnDamageOnHit);
        }
    }
    const float totalDamage = m_Weapon.Damage + bonusDamage;
    const float totalKnockback = m_Weapon.KnockbackImpulse + bonusKnockback;

    for (Engine::GameObject* targetGo : m_HitScratch) {
        if (!targetGo || targetGo == go || targetGo->IsPendingDestroy()) {
            continue;
        }
        ++m_LastHitCount;

        glm::vec2 pushDir = aimXZ;
        if (auto* t = targetGo->GetTransform()) {
            const glm::vec3 twp = t->GetWorldPosition();
            pushDir = SafeNormalizeXZ({ twp.x - originXZ.x, twp.z - originXZ.y }, aimXZ);
        }

        DamageEvent evt;
        evt.Amount = totalDamage;
        evt.Source = go;
        evt.ImpulseXZ = pushDir * totalKnockback;
        evt.StunDuration = cfg.StunSec;
        evt.IsFire = cfg.IsFire;
        StatusApplication status;
        if (burnDPS > 0.0f) {
            status.BurnDurationSec = 2.5f;
            status.BurnDPS = burnDPS;
        }
        CombatDamage::Apply(targetGo, evt, status, true);
        behavior.OnTargetHit(*targetGo);

        if (auto* bowling = targetGo->GetComponent<KineticBowlingComponent>()) {
            if (totalKnockback >= 12.0f) {
                bowling->Launch(0.6f);
            }
        }
    }

    if (m_LastHitCount > 0u) {
        behavior.OnSwingConnected(m_FrenzyStacks, m_FrenzyDecayTimer);
        if (totalKnockback >= 15.0f && Engine::Input::GetActiveDeviceMode() == Engine::InputDeviceMode::Gamepad) {
            Engine::Input::TriggerGamepadRumble(0.30f, 0.20f, 65u);
        }
        Engine::Time::TriggerHitStop(cfg.HitStopSec, 0.02f);

        if (auto* pc = go->GetComponent<PlayerController>()) {
            pc->TriggerImpactFeedback(cfg.Trauma, aimXZ * (cfg.Trauma * 0.6f));
        }
        if (auto* audio = go->GetComponent<Engine::AudioSource>()) {
            audio->Play();
        }
    }
    ENGINE_DEBUG("WeaponController: ActiveCleave '{}' hit {} target(s) (dmg={:.1f}, kb={:.1f}, frenzy={})",
                 m_Weapon.Id, m_LastHitCount, totalDamage, totalKnockback, m_FrenzyStacks);
}

} // namespace Sandbox
