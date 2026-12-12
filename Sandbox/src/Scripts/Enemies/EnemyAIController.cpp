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
#include <Engine/Utils/Logger.h>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void EnemyAIController::Awake() {
    ENGINE_TRACE_FUNC();
    ConfigureArchetype(EnemyId);
    RegisterStates();
    ResetSteeringCache(GetGameObject());
    Transition(EnemyAIState::Chase);
}

void EnemyAIController::Start() {
    ENGINE_TRACE_FUNC();
    if (EnemyId != m_ConfiguredId) {
        ENGINE_DEBUG("EnemyAIController::Start reconfiguring '{}' -> '{}'", m_ConfiguredId, EnemyId);
        ConfigureArchetype(EnemyId);
    }
}

void EnemyAIController::OnPoolAcquire() {
    ENGINE_TRACE_FUNC();
    m_StateTimer = 0.0f;
    m_AttackCooldown = 0.0f;
    m_SpecialCooldown = 0.5f;
    m_IsAirborneHop = false;
    m_JackpotDropped = false;
    CleanupLandingIndicator();
    ResetSteeringCache(GetGameObject());
    ConfigureArchetype(EnemyId);
    Transition(EnemyAIState::Chase);
    ENGINE_DEBUG("EnemyAIController::OnPoolAcquire '{}' (EnemyId='{}')",
                 GetGameObject() ? GetGameObject()->GetName() : "<null>", EnemyId);
}

void EnemyAIController::OnPoolRelease() {
    ENGINE_TRACE_FUNC();
    CleanupLandingIndicator();
}

void EnemyAIController::OnDestroy() {
    ENGINE_TRACE_FUNC();
    if (auto* go = GetGameObject(); go && go->IsDestroyed()) {
        m_LandingIndicator = nullptr;
        return;
    }
    CleanupLandingIndicator();
}

bool EnemyAIController::ConfigureArchetype(const std::string& enemyId) {
    ENGINE_TRACE_FUNC();
    EnemyId = enemyId;
    const bool sameArchetype = (!m_ConfiguredId.empty() && m_ConfiguredId == enemyId && m_Archetype != nullptr);
    if (!sameArchetype) {
        m_Stats = ResolveEnemyDefinition(enemyId);
        m_Archetype = &EnemyArchetypeRegistry::Resolve(enemyId, m_Stats.Archetype);
        m_ConfiguredId = enemyId;
    }

    auto* go = GetGameObject();
    if (!go) {
        ENGINE_WARN("EnemyAIController::ConfigureArchetype('{}') called without owner GameObject", enemyId);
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
            } else {
                ENGINE_WARN("Failed to load enemy texture '{}' for '{}'", texPath ? texPath : "<null>", enemyId);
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
    ENGINE_DEBUG("Configured enemy '{}' as '{}' (archetype='{}', HP={:.1f}, speed={:.2f}, dmg={:.1f})",
                 go->GetName(), m_Stats.Id, m_Stats.Archetype, m_Stats.Health, m_Stats.MoveSpeed, m_Stats.Damage);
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
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("EnemyAIController::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f) {
        return;
    }

    auto* go = GetGameObject();
    if (!go) {
        ENGINE_WARN("EnemyAIController::Update missing owner GameObject");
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
    if (!m_StateMachine.HasState(static_cast<int>(next))) {
        ENGINE_ERROR("EnemyAIController::Transition target state {} is not registered on '{}'",
                     static_cast<int>(next), GetGameObject() ? GetGameObject()->GetName() : "<null>");
        return;
    }
    EnemyAIController* ctx = this;
    m_StateMachine.TransitionTo(next, ctx);
}

Engine::EnemyDefinition EnemyAIController::ResolveEnemyDefinition(const std::string& id) {
    ENGINE_TRACE_FUNC();
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Enemies().Find(id)) {
            ENGINE_DEBUG("Resolved EnemyDefinition '{}' from GameplayData", id);
            return *def;
        }
    }
    if (id == "enemy_thrall") {
        ENGINE_DEBUG("Resolved fallback EnemyDefinition for '{}'", id);
        return { "enemy_thrall", "Rotting Thrall", "Swarm", 50.0f, 2.6f, 14.0f, 45.0f, 1.0f, "" };
    }
    if (id == "enemy_jiangshi") {
        ENGINE_DEBUG("Resolved fallback EnemyDefinition for '{}'", id);
        return { "enemy_jiangshi", "Hopping Jiangshi", "Jumper", 65.0f, 4.2f, 18.0f, 35.0f, 1.5f, "" };
    }
    if (id == "enemy_wisp") {
        ENGINE_DEBUG("Resolved fallback EnemyDefinition for '{}'", id);
        return { "enemy_wisp", "Blight Wisp", "Swarm", 20.0f, 5.0f, 12.0f, 10.0f, 2.0f, "" };
    }
    if (id == "enemy_wendigo") {
        ENGINE_DEBUG("Resolved fallback EnemyDefinition for '{}'", id);
        return { "enemy_wendigo", "Apex Wendigo", "EliteStalker", 180.0f, 4.8f, 32.0f, 90.0f, 0.8f, "" };
    }
    if (id != "enemy_ghoul") {
        ENGINE_WARN("Unknown enemy id '{}'; falling back to default 'enemy_ghoul' definition", id);
    } else {
        ENGINE_DEBUG("Resolved fallback EnemyDefinition for '{}'", id);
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
    ENGINE_TRACE_FUNC();
    if (m_StatesRegistered) {
        return;
    }
    m_StatesRegistered = true;

    m_StateMachine.RegisterState(EnemyAIState::Chase, {
        .OnEnter = [](EnemyAIController* self) {
            self->m_StateTimer = 0.0f;
            self->m_IsAirborneHop = false;
            self->ResetSteeringCache(self->GetGameObject());
            ENGINE_DEBUG("Enemy '{}' -> OnEnter Chase",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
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
            ENGINE_DEBUG("Enemy '{}' -> OnEnter Windup (dur={:.2f}s)",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>", windup.DurationSec);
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
            ENGINE_DEBUG("Enemy '{}' -> OnExit Windup",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
            if (auto* go = self->GetGameObject()) {
                if (auto* sr = go->GetComponent<Engine::SpriteRenderer>()) {
                    sr->SetFlashAmount(0.0f);
                }
            }
        }
    });

    m_StateMachine.RegisterState(EnemyAIState::Attack, {
        .OnEnter = [](EnemyAIController* self) {
            ENGINE_DEBUG("Enemy '{}' -> OnEnter Attack",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
            self->EnterAttack();
        },
        .OnUpdate = [](EnemyAIController* self, float dt) {
            self->UpdateAttack(dt);
        },
        .OnExit = [](EnemyAIController* self) {
            ENGINE_DEBUG("Enemy '{}' -> OnExit Attack",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
            self->CleanupLandingIndicator();
            self->m_IsAirborneHop = false;
        }
    });

    m_StateMachine.RegisterState(EnemyAIState::Stunned, {
        .OnEnter = [](EnemyAIController* self) {
            ENGINE_DEBUG("Enemy '{}' -> OnEnter Stunned",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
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
            ENGINE_DEBUG("Enemy '{}' -> OnEnter Dying",
                         self->GetGameObject() ? self->GetGameObject()->GetName() : "<null>");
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
        ENGINE_WARN("EnemyAIController::UpdateChase missing GameObject or Scene");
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
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        ENGINE_WARN("EnemyAIController::EnterAttack missing GameObject or Scene; returning to Chase");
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
        ENGINE_WARN("EnemyAIController::UpdateAttack missing GameObject or Scene; returning to Chase");
        Transition(EnemyAIState::Chase);
        return;
    }
    auto ctx = BuildAttackContext(*go, *scene);
    ActiveArchetype().OnUpdateAttack(ctx, dt);
}

void EnemyAIController::ApplyAttackHit(Engine::GameObject* target, bool siphonFuel, bool checkMeleeRange) {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    if (!go || !target || target->IsPendingDestroy()) {
        ENGINE_DEBUG("EnemyAIController::ApplyAttackHit skipped: invalid owner or target");
        return;
    }
    if (checkMeleeRange) {
        const glm::vec3 sPos = go->GetTransform()->GetWorldPosition();
        const glm::vec3 tPos = target->GetTransform()->GetWorldPosition();
        const float dist = glm::length(glm::vec2{ tPos.x - sPos.x, tPos.z - sPos.z });
        if (dist > (AttackRange + 0.6f)) {
            ENGINE_DEBUG("Enemy '{}' melee hit missed '{}' (dist={:.2f} > {:.2f})",
                         go->GetName(), target->GetName(), dist, AttackRange + 0.6f);
            return;
        }
    }

    if (target->GetTag() == Engine::EntityTag::Player) {
        ENGINE_DEBUG("Enemy '{}' hit Player '{}' (dmg={:.1f}, siphonFuel={})",
                     go->GetName(), target->GetName(), m_Stats.Damage, siphonFuel);
        ApplyPlayerOrTargetDamage(target, go, m_Stats.Damage);
        if (siphonFuel) {
            if (auto* torch = TorchComponent::FindOnEntityOrChildren(target)) {
                torch->Fuel = std::max(0.0f, torch->Fuel - 8.0f);
            }
        }
    } else if (auto* targetHealth = target->GetComponent<HealthComponent>()) {
        ENGINE_DEBUG("Enemy '{}' hit '{}' (dmg={:.1f})", go->GetName(), target->GetName(), m_Stats.Damage);
        DamageEvent evt;
        evt.Amount = m_Stats.Damage;
        evt.Source = go;
        targetHealth->ApplyDamage(evt);
    }
}

void EnemyAIController::SpawnLandingIndicator(Engine::Scene& scene, const glm::vec2& spotXZ) {
    ENGINE_TRACE_FUNC();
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
        ENGINE_WARN("Landing ring pool '{}' exhausted; falling back to CreateGameObject", kRingPool);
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
    ENGINE_DEBUG("Spawned landing indicator at ({:.2f}, {:.2f})", spotXZ.x, spotXZ.y);
}

void EnemyAIController::CleanupLandingIndicator() {
    if (m_LandingIndicator) {
        ENGINE_DEBUG("Enemy '{}' releasing landing indicator",
                     GetGameObject() ? GetGameObject()->GetName() : "<null>");
        if (!m_LandingIndicator->IsDestroyed() && !m_LandingIndicator->IsPendingDestroy()) {
            if (auto* scene = m_LandingIndicator->GetScene()) {
                scene->ReleaseToPool(m_LandingIndicator);
            }
        }
        m_LandingIndicator = nullptr;
    }
}

void EnemyAIController::OnEnemyKilled() {
    ENGINE_TRACE_FUNC();
    if (m_JackpotDropped) {
        return;
    }
    m_JackpotDropped = true;
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!go || !scene) {
        ENGINE_ERROR("EnemyAIController::OnEnemyKilled aborted: missing GameObject or Scene");
        return;
    }
    ENGINE_DEBUG("Enemy '{}' ('{}') killed; invoking archetype OnKilled", go->GetName(), m_ConfiguredId);
    ActiveArchetype().OnKilled(*scene, go->GetTransform()->GetWorldPosition());
}

float EnemyAIController::GetSteeringTimer() const noexcept {
    return m_SteeringTimer;
}

} // namespace Sandbox
