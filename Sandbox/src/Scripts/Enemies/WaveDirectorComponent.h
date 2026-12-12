#ifndef SANDBOX_WAVE_DIRECTOR_COMPONENT_H
#define SANDBOX_WAVE_DIRECTOR_COMPONENT_H

#include "Scripts/Utils/SplitMixRng.h"

#include <Engine/Scene/ECS/Component.h>
#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine {
class DirectionalLightComponent;
class GameObject;
class Prefab;
class Scene;
} // namespace Engine

namespace Sandbox {

enum class NightPhase : uint8_t {
    Dusk = 0,          // 0:00 - 1:15 (0s .. 75s)
    DeepNight = 1,     // 1:15 - 2:45 (75s .. 165s)
    UmbralSurge = 2,   // 2:45 - 4:15 (165s .. 255s)
    EclipseClimax = 3, // 4:15 - 5:00 (255s .. 300s)
    DawnBreak = 4      // >= 5:00 (300s+)
};

struct WaveEnemyEntry {
    const char* EnemyId = "enemy_ghoul";
    uint32_t Weight = 1;
};

struct NightPhaseConfig {
    NightPhase Phase = NightPhase::Dusk;
    float StartTimeSec = 0.0f;
    float SunIntensity = 0.25f;
    float AmbientIntensity = 0.22f;
    bool OverrideSunColor = false;
    glm::vec3 SunColor = { 0.42f, 0.50f, 0.78f };
    float SpawnIntervalSec = 4.2f;
    int SpawnsPerTick = 1;
    uint32_t BonusSpawnPct = 0;
    const char* BonusEnemyId = nullptr;
    std::vector<WaveEnemyEntry> WeightedPool;
    std::vector<const char*> OnEnterGuaranteedSpawns;
    bool TriggersDawnVictory = false;
};

class WaveDirectorComponent final : public Engine::Component {
public:
    static constexpr float kDuskEndSec = 75.0f;
    static constexpr float kDeepNightEndSec = 165.0f;
    static constexpr float kUmbralSurgeEndSec = 255.0f;
    static constexpr float kDawnBreakSec = 300.0f;

    bool EndlessMode = false;
    float SpawnMinRadius = 11.5f;
    float SpawnMaxRadius = 15.5f;
    uint32_t MaxActiveEnemies = 28;
    std::function<void()> OnDawnVictory;

    void Awake() override;
    void Start() override;

    [[nodiscard]] const std::vector<NightPhaseConfig>& GetPhaseConfigs();
    void SetPhaseConfigs(std::vector<NightPhaseConfig> configs);

    [[nodiscard]] float GetElapsedSeconds() const noexcept;
    [[nodiscard]] NightPhase GetCurrentPhase() const noexcept;
    [[nodiscard]] bool IsVictory() const noexcept;
    [[nodiscard]] uint32_t GetTotalSpawned() const noexcept;
    [[nodiscard]] Engine::GameObject* GetActiveBoss() const noexcept;
    [[nodiscard]] size_t GetActiveBossCount() const noexcept;

    void AdvanceClockForTest(float elapsedSeconds);
    void RestoreClockState(float elapsedSeconds, uint32_t waveIndex);
    Engine::GameObject* SpawnPooledEnemy(const std::string& enemyId);
    void Update(float deltaTime) override;

private:
    void PrewarmPools();
    void EvaluatePhaseAndMood(bool allowAutosave = true);
    void OnPhaseEntered(const NightPhaseConfig& cfg, bool allowAutosave = true);
    void TriggerDawnBreak(Engine::Scene& scene, Engine::DirectionalLightComponent* moon);
    void SpawnWaveTick();
    void EnsureDefaultPhaseConfigs();
    [[nodiscard]] const NightPhaseConfig* FindPhaseConfig(NightPhase phase) const noexcept;
    [[nodiscard]] glm::vec3 FindDarkSpawnPoint(const Engine::Scene& scene, const glm::vec2& playerXZ);
    [[nodiscard]] static Engine::DirectionalLightComponent* FindMoonLight(Engine::Scene& scene) noexcept;
    uint32_t NextRand() noexcept;

    NightPhase m_Phase = NightPhase::Dusk;
    float m_ElapsedSec = 0.0f;
    float m_SpawnTimer = 1.5f;
    bool m_PoolsPrewarmed = false;
    bool m_PhaseConfigsInitialized = false;
    uint32_t m_EnteredPhasesMask = 0u;
    bool m_Victory = false;
    uint32_t m_TotalSpawned = 0;
    SplitMixRng m_Rng{ 0xA511E9B3ULL };
    std::vector<NightPhaseConfig> m_PhaseConfigs;
    std::vector<uint64_t> m_ActiveBossUUIDs;
    std::vector<Engine::GameObject*> m_EnemyScratch;
    std::unordered_map<std::string, std::shared_ptr<Engine::Prefab>> m_Prefabs;
};

} // namespace Sandbox

#endif // SANDBOX_WAVE_DIRECTOR_COMPONENT_H
