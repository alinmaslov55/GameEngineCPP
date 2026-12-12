#include "Scripts/Combat/KineticBowlingComponent.h"

#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Combat/SplinterProjectileComponent.h"

#include <Engine/Audio/AudioSource.h>
#include <Engine/Core/Time.h>
#include <Engine/Physics/Collision2DInfo.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace Sandbox {

void KineticBowlingComponent::Launch(float durationSec) noexcept {
    ENGINE_TRACE_FUNC();
    if (std::isfinite(durationSec) && durationSec > 0.0f) {
        m_LaunchedTimer = std::max(m_LaunchedTimer, durationSec);
        ENGINE_DEBUG("KineticBowlingComponent launched '{}' for {:.2f}s (timer={:.2f}s)",
                     GetGameObject() ? GetGameObject()->GetName() : "<null>", durationSec, m_LaunchedTimer);
    } else {
        ENGINE_WARN("KineticBowlingComponent::Launch ignored invalid duration={:.2f}", durationSec);
    }
}

bool KineticBowlingComponent::IsLaunched() const noexcept {
    if (m_LaunchedTimer > 0.0f) {
        return true;
    }
    if (auto* go = GetGameObject()) {
        if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
            const glm::vec2 v = rb->GetVelocityXZ();
            return glm::dot(v, v) > LaunchSpeedThreshold * LaunchSpeedThreshold;
        }
    }
    return false;
}

void KineticBowlingComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("KineticBowlingComponent::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f) {
        return;
    }
    if (m_LaunchedTimer > 0.0f) {
        m_LaunchedTimer = std::max(0.0f, m_LaunchedTimer - deltaTime);
    }
    for (size_t i = 0; i < m_HitCooldownCount; ) {
        m_HitCooldowns[i].second -= deltaTime;
        if (m_HitCooldowns[i].second <= 0.0f) {
            m_HitCooldowns[i] = m_HitCooldowns[--m_HitCooldownCount];
        } else {
            ++i;
        }
    }
}

void KineticBowlingComponent::OnCollisionEnter2D(const Engine::Collision2DInfo& info) {
    auto* self = GetGameObject();
    auto* other = info.Other;
    if (!self || !other || other == self || self->IsPendingDestroy() || other->IsPendingDestroy()) {
        return;
    }
    if (!IsLaunched() || !std::isfinite(info.ApproachSpeed) || info.ApproachSpeed < MinApproachSpeed) {
        return;
    }

    const uint64_t otherUUID = other->GetUUID();
    for (size_t i = 0; i < m_HitCooldownCount; ++i) {
        if (m_HitCooldowns[i].first == otherUUID) {
            return;
        }
    }
    if (m_HitCooldownCount < m_HitCooldowns.size()) {
        m_HitCooldowns[m_HitCooldownCount++] = { otherUUID, 0.15f };
    } else {
        size_t oldestIdx = 0;
        for (size_t i = 1; i < m_HitCooldowns.size(); ++i) {
            if (m_HitCooldowns[i].second < m_HitCooldowns[oldestIdx].second) {
                oldestIdx = i;
            }
        }
        m_HitCooldowns[oldestIdx] = { otherUUID, 0.15f };
    }

    auto* selfRb = self->GetComponent<Engine::Rigidbody2D>();
    const float selfMass = selfRb ? std::max(1.0f, selfRb->GetMass()) : 25.0f;
    const Engine::EntityTag otherTag = other->GetTag();

    if (otherTag == Engine::EntityTag::Enemy) {
        HandleEnemyDomino(self, other, selfMass, info);
    } else if (otherTag == Engine::EntityTag::TacticalStructure ||
               other->GetName().find("Barricade") != std::string::npos) {
        HandleBarricadeImpact(self, other, info);
    } else if (otherTag == Engine::EntityTag::HarvestableTree ||
               otherTag == Engine::EntityTag::Shrine ||
               otherTag == Engine::EntityTag::DestructibleProp ||
               (other->GetLayer() & Engine::EntityLayer::Environment) != 0u) {
        HandleWallSlam(self, other, info);
    }
}

void KineticBowlingComponent::TriggerPlayerMicroFeedback(Engine::Scene* scene, float trauma01, const glm::vec2& kickXZ) {
    if (!scene) {
        ENGINE_WARN("KineticBowlingComponent::TriggerPlayerMicroFeedback missing Scene");
        return;
    }
    if (auto* player = Sandbox::SceneContext::GetPlayer(*scene)) {
        if (auto* cam = player->GetComponent<Engine::CameraComponent>()) {
            cam->AddTrauma(trauma01, kickXZ);
        }
    }
}

void KineticBowlingComponent::HandleEnemyDomino(Engine::GameObject* self,
                                                Engine::GameObject* other,
                                                float selfMass,
                                                const Engine::Collision2DInfo& info) {
    ENGINE_TRACE_FUNC();
    const float collateralDamage = CollateralDamageFactor * selfMass * info.ApproachSpeed;
    ENGINE_DEBUG("Bowling domino impact: '{}' -> '{}' (speed={:.2f}, dmg={:.1f})",
                 self->GetName(), other->GetName(), info.ApproachSpeed, collateralDamage);

    Sandbox::ApplyImpactDamage(self, other, collateralDamage, 0.25f);
    const glm::vec2 pushDir = Sandbox::SafeNormalizeXZ(info.NormalXZ);
    Sandbox::ApplyImpactDamage(other, self, collateralDamage, 0.35f, pushDir * (info.ApproachSpeed * 1.35f));
    if (auto* otherBowling = other->GetComponent<KineticBowlingComponent>()) {
        otherBowling->Launch(0.45f);
    }

    if (auto* audio = self->GetComponent<Engine::AudioSource>()) {
        audio->Play();
    } else {
        Engine::SoundPlayParams crunchParams;
        crunchParams.Bus = Engine::AudioBus::SFX;
        crunchParams.Volume = 0.95f;
        crunchParams.SpatializedXZ = true;
        crunchParams.WorldPos = self->GetTransform()->GetWorldPosition();
        Sandbox::PlaySfxCue("assets/audio/sfx_domino_crunch.wav", crunchParams);
    }
    Engine::Time::TriggerHitStop(0.025f, 0.04f);
    TriggerPlayerMicroFeedback(self->GetScene(), 0.18f, info.NormalXZ * 0.18f);
}

void KineticBowlingComponent::HandleWallSlam(Engine::GameObject* self,
                                             Engine::GameObject* other,
                                             const Engine::Collision2DInfo& info) {
    ENGINE_TRACE_FUNC();
    const float wallDamage = WallSlamBaseDamage + 1.5f * info.ApproachSpeed;
    ENGINE_DEBUG("Bowling wall slam: '{}' into '{}' (speed={:.2f}, dmg={:.1f})",
                 self->GetName(), other->GetName(), info.ApproachSpeed, wallDamage);
    Sandbox::ApplyImpactDamage(self, other, wallDamage, WallSlamStunDuration, { 0.0f, 0.0f }, false);
    Sandbox::ApplyImpactDamage(other, self, wallDamage * 0.5f, 0.0f, { 0.0f, 0.0f }, false);
    if (auto* otherSS = other->GetComponent<Engine::SquashStretchComponent>()) {
        otherSS->TriggerImpulse(-2.8f, 12.0f);
    }
    Engine::Time::TriggerHitStop(0.020f, 0.05f);
    TriggerPlayerMicroFeedback(self->GetScene(), 0.15f, -info.NormalXZ * 0.12f);
}

void KineticBowlingComponent::HandleBarricadeImpact(Engine::GameObject* self,
                                                    Engine::GameObject* barricade,
                                                    const Engine::Collision2DInfo& info) {
    ENGINE_TRACE_FUNC();
    const float structDamage = BarricadeStructureDamage + 2.5f * info.ApproachSpeed;
    auto* barricadeHealth = barricade->GetComponent<HealthComponent>();
    if (!barricadeHealth) {
        ENGINE_WARN("Bowling barricade impact skipped: '{}' lacks HealthComponent", barricade->GetName());
        return;
    }

    const bool wasAlive = barricadeHealth->IsAlive();
    const glm::vec2 impactDir = Sandbox::SafeNormalizeXZ(-info.NormalXZ);
    DamageEvent evt;
    evt.Amount = structDamage;
    evt.Source = self;
    evt.ImpulseXZ = impactDir;
    barricadeHealth->ApplyDamage(evt);
    ENGINE_DEBUG("Bowling barricade impact: '{}' hit '{}' (speed={:.2f}, dmg={:.1f}, destroyed={})",
                 self->GetName(), barricade->GetName(), info.ApproachSpeed, structDamage, (wasAlive && !barricadeHealth->IsAlive()));
    if (wasAlive && !barricadeHealth->IsAlive()) {
        if (!barricadeHealth->OnKilled) {
            SpawnBarricadeSplinters(barricade, info);
        }
        if (auto* scene = barricade->GetScene()) {
            scene->DestroyGameObject(barricade);
        }
    }

    Sandbox::ApplyImpactDamage(self, barricade, 15.0f, 0.35f, { 0.0f, 0.0f }, false);
    Engine::Time::TriggerHitStop(0.030f, 0.04f);
    TriggerPlayerMicroFeedback(self->GetScene(), 0.25f, info.NormalXZ * 0.22f);
}

void KineticBowlingComponent::SpawnBarricadeSplinters(Engine::GameObject* barricade, const Engine::Collision2DInfo& info) {
    ENGINE_TRACE_FUNC();
    auto* scene = barricade ? barricade->GetScene() : nullptr;
    auto* bTransform = barricade ? barricade->GetTransform() : nullptr;
    if (!scene || !bTransform) {
        ENGINE_ERROR("SpawnBarricadeSplinters aborted: missing Scene or Transform");
        return;
    }
    ENGINE_DEBUG("Spawning {} barricade splinters from '{}'", BarricadeSplinterCount, barricade->GetName());
    SplinterProjectileComponent::SpawnBurst(
        *scene,
        bTransform->GetWorldPosition(),
        -info.NormalXZ,
        BarricadeSplinterCount,
        0.610865f);
}

} // namespace Sandbox
