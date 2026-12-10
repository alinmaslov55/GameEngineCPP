#ifndef SANDBOX_RUN_SESSION_MANAGER_H
#define SANDBOX_RUN_SESSION_MANAGER_H

#include <Engine/Data/SaveManager.h>

#include <cstdint>
#include <string>

namespace Engine {
class GameObject;
class Scene;
struct RootDefinition;
} // namespace Engine

namespace Sandbox {

class RunSessionManager {
public:
    static RunSessionManager& Get() noexcept;

    Engine::PlayerProfileData Profile;
    uint32_t SlotIndex = 0;
    std::string SelectedWeaponId = "weapon_maul_t1";
    std::string SelectedRuneId = "rune_ignite";
    uint64_t NextRunSeed = 42ULL;
    uint64_t ActiveRunSeed = 42ULL;

    // Active-run telemetry
    uint32_t EnemiesSlain = 0;
    uint32_t DominoKills = 0;
    float LastSurvivalSeconds = 0.0f;
    uint64_t LastAshesEarned = 0;
    bool LastVictory = false;

    void ResetRunTelemetry() noexcept;
    bool LoadOrCreateProfile(uint32_t slot = 0);
    bool SaveProfile() const;

    [[nodiscard]] uint32_t GetRootRank(const std::string& rootId) const noexcept;
    [[nodiscard]] static uint64_t ComputeRootNextRankCost(const Engine::RootDefinition& def, uint32_t currentRank) noexcept;
    bool PurchaseRootRank(const std::string& rootId);
    void ApplyRootUpgradesToPlayer(Engine::GameObject& player) const;
    bool CaptureActiveRunSnapshot(Engine::Scene& runScene);
    bool RestoreActiveRunSnapshot(Engine::Scene& runScene);
    void BankRunSummary(float survivalSeconds, uint32_t enemiesSlain, uint32_t dominoKills, uint64_t ashesEarned, bool victory);

private:
    RunSessionManager() = default;

    static bool ResolveRootDef(const std::string& rootId, Engine::RootDefinition& outDef);
};

} // namespace Sandbox

#endif // SANDBOX_RUN_SESSION_MANAGER_H
