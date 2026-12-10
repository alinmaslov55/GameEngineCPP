#include "Scripts/Progression/RunSessionManager.h"

#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Player/StatModifierRegistry.h"
#include "Scripts/Weapons/WeaponController.h"

#include <Engine/Data/GameplayData.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Scene/ECS/GameObject.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace Sandbox {

RunSessionManager& RunSessionManager::Get() noexcept {
    static RunSessionManager s_Instance;
    return s_Instance;
}

void RunSessionManager::ResetRunTelemetry() noexcept {
    EnemiesSlain = 0;
    DominoKills = 0;
    LastSurvivalSeconds = 0.0f;
    LastAshesEarned = 0;
    LastVictory = false;
}

bool RunSessionManager::LoadOrCreateProfile(uint32_t slot) {
    SlotIndex = slot;
    Engine::UserSettingsData userSettings;
    const bool hasGlobalSettings = Engine::SaveManager::LoadUserSettings(userSettings);

    Engine::PlayerProfileData loaded;
    if (Engine::SaveManager::LoadProfile(slot, loaded)) {
        Profile = std::move(loaded);
        if (Profile.ProfileName.empty()) {
            Profile.ProfileName = "Slot " + std::to_string(slot + 1);
        }
        if (!Profile.SelectedWeaponId.empty()) {
            SelectedWeaponId = Profile.SelectedWeaponId;
        }
        if (!Profile.SelectedRuneId.empty()) {
            SelectedRuneId = Profile.SelectedRuneId;
        }
        if (Profile.NextRunSeed > 0ULL) {
            NextRunSeed = Profile.NextRunSeed;
        }

        if (hasGlobalSettings) {
            Engine::SaveManager::ApplyUserSettings(userSettings);
        } else {
            Engine::SaveManager::ApplyAudioAndVideoSettings(Profile);
        }
        return true;
    }

    Profile = Engine::PlayerProfileData{};
    Profile.ProfileName = "Slot " + std::to_string(slot + 1);
    SelectedWeaponId = Profile.SelectedWeaponId;
    SelectedRuneId = Profile.SelectedRuneId;
    NextRunSeed = Profile.NextRunSeed;
    if (hasGlobalSettings) {
        Engine::SaveManager::ApplyUserSettings(userSettings);
    }
    Engine::SaveManager::SaveProfileAtomic(slot, Profile);
    return false;
}

bool RunSessionManager::SaveProfile() const {
    return Engine::SaveManager::SaveProfileAtomic(SlotIndex, Profile);
}

uint32_t RunSessionManager::GetRootRank(const std::string& rootId) const noexcept {
    const auto it = Profile.UnlockedRootRanks.find(rootId);
    return (it != Profile.UnlockedRootRanks.end()) ? it->second : 0u;
}

uint64_t RunSessionManager::ComputeRootNextRankCost(const Engine::RootDefinition& def, uint32_t currentRank) noexcept {
    const double mult = std::pow(static_cast<double>(std::max(1.0f, def.CostMultiplier)),
                                 static_cast<double>(currentRank));
    return static_cast<uint64_t>(std::llround(static_cast<double>(def.BaseCostAshes) * mult));
}

bool RunSessionManager::PurchaseRootRank(const std::string& rootId) {
    Engine::RootDefinition def;
    if (!ResolveRootDef(rootId, def)) {
        return false;
    }
    const uint32_t rank = GetRootRank(rootId);
    if (rank >= std::max(1u, def.MaxRank)) {
        return false;
    }
    const uint64_t cost = ComputeRootNextRankCost(def, rank);
    if (Profile.BankedAshes < cost) {
        return false;
    }
    Profile.BankedAshes -= cost;
    Profile.UnlockedRootRanks[rootId] = rank + 1u;
    SaveProfile();
    return true;
}

void RunSessionManager::ApplyRootUpgradesToPlayer(Engine::GameObject& player) const {
    auto* weapon = player.GetComponent<WeaponController>();
    auto* runeCaster = player.GetComponent<RuneCasterComponent>();

    if (weapon && !SelectedWeaponId.empty()) {
        weapon->EquipWeapon(SelectedWeaponId);
    }
    if (runeCaster && !SelectedRuneId.empty()) {
        runeCaster->EquipRune(SelectedRuneId);
    }

    for (const auto& [rootId, rank] : Profile.UnlockedRootRanks) {
        if (rank == 0u) {
            continue;
        }
        Engine::RootDefinition def;
        if (!ResolveRootDef(rootId, def)) {
            continue;
        }
        const float bonus = def.ModifierPerRank * static_cast<float>(rank);
        Sandbox::StatModifierRegistry::Apply(player, def.StatModifier, bonus, StatLayer::Permanent);
    }
}

void RunSessionManager::BankRunSummary(float survivalSeconds, uint32_t enemiesSlain, uint32_t dominoKills, uint64_t ashesEarned, bool victory) {
    LastSurvivalSeconds = std::max(0.0f, survivalSeconds);
    EnemiesSlain = enemiesSlain;
    DominoKills = dominoKills;
    LastAshesEarned = ashesEarned;
    LastVictory = victory;

    Profile.TotalRuns += 1u;
    Profile.BankedAshes += ashesEarned;
    const uint32_t secInt = static_cast<uint32_t>(std::floor(LastSurvivalSeconds));
    Profile.BestSurvivalSeconds = std::max(Profile.BestSurvivalSeconds, secInt);
    SaveProfile();
}

bool RunSessionManager::ResolveRootDef(const std::string& rootId, Engine::RootDefinition& outDef) {
    if (Engine::GameplayData::IsInitialized()) {
        if (const auto* def = Engine::GameplayData::Roots().Find(rootId)) {
            outDef = *def;
            return true;
        }
    }
    if (rootId == "root_iron_sinew") {
        outDef = { "root_iron_sinew", "Iron Sinew", "", "Physical", 5, 100, 1.5f, "MaxHealth", 20.0f, "" };
        return true;
    }
    if (rootId == "root_swift_stride") {
        outDef = { "root_swift_stride", "Swift Stride", "", "Physical", 5, 100, 1.5f, "MoveSpeed", 0.25f, "" };
        return true;
    }
    if (rootId == "root_stone_skin") {
        outDef = { "root_stone_skin", "Stone Skin", "", "Physical", 5, 150, 1.6f, "DamageReduction", 0.04f, "" };
        return true;
    }
    return false;
}

} // namespace Sandbox
