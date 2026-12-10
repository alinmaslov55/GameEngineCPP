#include "Scripts/Progression/RunSessionManager.h"

#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Deployables/DeployableStructureComponent.h"
#include "Scripts/Deployables/StructurePlacerComponent.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Player/StatModifierRegistry.h"
#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Weapons/WeaponController.h"
#include "Scripts/World/TorchComponent.h"

#include <Engine/Data/GameplayData.h>
#include <Engine/Data/GameplayDefinitions.h>
#include <Engine/Physics/Components/Rigidbody2D.h>
#include <Engine/Scene/Components/CameraComponent.h>
#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/ECS/Transform.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Terrain/Streaming/TerrainChunkManager.h>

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
    auto* stats = player.GetComponent<PlayerStatsComponent>();
    if (stats && stats->HasAppliedPermanentRoots) {
        return;
    }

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
    if (stats) {
        stats->HasAppliedPermanentRoots = true;
    }
}

bool RunSessionManager::CaptureActiveRunSnapshot(Engine::Scene& runScene) {
    Engine::GameObject* player = SceneContext::GetPlayer(runScene);
    if (!player) {
        for (const auto& go : runScene.GetGameObjects()) {
            if (go && !go->IsPendingDestroy() && go->GetName() == "Player") {
                player = go.get();
                break;
            }
        }
    }
    if (!player) {
        return false;
    }

    Engine::ActiveRunSnapshot snap;
    snap.HasActiveRun = true;
    snap.RunSeed = ActiveRunSeed;

    const glm::vec3 playerPos = player->GetTransform()->GetWorldPosition();
    snap.PlayerPositionXZ = { playerPos.x, playerPos.z };

    auto* stats = player->GetComponent<PlayerStatsComponent>();
    auto* health = player->GetComponent<HealthComponent>();
    auto* torch = TorchComponent::FindOnEntityOrChildren(player);
    auto* weapon = player->GetComponent<WeaponController>();
    auto* runeCaster = player->GetComponent<RuneCasterComponent>();
    auto* prog = player->GetComponent<RunProgressionComponent>();

    snap.PlayerMaxHP = health ? health->MaxHP : (stats ? stats->MaxHP : 100.0f);
    snap.PlayerHP = health ? health->CurrentHP : (stats ? stats->HP : snap.PlayerMaxHP);
    snap.TorchFuel = torch ? torch->Fuel : 100.0f;
    snap.Wood = stats ? stats->Wood : 0;
    snap.RunAshes = stats ? static_cast<uint64_t>(std::max(0, stats->RunAshes)) : 0ULL;
    snap.PlayerLevel = prog ? static_cast<uint32_t>(std::max(0, prog->GetLevel())) : 1u;
    snap.CurrentXP = stats ? static_cast<float>(std::max(0, stats->XP)) : 0.0f;
    snap.EnemiesSlain = EnemiesSlain;
    snap.DominoKills = DominoKills;
    if (weapon && !weapon->GetEquippedWeapon().Id.empty()) {
        snap.EquippedWeaponId = weapon->GetEquippedWeapon().Id;
    }
    if (runeCaster && !runeCaster->GetEquippedRune().Id.empty()) {
        snap.EquippedRuneId = runeCaster->GetEquippedRune().Id;
    }
    if (prog) {
        snap.AcquiredBranchIds = prog->GetAcquiredBranchIds();
    }

    for (const auto& go : runScene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy() || !go->IsActive()) {
            continue;
        }
        if (auto* director = go->GetComponent<WaveDirectorComponent>()) {
            snap.ElapsedSeconds = director->GetElapsedSeconds();
            snap.WaveIndex = static_cast<uint32_t>(director->GetCurrentPhase());
        }
        if (auto* dep = go->GetComponent<DeployableStructureComponent>();
            dep && dep->GetKind() != Engine::RadialWheelItem::None) {
            auto* depHealth = go->GetComponent<HealthComponent>();
            if (depHealth && !depHealth->IsAlive()) {
                continue;
            }
            const glm::vec3 depPos = go->GetTransform()->GetWorldPosition();
            Engine::DeployedStructureSnapshot dSnap;
            dSnap.Kind = static_cast<uint8_t>(dep->GetKind());
            dSnap.PositionXZ = { depPos.x, depPos.z };
            dSnap.Health = depHealth ? depHealth->CurrentHP : 100.0f;
            snap.PlacedDeployables.push_back(dSnap);
        }
    }

    Profile.ActiveRun = std::move(snap);
    Profile.SchemaVersion = std::max(Profile.SchemaVersion, 2u);
    return true;
}

bool RunSessionManager::RestoreActiveRunSnapshot(Engine::Scene& runScene) {
    if (!Profile.ActiveRun.HasActiveRun) {
        return false;
    }

    Engine::GameObject* player = SceneContext::GetPlayer(runScene);
    if (!player) {
        for (const auto& go : runScene.GetGameObjects()) {
            if (go && !go->IsPendingDestroy() && go->GetName() == "Player") {
                player = go.get();
                break;
            }
        }
    }
    if (!player) {
        return false;
    }

    const Engine::ActiveRunSnapshot snap = Profile.ActiveRun;
    ActiveRunSeed = snap.RunSeed;
    EnemiesSlain = snap.EnemiesSlain;
    DominoKills = snap.DominoKills;

    // 1. Reposition player & sync physics/camera/streaming
    auto* transform = player->GetTransform();
    transform->position = { snap.PlayerPositionXZ.x, 0.0f, snap.PlayerPositionXZ.y };
    transform->SnapshotPrevious();
    transform->SetDirty();
    if (auto* rb = player->GetComponent<Engine::Rigidbody2D>(); rb && runScene.IsRuntimeRunning()) {
        rb->SetPositionXZ(snap.PlayerPositionXZ);
    }
    if (auto* cam = player->GetComponent<Engine::CameraComponent>()) {
        cam->ResetToTarget(transform->position);
    }

    WaveDirectorComponent* director = nullptr;
    for (const auto& go : runScene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy()) {
            continue;
        }
        if (auto* d = go->GetComponent<WaveDirectorComponent>()) {
            director = d;
        }
        if (auto* chunkMgr = go->GetComponent<Engine::TerrainChunkManager>()) {
            chunkMgr->UpdateStreaming(transform->position);
            chunkMgr->FlushPendingGenerations();
            chunkMgr->DrainReadyPayloads();
        }
    }

    // 2. Permanent roots + snapshot weapon/rune + run branches
    ApplyRootUpgradesToPlayer(*player);

    if (auto* weapon = player->GetComponent<WeaponController>();
        weapon && !snap.EquippedWeaponId.empty()) {
        weapon->EquipWeapon(snap.EquippedWeaponId);
    }
    if (auto* runeCaster = player->GetComponent<RuneCasterComponent>();
        runeCaster && !snap.EquippedRuneId.empty()) {
        runeCaster->EquipRune(snap.EquippedRuneId);
    }
    if (auto* prog = player->GetComponent<RunProgressionComponent>()) {
        prog->RestoreProgress(static_cast<int>(snap.PlayerLevel), snap.AcquiredBranchIds);
    }

    // 3. Runtime vitals, resources, and torch fuel
    auto* stats = player->GetComponent<PlayerStatsComponent>();
    auto* health = player->GetComponent<HealthComponent>();
    const float maxHp = std::max(1.0f, snap.PlayerMaxHP);
    const float clampedHp = std::clamp(snap.PlayerHP, 0.0f, maxHp);
    if (stats) {
        stats->MaxHP = maxHp;
        stats->HP = clampedHp;
        stats->Wood = std::max(0, snap.Wood);
        stats->XP = static_cast<int>(std::max(0.0f, snap.CurrentXP));
        stats->RunAshes = static_cast<int>(snap.RunAshes);
    }
    if (health) {
        health->MaxHP = maxHp;
        health->CurrentHP = clampedHp;
    }
    if (auto* torch = TorchComponent::FindOnEntityOrChildren(player)) {
        torch->Fuel = std::clamp(snap.TorchFuel, 0.0f, std::max(1.0f, torch->MaxFuel));
    }

    // 4. Wave clock
    if (director) {
        director->RestoreClockState(snap.ElapsedSeconds, snap.WaveIndex);
    }

    // 5. Respawn active deployables cleanly without spending wood
    if (!snap.PlacedDeployables.empty()) {
        auto* placer = player->GetComponent<StructurePlacerComponent>();
        if (!placer) {
            placer = player->AddComponent<StructurePlacerComponent>();
        }
        for (const auto& depSnap : snap.PlacedDeployables) {
            if (depSnap.Kind == static_cast<uint8_t>(Engine::RadialWheelItem::None)) {
                continue;
            }
            const auto item = static_cast<Engine::RadialWheelItem>(depSnap.Kind);
            placer->RestoreStructureAt(item, { depSnap.PositionXZ.x, 0.0f, depSnap.PositionXZ.y }, depSnap.Health);
        }
    }

    return true;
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
    Profile.ActiveRun = Engine::ActiveRunSnapshot{};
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
