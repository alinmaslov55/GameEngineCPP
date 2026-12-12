#include "Scripts/Enemies/WaveDirectorComponent.h"

#include "Scripts/Enemies/EnemyAIController.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Utils/SceneContext.h"

#include <Engine/Physics/Components/PhysicsComponents.h>
#include <Engine/Physics/PhysicsLayer.h>
#include <Engine/Renderer/SpriteRenderer.h>
#include <Engine/Scene/Components/LightComponents.h>
#include <Engine/Scene/EntityPoolManager.h>
#include <Engine/Scene/ECS/EntityTag.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Prefab.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Utils/Logger.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace Sandbox {

void WaveDirectorComponent::Awake() {
    ENGINE_TRACE_FUNC();
    m_Rng.Seed(RunSessionManager::Get().ActiveRunSeed ^ 0xA511E9B3ULL);
    ENGINE_DEBUG("WaveDirectorComponent::Awake seeded RNG");
}

void WaveDirectorComponent::Start() {
    ENGINE_TRACE_FUNC();
    m_Rng.Seed(RunSessionManager::Get().ActiveRunSeed ^ 0xA511E9B3ULL);
    EnsureDefaultPhaseConfigs();
    PrewarmPools();
    ENGINE_INFO("WaveDirectorComponent started (EndlessMode={}, MaxActiveEnemies={})",
                EndlessMode, MaxActiveEnemies);
}

const std::vector<NightPhaseConfig>& WaveDirectorComponent::GetPhaseConfigs() {
    EnsureDefaultPhaseConfigs();
    return m_PhaseConfigs;
}

void WaveDirectorComponent::SetPhaseConfigs(std::vector<NightPhaseConfig> configs) {
    ENGINE_TRACE_FUNC();
    m_PhaseConfigs = std::move(configs);
    m_PhaseConfigsInitialized = true;
    ENGINE_INFO("WaveDirector phase configs updated ({} phases)", m_PhaseConfigs.size());
}

Engine::GameObject* WaveDirectorComponent::GetActiveBoss() const noexcept {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return nullptr;
    }
    for (const uint64_t uuid : m_ActiveBossUUIDs) {
        if (auto* boss = scene->FindGameObjectByUUID(uuid)) {
            if (!boss->IsPendingDestroy() && boss->IsActive()) {
                if (auto* health = boss->GetComponent<HealthComponent>(); !health || health->IsAlive()) {
                    return boss;
                }
            }
        }
    }
    return nullptr;
}

size_t WaveDirectorComponent::GetActiveBossCount() const noexcept {
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        return 0u;
    }
    size_t count = 0u;
    for (const uint64_t uuid : m_ActiveBossUUIDs) {
        if (auto* boss = scene->FindGameObjectByUUID(uuid)) {
            if (!boss->IsPendingDestroy() && boss->IsActive()) {
                if (auto* health = boss->GetComponent<HealthComponent>(); !health || health->IsAlive()) {
                    ++count;
                }
            }
        }
    }
    return count;
}

void WaveDirectorComponent::AdvanceClockForTest(float elapsedSeconds) {
    ENGINE_TRACE_FUNC();
    m_ElapsedSec = std::max(0.0f, elapsedSeconds);
    ENGINE_DEBUG("WaveDirector AdvanceClockForTest -> {:.2f}s", m_ElapsedSec);
    EvaluatePhaseAndMood();
}

void WaveDirectorComponent::RestoreClockState(float elapsedSeconds, uint32_t waveIndex) {
    ENGINE_TRACE_FUNC();
    EnsureDefaultPhaseConfigs();
    m_ElapsedSec = std::max(0.0f, elapsedSeconds);
    m_EnteredPhasesMask = 0u;
    for (uint32_t p = 0; p < waveIndex && p < 31u; ++p) {
        m_EnteredPhasesMask |= (1u << p);
    }
    ENGINE_INFO("WaveDirector restoring clock state (elapsed={:.2f}s, waveIndex={})", m_ElapsedSec, waveIndex);
    EvaluatePhaseAndMood(false);
}

Engine::GameObject* WaveDirectorComponent::SpawnPooledEnemy(const std::string& enemyId) {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_ERROR("WaveDirector::SpawnPooledEnemy('{}') aborted: missing Scene", enemyId);
        return nullptr;
    }
    PrewarmPools();

    const auto it = m_Prefabs.find(enemyId);
    if (it == m_Prefabs.end() || !it->second) {
        ENGINE_ERROR("WaveDirector::SpawnPooledEnemy unknown enemyId '{}'", enemyId);
        return nullptr;
    }

    glm::vec3 playerPos{ 0.0f };
    if (auto* player = SceneContext::GetPlayer(*scene)) {
        playerPos = player->GetTransform()->GetWorldPosition();
    }

    const glm::vec3 spawnPos = FindDarkSpawnPoint(*scene, { playerPos.x, playerPos.z });
    const std::string poolKey = "pool_" + enemyId;
    Engine::GameObject* spawned = scene->GetPoolManager().AcquirePooled(poolKey, *it->second, spawnPos);
    if (!spawned) {
        ENGINE_ERROR("WaveDirector failed to acquire pooled enemy '{}' from '{}'", enemyId, poolKey);
        return nullptr;
    }

    auto* ai = spawned->GetComponent<EnemyAIController>();
    if (!ai) {
        ai = spawned->AddComponent<EnemyAIController>();
        ai->ConfigureArchetype(enemyId);
    } else if (ai->EnemyId != enemyId) {
        ai->ConfigureArchetype(enemyId);
    }

    if (auto* health = spawned->GetComponent<HealthComponent>()) {
        health->PoolKey = poolKey;
        health->DestroyOnDeath = false;
    }

    ++m_TotalSpawned;
    if (enemyId == "enemy_wendigo") {
        const uint64_t bossUuid = spawned->GetUUID();
        if (std::find(m_ActiveBossUUIDs.begin(), m_ActiveBossUUIDs.end(), bossUuid) == m_ActiveBossUUIDs.end()) {
            m_ActiveBossUUIDs.push_back(bossUuid);
        }
        ENGINE_INFO("Boss summoned: '{}' (UUID={}, activeBosses={}) at ({:.2f}, {:.2f})",
                    enemyId, bossUuid, m_ActiveBossUUIDs.size(), spawnPos.x, spawnPos.z);
    } else {
        ENGINE_DEBUG("Spawned enemy '{}' (totalSpawned={}) at ({:.2f}, {:.2f})",
                     enemyId, m_TotalSpawned, spawnPos.x, spawnPos.z);
    }
    return spawned;
}

void WaveDirectorComponent::Update(float deltaTime) {
    if (!std::isfinite(deltaTime)) {
        ENGINE_WARN("WaveDirectorComponent::Update received non-finite deltaTime");
        return;
    }
    if (deltaTime <= 0.0f || m_Victory) {
        return;
    }

    if (!m_ActiveBossUUIDs.empty()) {
        if (auto* go = GetGameObject()) {
            if (auto* scene = go->GetScene()) {
                std::erase_if(m_ActiveBossUUIDs, [scene](uint64_t uuid) {
                    auto* boss = scene->FindGameObjectByUUID(uuid);
                    if (!boss || boss->IsPendingDestroy() || !boss->IsActive()) {
                        ENGINE_INFO("Tracked boss (UUID={}) removed from active list", uuid);
                        return true;
                    }
                    if (auto* health = boss->GetComponent<HealthComponent>()) {
                        if (!health->IsAlive()) {
                            ENGINE_INFO("Tracked boss '{}' (UUID={}) defeated", boss->GetName(), uuid);
                            return true;
                        }
                        return false;
                    }
                    return false;
                });
            }
        }
    }

    m_ElapsedSec += deltaTime;
    EvaluatePhaseAndMood();
    if (m_Victory) {
        return;
    }

    m_SpawnTimer -= deltaTime;
    if (m_SpawnTimer <= 0.0f) {
        SpawnWaveTick();
    }
}

void WaveDirectorComponent::PrewarmPools() {
    if (m_PoolsPrewarmed) {
        return;
    }
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_ERROR("WaveDirector::PrewarmPools aborted: missing Scene");
        return;
    }
    m_PoolsPrewarmed = true;

    auto makePrefab = [](const char* name, float radius) {
        nlohmann::json entityJson = {
            { "UUID", 1 },
            { "Name", name },
            { "Tag", "Enemy" },
            { "LayerMask", Engine::EntityLayer::Enemy },
            { "ParentUUID", 0 },
            { "Components", {
                { "Transform", {
                    { "Position", { 0.0f, 0.0f, 0.0f } },
                    { "Rotation", { 0.0f, 0.0f, 0.0f } },
                    { "Scale", { 1.15f, 1.35f, 1.0f } }
                } },
                { "SpriteRenderer", {
                    { "Color", { 1.0f, 1.0f, 1.0f, 1.0f } },
                    { "AlphaCutoff", 0.18f },
                    { "CastShadows", true },
                    { "ReceiveLighting", true }
                } },
                { "Rigidbody2D", {
                    { "BodyType", static_cast<int>(Engine::Rigidbody2D::BodyType::Dynamic) },
                    { "UseGravityY", true },
                    { "LinearDamping", 4.0f }
                } },
                { "CircleCollider2D", {
                    { "Radius", radius },
                    { "CategoryBits", Engine::PhysicsLayer::Enemy },
                    { "MaskBits", Engine::PhysicsLayer::All }
                } }
            } }
        };
        return std::make_shared<Engine::Prefab>(std::move(entityJson));
    };

    m_Prefabs["enemy_ghoul"] = makePrefab("Flesheater Ghoul", 0.40f);
    m_Prefabs["enemy_thrall"] = makePrefab("Rotting Thrall", 0.45f);
    m_Prefabs["enemy_jiangshi"] = makePrefab("Hopping Jiangshi", 0.42f);
    m_Prefabs["enemy_wisp"] = makePrefab("Blight Wisp", 0.35f);
    m_Prefabs["enemy_wendigo"] = makePrefab("Apex Wendigo", 0.60f);

    auto& poolMgr = scene->GetPoolManager();
    poolMgr.PrewarmPool("pool_enemy_ghoul", *m_Prefabs["enemy_ghoul"], 6u);
    poolMgr.PrewarmPool("pool_enemy_thrall", *m_Prefabs["enemy_thrall"], 4u);
    poolMgr.PrewarmPool("pool_enemy_jiangshi", *m_Prefabs["enemy_jiangshi"], 4u);
    poolMgr.PrewarmPool("pool_enemy_wisp", *m_Prefabs["enemy_wisp"], 4u);
    poolMgr.PrewarmPool("pool_enemy_wendigo", *m_Prefabs["enemy_wendigo"], 2u);
    ENGINE_INFO("WaveDirector prewarmed enemy pools (ghoul=6, thrall=4, jiangshi=4, wisp=4, wendigo=2)");
}

void WaveDirectorComponent::EvaluatePhaseAndMood(bool allowAutosave) {
    EnsureDefaultPhaseConfigs();
    const NightPhaseConfig* targetCfg = &m_PhaseConfigs.front();
    for (const auto& cfg : m_PhaseConfigs) {
        if (EndlessMode && cfg.TriggersDawnVictory) {
            continue;
        }
        if (m_ElapsedSec >= cfg.StartTimeSec && cfg.StartTimeSec >= targetCfg->StartTimeSec) {
            targetCfg = &cfg;
        }
    }

    if (targetCfg->Phase != m_Phase) {
        m_Phase = targetCfg->Phase;
        OnPhaseEntered(*targetCfg, allowAutosave);
    }
}

void WaveDirectorComponent::OnPhaseEntered(const NightPhaseConfig& cfg, bool allowAutosave) {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_ERROR("WaveDirector::OnPhaseEntered aborted: missing Scene");
        return;
    }

    Engine::DirectionalLightComponent* moon = FindMoonLight(*scene);
    if (!moon) {
        ENGINE_WARN("WaveDirector::OnPhaseEntered: no DirectionalLightComponent (moon) found in scene");
    }
    ENGINE_INFO("Night phase entered: {} (elapsed={:.1f}s, sun={:.2f}, ambient={:.2f})",
                static_cast<int>(cfg.Phase), m_ElapsedSec, cfg.SunIntensity, cfg.AmbientIntensity);
    if (cfg.TriggersDawnVictory) {
        TriggerDawnBreak(*scene, moon);
        return;
    }

    if (moon) {
        moon->SunIntensity = cfg.SunIntensity;
        moon->AmbientIntensity = cfg.AmbientIntensity;
        if (cfg.OverrideSunColor) {
            moon->SunColor = cfg.SunColor;
        }
    }

    const uint32_t phaseBit = 1u << static_cast<uint8_t>(cfg.Phase);
    if ((m_EnteredPhasesMask & phaseBit) == 0u) {
        m_EnteredPhasesMask |= phaseBit;
        for (const char* enemyId : cfg.OnEnterGuaranteedSpawns) {
            if (enemyId) {
                ENGINE_INFO("Spawning phase {} guaranteed enemy '{}'", static_cast<int>(cfg.Phase), enemyId);
                SpawnPooledEnemy(enemyId);
            }
        }
        if (allowAutosave && cfg.Phase != NightPhase::Dusk) {
            ENGINE_DEBUG("Triggering milestone autosave for phase {}", static_cast<int>(cfg.Phase));
            RunSessionManager::Get().AutosaveMilestone(scene);
        }
    }
}

void WaveDirectorComponent::TriggerDawnBreak(Engine::Scene& scene, Engine::DirectionalLightComponent* moon) {
    ENGINE_TRACE_FUNC();
    m_Victory = true;
    if (moon) {
        moon->SunColor = { 1.0f, 0.88f, 0.56f };
        moon->SunIntensity = 1.15f;
        moon->AmbientColor = { 0.62f, 0.58f, 0.52f };
        moon->AmbientIntensity = 0.65f;
    }

    // Dissolve remaining shadows to ash
    m_EnemyScratch.clear();
    scene.FindGameObjectsWithTag(Engine::EntityTag::Enemy, m_EnemyScratch);
    ENGINE_INFO("DawnBreak victory triggered! Dissolving {} remaining enemies", m_EnemyScratch.size());
    for (Engine::GameObject* enemy : m_EnemyScratch) {
        if (!enemy || enemy->IsPendingDestroy()) {
            continue;
        }
        if (auto* health = enemy->GetComponent<HealthComponent>()) {
            DamageEvent dawn;
            dawn.Amount = 9999.0f;
            dawn.IsRadiant = true;
            dawn.BypassInvuln = true;
            health->ApplyDamage(dawn);
        } else {
            scene.DestroyGameObject(enemy);
        }
    }

    if (OnDawnVictory) {
        OnDawnVictory();
    }
}

void WaveDirectorComponent::SpawnWaveTick() {
    ENGINE_TRACE_FUNC();
    auto* go = GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    if (!scene) {
        ENGINE_ERROR("WaveDirector::SpawnWaveTick aborted: missing Scene");
        return;
    }

    m_EnemyScratch.clear();
    scene->FindGameObjectsWithTag(Engine::EntityTag::Enemy, m_EnemyScratch);
    const size_t activeCount = m_EnemyScratch.size();
    if (activeCount >= MaxActiveEnemies) {
        ENGINE_DEBUG("WaveDirector spawn tick deferred: activeCount={} >= MaxActiveEnemies={}",
                     activeCount, MaxActiveEnemies);
        m_SpawnTimer = 1.5f;
        return;
    }

    EnsureDefaultPhaseConfigs();
    const NightPhaseConfig* cfg = FindPhaseConfig(m_Phase);
    if (!cfg || cfg->WeightedPool.empty()) {
        ENGINE_WARN("WaveDirector::SpawnWaveTick skipped: missing config or empty pool for phase {}",
                    static_cast<int>(m_Phase));
        return;
    }

    m_SpawnTimer = cfg->SpawnIntervalSec;
    uint32_t totalWeight = 0u;
    for (const auto& entry : cfg->WeightedPool) {
        totalWeight += entry.Weight;
    }
    if (totalWeight == 0u) {
        ENGINE_WARN("WaveDirector::SpawnWaveTick skipped: totalWeight == 0 for phase {}",
                    static_cast<int>(m_Phase));
        return;
    }

    ENGINE_DEBUG("WaveDirector spawn tick: phase={}, active={}, count={}, nextIn={:.2f}s",
                 static_cast<int>(m_Phase), activeCount, cfg->SpawnsPerTick, m_SpawnTimer);
    for (int i = 0; i < cfg->SpawnsPerTick; ++i) {
        uint32_t roll = NextRand() % totalWeight;
        const char* chosen = cfg->WeightedPool.front().EnemyId;
        for (const auto& entry : cfg->WeightedPool) {
            if (roll < entry.Weight) {
                chosen = entry.EnemyId;
                break;
            }
            roll -= entry.Weight;
        }
        SpawnPooledEnemy(chosen);
    }

    if (cfg->BonusEnemyId && cfg->BonusSpawnPct > 0u && (NextRand() % 100u) < cfg->BonusSpawnPct) {
        SpawnPooledEnemy(cfg->BonusEnemyId);
    }
}

void WaveDirectorComponent::EnsureDefaultPhaseConfigs() {
    if (m_PhaseConfigsInitialized && !m_PhaseConfigs.empty()) {
        return;
    }
    m_PhaseConfigsInitialized = true;
    m_PhaseConfigs = {
        NightPhaseConfig{
            .Phase = NightPhase::Dusk,
            .StartTimeSec = 0.0f,
            .SunIntensity = 0.25f,
            .AmbientIntensity = 0.22f,
            .SpawnIntervalSec = 4.2f,
            .SpawnsPerTick = 1,
            .BonusSpawnPct = 35u,
            .BonusEnemyId = "enemy_ghoul",
            .WeightedPool = { { "enemy_ghoul", 70u }, { "enemy_thrall", 30u } }
        },
        NightPhaseConfig{
            .Phase = NightPhase::DeepNight,
            .StartTimeSec = kDuskEndSec,
            .SunIntensity = 0.14f,
            .AmbientIntensity = 0.15f,
            .SpawnIntervalSec = 3.2f,
            .SpawnsPerTick = 1,
            .WeightedPool = {
                { "enemy_ghoul", 40u },
                { "enemy_thrall", 25u },
                { "enemy_jiangshi", 20u },
                { "enemy_wisp", 15u }
            }
        },
        NightPhaseConfig{
            .Phase = NightPhase::UmbralSurge,
            .StartTimeSec = kDeepNightEndSec,
            .SunIntensity = 0.10f,
            .AmbientIntensity = 0.12f,
            .SpawnIntervalSec = 2.4f,
            .SpawnsPerTick = 2,
            .WeightedPool = {
                { "enemy_ghoul", 25u },
                { "enemy_jiangshi", 25u },
                { "enemy_thrall", 22u },
                { "enemy_wisp", 28u }
            },
            .OnEnterGuaranteedSpawns = { "enemy_wendigo" }
        },
        NightPhaseConfig{
            .Phase = NightPhase::EclipseClimax,
            .StartTimeSec = kUmbralSurgeEndSec,
            .SunIntensity = 0.06f,
            .AmbientIntensity = 0.12f,
            .OverrideSunColor = true,
            .SunColor = { 0.58f, 0.24f, 0.42f },
            .SpawnIntervalSec = 1.8f,
            .SpawnsPerTick = 2,
            .WeightedPool = {
                { "enemy_jiangshi", 20u },
                { "enemy_ghoul", 30u },
                { "enemy_wisp", 25u },
                { "enemy_thrall", 25u }
            },
            .OnEnterGuaranteedSpawns = { "enemy_wendigo", "enemy_wendigo", "enemy_jiangshi" }
        },
        NightPhaseConfig{
            .Phase = NightPhase::DawnBreak,
            .StartTimeSec = kDawnBreakSec,
            .TriggersDawnVictory = true
        }
    };
    ENGINE_DEBUG("Initialized {} default WaveDirector night phase configs", m_PhaseConfigs.size());
}

const NightPhaseConfig* WaveDirectorComponent::FindPhaseConfig(NightPhase phase) const noexcept {
    for (const auto& cfg : m_PhaseConfigs) {
        if (cfg.Phase == phase) {
            return &cfg;
        }
    }
    return nullptr;
}

glm::vec3 WaveDirectorComponent::FindDarkSpawnPoint(const Engine::Scene& scene, const glm::vec2& playerXZ) {
    constexpr int kCandidates = 12;
    const float baseAngle = static_cast<float>(NextRand() % 360u) * 0.0174532925f;
    const float minR = std::max(6.0f, SpawnMinRadius);
    const float maxR = std::max(minR + 1.0f, SpawnMaxRadius);

    glm::vec2 bestPos = playerXZ + glm::vec2(std::cos(baseAngle) * minR, std::sin(baseAngle) * minR);
    float lowestLum = 999.0f;

    for (int i = 0; i < kCandidates; ++i) {
        const float angle = baseAngle + (6.2831853f * static_cast<float>(i)) / static_cast<float>(kCandidates);
        const float frac = static_cast<float>(NextRand() % 100u) / 100.0f;
        const float radius = minR + (maxR - minR) * frac;
        const glm::vec2 candidate{ playerXZ.x + std::cos(angle) * radius,
                                   playerXZ.y + std::sin(angle) * radius };

        const auto illum = scene.EvaluateIlluminationAtXZ(candidate);
        if (!illum.IsInSafeLight(0.05f)) {
            return { candidate.x, 0.0f, candidate.y };
        }
        if (illum.SafeIntensity < lowestLum) {
            lowestLum = illum.SafeIntensity;
            bestPos = candidate;
        }
    }
    ENGINE_DEBUG("FindDarkSpawnPoint found no dark spot; using lowest illumination ({:.3f}) at ({:.2f}, {:.2f})",
                 lowestLum, bestPos.x, bestPos.y);
    return { bestPos.x, 0.0f, bestPos.y };
}

Engine::DirectionalLightComponent* WaveDirectorComponent::FindMoonLight(Engine::Scene& scene) noexcept {
    for (const auto& goPtr : scene.GetGameObjects()) {
        if (goPtr && !goPtr->IsPendingDestroy()) {
            if (auto* dl = goPtr->GetComponent<Engine::DirectionalLightComponent>()) {
                return dl;
            }
        }
    }
    return nullptr;
}

uint32_t WaveDirectorComponent::NextRand() noexcept {
    return m_Rng.NextU32();
}

float WaveDirectorComponent::GetElapsedSeconds() const noexcept {
    return m_ElapsedSec;
}

NightPhase WaveDirectorComponent::GetCurrentPhase() const noexcept {
    return m_Phase;
}

bool WaveDirectorComponent::IsVictory() const noexcept {
    return m_Victory;
}

uint32_t WaveDirectorComponent::GetTotalSpawned() const noexcept {
    return m_TotalSpawned;
}

} // namespace Sandbox
