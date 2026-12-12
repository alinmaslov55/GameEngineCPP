#ifndef SANDBOX_RUN_SESSION_MANAGER_H
#define SANDBOX_RUN_SESSION_MANAGER_H

#include <Engine/Data/SaveManager.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace Engine {
class GameObject;
class Scene;
struct RootDefinition;
} // namespace Engine

namespace Sandbox {

class RunSessionManager {
public:
    static constexpr uint32_t kMaxSaveSlots = 3;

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

    bool StartNewGame(uint32_t slotIndex, std::string_view profileName = "", float fadeSeconds = 0.35f);
    [[nodiscard]] int32_t ResolveContinueSlot() const;
    [[nodiscard]] bool CanContinue() const;
    bool ContinueGame(float fadeSeconds = 0.35f);
    bool LoadSlotAndEnter(uint32_t slotIndex, float fadeSeconds = 0.35f);
    bool SaveCurrentGame(Engine::Scene* activeScene);
    bool SaveCurrentGameToSlot(uint32_t slotIndex, Engine::Scene* activeScene);
    bool AutosaveMilestone(Engine::Scene* activeScene, bool showPulse = true);
    void NotifyReturningToSanctuaryFromRun() noexcept;
    [[nodiscard]] bool ConsumeReturningToSanctuaryFlag() noexcept;
    bool DeleteSlot(uint32_t slotIndex);

    static void FlushUserSettings();
    static void ResetAudioAndInputPauseState() noexcept;
    bool SaveAndExitToMenu(Engine::Scene* activeScene, bool saveGame = true, float fadeSeconds = 0.35f);
    void SaveAndExitToDesktop(Engine::Scene* activeScene,
                              bool saveGame = true,
                              const std::function<void()>& onQuitOverride = {});

    [[nodiscard]] uint32_t GetRootRank(const std::string& rootId) const noexcept;
    [[nodiscard]] static uint64_t ComputeRootNextRankCost(const Engine::RootDefinition& def, uint32_t currentRank) noexcept;
    bool PurchaseRootRank(const std::string& rootId);
    void ApplyRootUpgradesToPlayer(Engine::GameObject& player) const;
    bool CaptureActiveRunSnapshot(Engine::Scene& runScene);
    bool RestoreActiveRunSnapshot(Engine::Scene& runScene);
    void BankRunSummary(float survivalSeconds, uint32_t enemiesSlain, uint32_t dominoKills, uint64_t ashesEarned, bool victory);

private:
    RunSessionManager() = default;

    void ResetPlaytimeAnchor() noexcept;
    void SyncPlaytimeAndTimestamp() noexcept;
    static void PersistLastPlayedSlotIndex(int32_t slotIndex);
    static void ResetTransientMenusAndPauseState() noexcept;
    [[nodiscard]] static bool IsActiveRunScene(const Engine::Scene* scene);
    static bool ResolveRootDef(const std::string& rootId, Engine::RootDefinition& outDef);

    std::chrono::steady_clock::time_point m_PlaytimeAnchor{};
    bool m_HasPlaytimeAnchor = false;
    bool m_PendingSanctuaryReturnAutosave = false;
};

} // namespace Sandbox

#endif // SANDBOX_RUN_SESSION_MANAGER_H
