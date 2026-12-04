#include "Scripts/Enemies/EnemyAIController.h"

#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Enemies/CombatFrameCache.h"
#include "Scripts/Enemies/EnemyArchetypeRegistry.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Enemies/IEnemyArchetype.h"
#include "Scripts/Combat/KineticBowlingComponent.h"
#include "Scripts/World/PickupComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Combat/StatusEffectsComponent.h"
#include "Scripts/World/TorchComponent.h"

#include <Engine/AI/Ballistics.h>
#include <Engine/AI/SteeringSystem.h>
#include <Engine/Core/Assets/ResourceManager.h>
#include <Engine/Data/GameplayData.h>
#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/Components/FoliageWindComponents.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void EnemyAIController::Awake() {
    ConfigureArchetype(EnemyId);
    RegisterStates();
    ResetSteeringCache(GetGameObject());
    Transition(EnemyAIState::Chase);
}

void EnemyAIController::Start() {
    if (EnemyId != m_ConfiguredId) {
        ConfigureArchetype(EnemyId);
    }
}

void EnemyAIController::OnPoolAcquire() {
    m_StateTimer = 0.0f;
    m_AttackCooldown = 0.0f;
    m_SpecialCooldown = 0.5f;
    m_IsAirborneHop = false;
    m_JackpotDropped = false;
    CleanupLandingIndicator();
    ResetSteeringCache(GetGameObject());
    ConfigureArchetype(EnemyId);
    Transition(EnemyAIState::Chase);
}

void EnemyAIController::OnPoolRelease() {
    CleanupLandingIndicator();
}

void EnemyAIController::OnDestroy() {
    if (auto* go = GetGameObject(); go && go->IsDestroyed()) {
        m_LandingIndicator = nullptr;
        return;
    }
    CleanupLandingIndicator();
}

bool EnemyAIController::ConfigureArchetype(const std::string& enemyId) {
    EnemyId = enemyId;
    const bool sameArchetype = (!m_ConfiguredId.empty() && m_ConfiguredId == enemyId && m_Archetype != nullptr);
    if (!sameArchetype) {
        m_Stats = ResolveEnemyDefinition(enemyId);
        m_Archetype = &EnemyArchetypeRegistry::Resolve(enemyId, m_Stats.Archetype);
        m_ConfiguredId = enemyId;
    }

    auto* go = GetGameObject();
    if (!go) {
        return true;
    }
    go->SetTag(Engine::EntityTag::Enemy);
    go->SetLayer(Engine::EntityLayer::Enemy);

    if (!sameArchetype) {
        if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
            rb->SetBaseMass(std::max(1.0f, m_Stats.Mass));
        }

        if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
            const char* texPath = m_Stats.SpriteSheet.empty()
                ? m_Archetype->GetTexturePath()
                : m_Stats.SpriteSheet.c_str();
            if (auto tex = Engine::ResourceManager::Load<Engine::Texture>(texPath)) {
                sr->SetTexture(tex);
                sr->SetAlphaCutoff(0.18f);
            }
        }
    }

    auto* health = go->GetComponent<HealthComponent>();
    if (!health) {
        health = go->AddComponent<HealthComponent>();
    }
    health->ResetHealth(m_Stats.Health);
    health->LightVulnerability = m_Stats.LightVulnerability;
    health->DissolveDuration = 0.45f;
    health->OnKilled = [this](const DamageEvent&) {
        OnEnemyKilled();
    };

    if (!go->GetComponent<StatusEffectsComponent>()) {
        go->AddComponent<StatusEffectsComponent>();
    }
    if (!go->GetComponent<KineticBowlingComponent>()) {
        go->AddComponent<KineticBowlingComponent>();
    }
    return true;
}

const Engine::EnemyDefinition& EnemyAIController::GetStats() const noexcept {
    return m_Stats;
}

const std::string& EnemyAIController::GetConfiguredId() const noexcept {
    return m_ConfiguredId;
}

EnemyAIState EnemyAIController::GetCurrentState() const noexcept {
    return static_cast<EnemyAIState>(m_StateMachine.GetCurrentState());
}

bool EnemyAIController::HasLandingIndicator() const noexcept {
    return m_LandingIndicator != nullptr;
}

const glm::vec2& EnemyAIController::GetLastLandingSpotXZ() const noexcept {
    return m_LandingSpotXZ;
}

void EnemyAIController::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }

    auto* go = GetGameObject();
    if (!go) {
        return;
    }

    if (m_AttackCooldown > 0.0f) {
        m_AttackCooldown = std::max(0.0f, m_AttackCooldown - deltaTime);
    }
    if (m_SpecialCooldown > 0.0f) {
        m_SpecialCooldown = std::max(0.0f, m_SpecialCooldown - deltaTime);
    }

    if (auto* health = go->GetComponent<HealthComponent>(); health && health->IsDying()) {
        if (GetCurrentState() != EnemyAIState::Dying) {
            Transition(EnemyAIState::Dying);
        }
        EnemyAIController* ctx = this;
        m_StateMachine.Update(ctx, deltaTime);
        return;
    }

    const bool stunned = IsExternallyStunned(*go);
    if (stunned && GetCurrentState() != EnemyAIState::Stunned) {
        Transition(EnemyAIState::Stunned);
    } else if (!stunned && GetCurrentState() == EnemyAIState::Stunned) {
        Transition(EnemyAIState::Chase);
    }

    EnemyAIController* ctx = this;
    m_StateMachine.Update(ctx, deltaTime);
}

void EnemyAIController::Transition(EnemyAIState next) {
    EnemyAIController* ctx = this;
    m_StateMachine.TransitionTo(next, ctx);
}

Engine::EnemyDefinition EnemyAIController::ResolveEnemyDefinition(const std::string& id) {
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Enemies().Find(id)) {
            return *def;
        }
    }
    if (id == "enemy_thrall") {
        return { "enemy_thrall", "Rotting Thrall", "Swarm", 50.0f, 2.6f, 14.0f, 45.0f, 1.0f, "" };
    }
    if (id == "enemy_jiangshi") {
        return { "enemy_jiangshi", "Hopping Jiangshi", "Jumper", 65.0f, 4.2f, 18.0f, 35.0f, 1.5f, "" };
    }
    if (id == "enemy_wisp") {
        return { "enemy_wisp", "Blight Wisp", "Swarm", 20.0f, 5.0f, 12.0f, 10.0f, 2.0f, "" };
    }
    if (id == "enemy_wendigo") {
        return { "enemy_wendigo", "Apex Wendigo", "EliteStalker", 180.0f, 4.8f, 32.0f, 90.0f, 0.8f, "" };
    }
    return { "enemy_ghoul", "Flesheater Ghoul", "Swarm", 35.0f, 3.8f, 8.0f, 25.0f, 1.2f, "" };
}

bool EnemyAIController::IsExternallyStunned(Engine::GameObject& go) noexcept {
    if (auto* status = go.GetComponent<StatusEffectsComponent>(); status && status->IsStunned()) {
        return true;
    }
    if (auto* bowling = go.GetComponent<KineticBowlingComponent>(); bowling && bowling->IsLaunched()) {
        return true;
    }
    return false;
}

void EnemyAIController::RegisterStates() {
    if (m_StatesRegistered) {
        return;
    }
    m_StatesRegistered = true;

    m_StateMachine.RegisterState(EnemyAIState::Chase, {
        .OnEnter = [](EnemyAIController* self) {
            self->m_StateTimer = 0.0f;
            self->m_IsAirborneHop = false;
            self->ResetSteeringCache(self->GetGameObject());
        },
        .OnUpdate = [](EnemyAIController* self, float dt) {
            self->UpdateChase(dt);
        },
        .OnExit = nullptr
    });

    m_StateMachine.RegisterState(EnemyAIState::Windup, {
        .OnEnter = [](EnemyAIController* self) {
            const auto windup = self->ActiveArchetype().GetWindupSpec();
            self->m_StateTimer = windup.DurationSec;
            if (auto* go = self->GetGameObject()) {
                if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
                    sr->SetFlashMode(windup.Flash);
                    sr->SetFlashAmount(0.85f);
                }
                if (auto* ss = go->GetComponent<Engine::SquashStretchComponent>()) {
                    ss->TriggerImpulse(-2.8f, 10.0f);
                }
                if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
                    rb->SetVelocityXZ(0.0f, 0.0f);
                }
            }
        },
        .OnUpdate = [](EnemyAIController* self, float dt) {
            self->m_StateTimer -= dt;
            if (self->m_StateTimer <= 0.0f) {
                if (auto* go = self->GetGameObject()) {
                    if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
                        sr->SetFlashAmount(0.0f);
                    }
                }
                self->Transition(EnemyAIState::Attack);
            }
        },
        .OnExit = [](EnemyAIController* self) {
            if (auto* go = self->GetGameObject()) {
                if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
                    sr->SetFlashAmount(0.0f);
                }
            }
        }
    });

    m_StateMachine.RegisterState(EnemyAIState::Attack, {
        .OnEnter = [](EnemyAIController* self) {
            self->EnterAttack();
        },
        .OnUpdate = [](EnemyAIController* self, float dt) {
            self->UpdateAttack(dt);
        },
        .OnExit = [](EnemyAIController* self) {
            self->CleanupLandingIndicator();
            self->m_IsAirborneHop = false;
        }
    });

    m_StateMachine.RegisterState(EnemyAIState::Stunned, {
        .OnEnter = [](EnemyAIController* self) {
            self->CleanupLandingIndicator();
            self->m_IsAirborneHop = false;
        },
        .OnUpdate = [](EnemyAIController*, float) {
            // Intentionally yields velocity control to Box2D physics during knockback / bowling
        },
        .OnExit = nullptr
    });

    m_StateMachine.RegisterState(EnemyAIState::Dying, {
        .OnEnter = [](EnemyAIController* self) {
            self->CleanupLandingIndicator();
            if (auto* go = self->GetGameObject()) {
                if (auto* rb = go->GetComponent<Engine::Rigidbody2D>()) {
                    rb->SetVelocityXZ(0.0f, 0.0f);
                }
            }
        },
        .OnUpdate = [](EnemyAIController*, float) {},
        .OnExit = nullptr
    });
}

const IEnemyArchetype& EnemyAIController::ActiveArchetype() const noexcept {
    if (!m_Archetype) {
        return EnemyArchetypeRegistry::Resolve(EnemyId, m_Stats.Archetype);
    }
    return *m_Archetype;
}

void EnemyAIController::ResetSteeringCache(const Engine::GameObject* go) noexcept {
    m_DesiredVelocityXZ = { 0.0f, 0.0f };
    m_HasCachedSteering = false;
    m_SteeringTimer = go ? static_cast<float>(go->GetUUID() % 4ULL) * 0.02f : 0.0f;
}

void EnemyAIController::UpdateChase(float dt) {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* rb = go ? go->GetComponent<Engine::Rigidbody2D>() : nullptr;
    if (!go || !scene) {
        return;
    }

    const auto& archetype = ActiveArchetype();
    const glm::vec3 selfPos = go->GetTransform()->GetWorldPosition();
    m_Target = archetype.SelectTarget(*scene, selfPos);
    if (!m_Target || m_Target->IsPendingDestroy()) {
        m_DesiredVelocityXZ = { 0.0f, 0.0f };
        if (rb) rb->SetVelocityXZ(0.0f, 0.0f);
        return;
    }

    const glm::vec3 tPos = m_Target->GetTransform()->GetWorldPosition();
    const glm::vec2 selfXZ{ selfPos.x, selfPos.z };
    glm::vec2 targetXZ{ tPos.x, tPos.z };
    const float dist = glm::length(targetXZ - selfXZ);

    if (archetype.ShouldStartSpecial(dist, m_SpecialCooldown) ||
        (dist <= AttackRange && m_AttackCooldown <= 0.0f)) {
        Transition(EnemyAIState::Windup);
        return;
    }

    // Stagger context-map steering to ~12.5 Hz (0.08s) with uuid % 4 phase offset,
    // while computing immediately on the first Chase frame (!m_HasCachedSteering).
    m_SteeringTimer -= dt;
    if (!m_HasCachedSteering || m_SteeringTimer <= 0.0f) {
        m_SteeringTimer = !m_HasCachedSteering
            ? (0.02f + static_cast<float>(go->GetUUID() % 4ULL) * 0.02f)
            : 0.08f;
        m_HasCachedSteering = true;

        targetXZ = archetype.ModifyChaseTarget(*scene, selfXZ, targetXZ, dist);

        m_NeighborScratch.clear();
        CombatFrameCache::Get(*scene).QueryNearbyEnemies(go, selfXZ, 1.2f, m_NeighborScratch);

        Engine::SteeringParams sp;
        sp.MaxSpeed = m_Stats.MoveSpeed;
        sp.TargetOrbitRadius = archetype.GetOrbitRadius();
        m_DesiredVelocityXZ = Engine::SteeringSystem::ComputeContextSteeringXZ(
            *scene, go, targetXZ, m_NeighborScratch, sp);
    }

    const glm::vec2 velXZ = m_DesiredVelocityXZ;
    if (rb) {
        rb->SetVelocityXZ(velXZ);
    } else if (std::isfinite(dt) && dt > 0.0f) {
        auto* transform = go->GetTransform();
        transform->position.x += velXZ.x * dt;
        transform->position.z += velXZ.y * dt;
        transform->SetDirty();
    }
    if (auto* sr = go->GetComponent<Engine::SpriteRenderer>(); sr && std::abs(velXZ.x) > 0.05f) {
        sr->SetFlipX(velXZ.x < 0.0f);
    }
}

EnemyAttackContext EnemyAIController::BuildAttackContext(Engine::GameObject& go, Engine::Scene& scene) {
    EnemyAttackCallbacks callbacks;
    callbacks.UserData = this;
    callbacks.ApplyHit = [](void* userData, Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) {
        static_cast<EnemyAIController*>(userData)->ApplyAttackHit(target, siphonFuel, checkMeleeRange);
    };
    callbacks.SpawnLanding = [](void* userData, const glm::vec2& spotXZ) {
        auto* self = static_cast<EnemyAIController*>(userData);
        if (auto* selfGo = self->GetGameObject(); selfGo && selfGo->GetScene()) {
            self->SpawnLandingIndicator(*selfGo->GetScene(), spotXZ);
        }
    };
    callbacks.TransitionToChase = [](void* userData) {
        static_cast<EnemyAIController*>(userData)->Transition(EnemyAIState::Chase);
    };

    return EnemyAttackContext{
        go,
        scene,
        go.GetComponent<Engine::Rigidbody2D>(),
        m_Stats,
        AttackRange,
        HopRange,
        LungeRange,
        HopCooldown,
        LungeCooldown,
        WispDartCooldown,
        m_StateTimer,
        m_AttackCooldown,
        m_SpecialCooldown,
        m_IsAirborneHop,
        m_LandingSpotXZ,
        callbacks
    };
}

void EnemyAIController::EnterAttack() {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        Transition(EnemyAIState::Chase);
        return;
    }

    const auto& archetype = ActiveArchetype();
    const glm::vec3 selfPos = go->GetTransform()->GetWorldPosition();
    m_Target = archetype.SelectTarget(*scene, selfPos);
    const glm::vec2 selfXZ{ selfPos.x, selfPos.z };
    const glm::vec2 targetXZ = (m_Target && !m_Target->IsPendingDestroy())
        ? glm::vec2(m_Target->GetTransform()->GetWorldPosition().x, m_Target->GetTransform()->GetWorldPosition().z)
        : (selfXZ + glm::vec2(1.0f, 0.0f));

    auto ctx = BuildAttackContext(*go, *scene);
    archetype.OnEnterAttack(ctx, m_Target, selfXZ, targetXZ);
}

void EnemyAIController::UpdateAttack(float dt) {
    m_StateTimer -= dt;
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        Transition(EnemyAIState::Chase);
        return;
    }
    auto ctx = BuildAttackContext(*go, *scene);
    ActiveArchetype().OnUpdateAttack(ctx, dt);
}

void EnemyAIController::ApplyAttackHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) {
    auto* go = GetGameObject();
    if (!go || !target || target->IsPendingDestroy()) {
        return;
    }
    if (checkMeleeRange) {
        const glm::vec3 sPos = go->GetTransform()->GetWorldPosition();
        const glm::vec3 tPos = target->GetTransform()->GetWorldPosition();
        const float dist = glm::length(glm::vec2{ tPos.x - sPos.x, tPos.z - sPos.z });
        if (dist > (AttackRange + 0.6f)) {
            return;
        }
    }

    if (target->GetTag() == Engine::EntityTag::Player) {
        ApplyPlayerOrTargetDamage(target, go, m_Stats.Damage);
        if (siphonFuel) {
            if (auto* torch = TorchComponent::FindOnEntityOrChildren(target)) {
                torch->Fuel = std::max(0.0f, torch->Fuel - 8.0f);
            }
        }
    } else if (auto* targetHealth = target->GetComponent<HealthComponent>()) {
        DamageEvent evt;
        evt.Amount = m_Stats.Damage;
        evt.Source = go;
        targetHealth->ApplyDamage(evt);
    }
}

void EnemyAIController::SpawnLandingIndicator(Engine::Scene& scene, const glm::vec2& spotXZ) {
    CleanupLandingIndicator();
    constexpr const char* kRingPool = "pool_jiangshi_ring";
    static Engine::Prefab s_RingPrefab([]() {
        nlohmann::json entityJson = {
            { "Name", "JiangshiLandingRing" },
            { "Components", {
                { "SpriteRenderer", nlohmann::json::object() }
            } }
        };
        return Engine::Prefab(std::move(entityJson));
    }());
    auto& poolMgr = scene.GetPoolManager();
    if (poolMgr.GetPoolTotalCount(kRingPool) == 0u) {
        poolMgr.PrewarmPool(kRingPool, s_RingPrefab, 8u);
    }
    m_LandingIndicator = poolMgr.AcquirePooled(kRingPool, s_RingPrefab, { spotXZ.x, 0.02f, spotXZ.y });
    if (!m_LandingIndicator) {
        m_LandingIndicator = scene.CreateGameObject("JiangshiLandingRing");
    }
    m_LandingIndicator->GetTransform()->position = { spotXZ.x, 0.02f, spotXZ.y };
    m_LandingIndicator->GetTransform()->scale = { 3.6f, 3.6f, 1.0f };
    auto* sr = m_LandingIndicator->GetComponent<Engine::SpriteRenderer>();
    if (!sr) {
        sr = m_LandingIndicator->AddComponent<Engine::SpriteRenderer>();
    }
    sr->SetBillboardMode(Engine::SpriteRenderer::BillboardMode::FlatGround);
    sr->SetColor({ 0.95f, 0.20f, 0.18f, 0.55f });
    sr->SetEmissive(0.75f);
}

void EnemyAIController::CleanupLandingIndicator() {
    if (m_LandingIndicator) {
        if (!m_LandingIndicator->IsDestroyed() && !m_LandingIndicator->IsPendingDestroy()) {
            if (auto* scene = m_LandingIndicator->GetScene()) {
                scene->ReleaseToPool(m_LandingIndicator);
            }
        }
        m_LandingIndicator = nullptr;
    }
}

void EnemyAIController::OnEnemyKilled() {
    if (m_JackpotDropped) {
        return;
    }
    m_JackpotDropped = true;
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        return;
    }
    ActiveArchetype().OnKilled(*scene, go->GetTransform()->GetWorldPosition());
}

float EnemyAIController::GetSteeringTimer() const noexcept {
    return m_SteeringTimer;
}

} // namespace Sandbox
