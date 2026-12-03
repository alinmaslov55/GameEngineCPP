#include <gtest/gtest.h>
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Core/Time.h"
#include "Engine/Data/GameplayData.h"
#include "Engine/Data/SaveManager.h"
#include "Engine/Utils/CutoutProcessor.h"
#include "Engine/Particles/DecalManager.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Physics/Components/PhysicsComponents.h"
#include "Engine/Physics/PhysicsLayer.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/FoliageWindComponents.h"
#include "Engine/Scene/Components/PostProcessComponent.h"
#include "Engine/Scene/Components/SquashStretchComponent.h"
#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/ECS/EntityTag.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"
#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/UI/Widgets/UIButtonComponent.h"
#include "Engine/UI/Widgets/UILabel.h"
#include "Engine/UI/Widgets/UIMinimapComponent.h"
#include "Engine/UI/Widgets/UIPanel.h"
#include "Engine/UI/Widgets/UIRadialWheelComponent.h"
#include "Scene/AlphaRunScene.h"
#include "Scene/Bootstrappers/ISceneBootstrapper.h"
#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"
#include "Scene/ScenePrefabs.h"
#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/World/ArenaStreamingDriver.h"
#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Deployables/BarricadeBehavior.h"
#include "Scripts/UI/Overlays/BranchDraftOverlay.h"
#include "Scripts/Runes/ChronosRuneStrategy.h"
#include "Scripts/Combat/CombatDamageHelper.h"
#include "Scripts/Enemies/CombatFrameCache.h"
#include "Scripts/Combat/CombatMath.h"
#include "Scripts/Combat/CombatTypes.h"
#include "Scripts/Runes/ConsecrationRuneStrategy.h"
#include "Scripts/Runes/ConsecrationZoneComponent.h"
#include "Scripts/Deployables/DeployableRegistry.h"
#include "Scripts/Deployables/DeployableStructureComponent.h"
#include "Scripts/Enemies/EnemyAIController.h"
#include "Scripts/Enemies/EnemyArchetypeRegistry.h"
#include "Scripts/Deployables/FlarePegBehavior.h"
#include "Scripts/Weapons/HalberdWeaponBehavior.h"
#include "Scripts/World/HarvestableComponent.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Deployables/IDeployableBehavior.h"
#include "Scripts/Enemies/IEnemyArchetype.h"
#include "Scripts/Sanctuary/IInteractableBehavior.h"
#include "Scripts/Runes/IRuneStrategy.h"
#include "Scripts/UI/Overlays/IUIOverlay.h"
#include "Scripts/Weapons/IWeaponBehavior.h"
#include "Scripts/Runes/IgnitionRuneStrategy.h"
#include "Scripts/Combat/KineticBowlingComponent.h"
#include "Scripts/Weapons/MaulWeaponBehavior.h"
#include "Scripts/World/PickupComponent.h"
#include "Scripts/Player/PlayerController.h"
#include "Scripts/Sanctuary/PlayerInteractionSensor.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Sanctuary/RootAltarBehavior.h"
#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Sanctuary/RunePedestalBehavior.h"
#include "Scripts/Runes/RuneRegistry.h"
#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/UI/RunSummaryController.h"
#include "Scripts/UI/Overlays/RunSummaryOverlay.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Player/CameraController.h"
#include "Scripts/Runes/ShockwaveRingComponent.h"
#include "Scripts/Runes/ShockwaveRuneStrategy.h"
#include "Scripts/Weapons/SickleWeaponBehavior.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/Combat/SplinterProjectileComponent.h"
#include "Scripts/Utils/SplitMixRng.h"
#include "Scripts/Player/StatModifierRegistry.h"
#include "Scripts/Combat/StatusEffectsComponent.h"
#include "Scripts/Deployables/StructurePlacerComponent.h"
#include "Scripts/Deployables/TarSiphonBehavior.h"
#include "Scripts/Deployables/ThumperBehavior.h"
#include "Scripts/World/TorchComponent.h"
#include "Scripts/Sanctuary/UmbralGateBehavior.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"
#include "Scripts/Weapons/WeaponArchetypeRegistry.h"
#include "Scripts/Weapons/WeaponController.h"
#include "Scripts/Sanctuary/WeaponRackBehavior.h"
#include "Utils/FilenameUtils.h"

namespace {

using namespace Sandbox;

TEST(SandboxUnitTest, RunProgressionDrafts3DistinctWeightedCardsAndAppliesSynergies) {
    Engine::Time::Reset();
    EXPECT_EQ(RunProgressionComponent::ComputeThresholdForLevel(1), 15);
    EXPECT_EQ(RunProgressionComponent::ComputeThresholdForLevel(2), 35);
    EXPECT_EQ(RunProgressionComponent::ComputeThresholdForLevel(3), 65);
    EXPECT_EQ(RunProgressionComponent::ComputeThresholdForLevel(4), 105);
    EXPECT_FLOAT_EQ(RunProgressionComponent::GetRarityWeight("Common"), 60.0f);
    EXPECT_FLOAT_EQ(RunProgressionComponent::GetRarityWeight("Rare"), 28.0f);
    EXPECT_FLOAT_EQ(RunProgressionComponent::GetRarityWeight("Epic"), 10.0f);
    EXPECT_FLOAT_EQ(RunProgressionComponent::GetRarityWeight("Legendary"), 2.0f);

    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    Engine::Scene scene("RunProgressionTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->AddComponent<Engine::PointLightComponent>();
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    auto* weapon = player->AddComponent<WeaponController>();
    auto* prog = player->AddComponent<RunProgressionComponent>();
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;

    scene.OnRuntimeStart();

    // Grant 15 XP -> triggers Level 1 draft, pauses TimeScale to 0.0f, creates 3 distinct UI cards
    stats->AddXP(15);
    scene.UpdateRuntime(1.0f / 60.0f);

    EXPECT_TRUE(prog->IsDraftOpen());
    EXPECT_EQ(prog->GetLevel(), 1);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    const auto& cards = prog->GetCurrentCards();
    ASSERT_EQ(cards.size(), 3u);
    EXPECT_NE(cards[0].Id, cards[1].Id);
    EXPECT_NE(cards[1].Id, cards[2].Id);
    EXPECT_NE(cards[0].Id, cards[2].Id);

    const auto& buttons = prog->GetCardButtons();
    ASSERT_EQ(buttons.size(), 3u);
    auto* btn0 = buttons[0]->GetComponent<Engine::UIButtonComponent>();
    auto* btn1 = buttons[1]->GetComponent<Engine::UIButtonComponent>();
    ASSERT_NE(btn0, nullptr);
    ASSERT_NE(btn1, nullptr);
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Right, scene));
    EXPECT_TRUE(btn0->IsFocused());
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Right, scene));
    EXPECT_TRUE(btn1->IsFocused());

    // Click focused card -> closes draft and restores TimeScale to 1.0f
    btn1->Click();
    EXPECT_FALSE(prog->IsDraftOpen());
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);

    // Verify standout synergy cards apply cleanly
    const float baseArc = weapon->GetEquippedWeapon().SwingArcDeg;
    prog->ApplyBranchCard({ "branch_cleaving_momentum", "Cleaving Momentum", "", "Rare", {}, "SwingArcDeg", 30.0f, "" });
    EXPECT_FLOAT_EQ(weapon->GetEquippedWeapon().SwingArcDeg, baseArc + 30.0f);

    const float baseBurn = stats->BurnDamageOnHit;
    prog->ApplyBranchCard({ "branch_ignited_edges", "Ignited Edges", "", "Rare", {}, "BurnDamageOnHit", 6.0f, "" });
    EXPECT_FLOAT_EQ(stats->BurnDamageOnHit, baseBurn + 6.0f);

    prog->ApplyBranchCard({ "branch_eternal_beacon", "Eternal Beacon", "", "Legendary", {}, "BeaconRegenRate", 2.0f, "" });
    torch->Fuel = 50.0f;
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_GT(torch->Fuel, 50.0f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, SanctuaryHubStationsSwapLoadoutPurchaseRootsAndTransitionToRun) {
    Engine::Time::Reset();
    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_gam14_hub_test";
    std::filesystem::remove_all(tempDir);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.Profile = Engine::PlayerProfileData{};
    session.Profile.BankedAshes = 250;
    session.SaveProfile();

    auto hub = Sandbox::AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    Engine::SceneManager::LoadScene(hub);
    hub->OnRuntimeStart();

    SanctuaryStationComponent* weaponRack = nullptr;
    SanctuaryStationComponent* runePedestal = nullptr;
    SanctuaryStationComponent* rootAltar = nullptr;
    SanctuaryStationComponent* umbralGate = nullptr;
    TitleOverlayComponent* titleOverlay = nullptr;
    Engine::GameObject* player = nullptr;

    for (const auto& go : hub->GetGameObjects()) {
        if (!go) continue;
        if (go->GetName() == "Player") player = go.get();
        if (auto* s = go->GetComponent<SanctuaryStationComponent>()) {
            switch (s->Kind) {
                case SanctuaryStationKind::WeaponRack:   weaponRack = s; break;
                case SanctuaryStationKind::RunePedestal: runePedestal = s; break;
                case SanctuaryStationKind::RootAltar:    rootAltar = s; break;
                case SanctuaryStationKind::UmbralGate:   umbralGate = s; break;
                case SanctuaryStationKind::TitleOverlay: titleOverlay = s; break;
            }
        }
    }
    ASSERT_NE(player, nullptr);
    ASSERT_NE(titleOverlay, nullptr);
    ASSERT_NE(weaponRack, nullptr);
    ASSERT_NE(runePedestal, nullptr);
    ASSERT_NE(rootAltar, nullptr);
    ASSERT_NE(umbralGate, nullptr);

    titleOverlay->DismissTitle();
    EXPECT_FALSE(titleOverlay->IsOpen());

    // Weapon Rack & Rune Pedestal cycle loadout
    EXPECT_TRUE(weaponRack->Interact());
    EXPECT_EQ(session.SelectedWeaponId, "weapon_halberd_t1");
    if (auto* wc = player->GetComponent<WeaponController>()) {
        EXPECT_EQ(wc->GetEquippedWeapon().Id, "weapon_halberd_t1");
        EXPECT_EQ(wc->GetEquippedWeapon().WeaponType, "Halberd");
    }
    EXPECT_TRUE(runePedestal->Interact());
    EXPECT_EQ(session.SelectedRuneId, "rune_chronos");

    // Root Altar purchases Iron Sinew (100 Ashes -> 150 remaining)
    rootAltar->ActiveRootId = "root_iron_sinew";
    EXPECT_TRUE(rootAltar->Interact());
    EXPECT_EQ(session.GetRootRank("root_iron_sinew"), 1u);
    EXPECT_EQ(session.Profile.BankedAshes, 150u);

    // Northern Umbral Gate triggers 0.45s SceneManager::TransitionToScene
    EXPECT_TRUE(umbralGate->Interact());
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 35; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto activeRun = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(activeRun, nullptr);
    EXPECT_EQ(activeRun->GetName(), "AlphaRun");

    Engine::SceneManager::Shutdown();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, RunSummaryBanksAshesOnDeathOrDawnAndTransitionsBackToSanctuary) {
    Engine::Time::Reset();
    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_gam14_summary_test";
    std::filesystem::remove_all(tempDir);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.Profile = Engine::PlayerProfileData{};
    session.Profile.BankedAshes = 50;
    session.SaveProfile();

    auto runScene = Sandbox::AlphaRunScene::Create(99ULL);
    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();

    RunSummaryController* summary = nullptr;
    Engine::GameObject* player = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (auto* s = go->GetComponent<RunSummaryController>()) summary = s;
        if (go->GetName() == "Player") player = go.get();
    }
    ASSERT_NE(summary, nullptr);
    ASSERT_NE(player, nullptr);

    auto* stats = player->GetComponent<PlayerStatsComponent>();
    ASSERT_NE(stats, nullptr);
    stats->RunAshes = 75;
    stats->HP = 0.0f;

    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(summary->IsSummaryOpen());
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    Engine::PlayerProfileData reloaded;
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, reloaded));
    EXPECT_EQ(reloaded.BankedAshes, 125u); // 50 + 75

    // Return to Sanctuary transitions back cleanly
    summary->TriggerReturnToSanctuary();
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 35; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto hubScene = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(hubScene, nullptr);
    EXPECT_EQ(hubScene->GetName(), "SanctuaryHub");

    Engine::SceneManager::Shutdown();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, SanctuaryHubIsNotMisclassifiedAsRunArenaAndHasVisiblePlayerWithCamera) {
    auto hub = Sandbox::AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    EXPECT_TRUE(Sandbox::AlphaRunScene::IsSanctuaryHubScene(*hub));
    EXPECT_FALSE(Sandbox::AlphaRunScene::IsAlphaScene(*hub));

    Sandbox::AlphaRunScene::BindSanctuaryHubScripts(hub);
    auto findByName = [&](const char* name) -> Engine::GameObject* {
        for (const auto& go : hub->GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    EXPECT_EQ(findByName("WaveDirector"), nullptr);
    EXPECT_EQ(findByName("AlphaHUD"), nullptr);

    auto* player = findByName("Player");
    ASSERT_NE(player, nullptr);
    EXPECT_NE(player->GetComponent<Engine::SpriteRenderer>(), nullptr);
    EXPECT_NE(player->GetComponent<Engine::CameraComponent>(), nullptr);
    EXPECT_NE(player->GetComponent<Engine::PointLightComponent>(), nullptr);
}

TEST(SandboxUnitTest, PlayerInteractionSensorSelectsSingleNearestStation) {
    Engine::Scene scene("SensorNearestTestScene");
    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };

    auto* farGo = scene.CreateGameObject("FarStation");
    farGo->GetTransform()->position = { 1.8f, 0.0f, 0.0f };
    auto* farStation = farGo->AddComponent<SanctuaryStationComponent>();
    farStation->Kind = SanctuaryStationKind::WeaponRack;
    farStation->InteractRadius = 2.5f;

    auto* nearGo = scene.CreateGameObject("NearStation");
    nearGo->GetTransform()->position = { 0.6f, 0.0f, 0.0f };
    auto* nearStation = nearGo->AddComponent<SanctuaryStationComponent>();
    nearStation->Kind = SanctuaryStationKind::RunePedestal;
    nearStation->InteractRadius = 2.5f;

    const auto nearest = Sandbox::PlayerInteractionSensor::FindNearest(scene, { 0.0f, 0.0f }, player);
    EXPECT_EQ(nearest.Station, nearStation);
    EXPECT_STREQ(nearest.PromptText, "[E] Swap Rune");

    farStation->Update(1.0f / 60.0f);
    nearStation->Update(1.0f / 60.0f);
    EXPECT_FALSE(farStation->IsPlayerInRange());
    EXPECT_TRUE(nearStation->IsPlayerInRange());
}

TEST(SandboxUnitTest, RunTransitionServiceTransitionsBetweenRunAndSanctuaryHub) {
    Engine::SceneManager::Shutdown();
    Engine::Time::Reset();

    auto hub = Sandbox::AlphaRunScene::CreateSanctuaryHubScene();
    Engine::SceneManager::LoadScene(hub);

    EXPECT_TRUE(Sandbox::RunTransitionService::HasFactories());
    EXPECT_TRUE(Sandbox::RunTransitionService::StartNewRun(0.10f));
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 15; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto activeAfterStart = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(activeAfterStart, nullptr);
    EXPECT_TRUE(Sandbox::AlphaRunScene::IsAlphaScene(*activeAfterStart));

    EXPECT_TRUE(Sandbox::RunTransitionService::ReturnToSanctuary(0.10f));
    for (int i = 0; i < 15; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto activeAfterReturn = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(activeAfterReturn, nullptr);
    EXPECT_TRUE(Sandbox::AlphaRunScene::IsSanctuaryHubScene(*activeAfterReturn));

    Engine::SceneManager::Shutdown();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, PlayerInteractionSensorUsesXZDistanceAndStationRegistry) {
    Engine::Scene scene("StationXZTest");
    Sandbox::SceneContext::Invalidate(scene);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };

    auto* stationA = scene.CreateGameObject("StationA");
    stationA->GetTransform()->position = { 1.0f, 10.0f, 0.0f };
    auto* compA = stationA->AddComponent<Sandbox::SanctuaryStationComponent>();
    compA->InteractRadius = 4.0f;

    auto* stationB = scene.CreateGameObject("StationB");
    stationB->GetTransform()->position = { 0.0f, 0.0f, 2.5f };
    auto* compB = stationB->AddComponent<Sandbox::SanctuaryStationComponent>();
    compB->InteractRadius = 4.0f;

    EXPECT_EQ(Sandbox::SceneContext::GetStations(scene).size(), 2u);
    auto nearest1 = Sandbox::PlayerInteractionSensor::FindNearest(scene, { 0.0f, 0.0f });
    EXPECT_EQ(nearest1.Station, compA);

    stationA->SetActive(false);
    auto nearest2 = Sandbox::PlayerInteractionSensor::FindNearest(scene, { 0.0f, 0.0f });
    EXPECT_EQ(nearest2.Station, compB);

    Sandbox::SceneContext::Invalidate(scene);
}

} // namespace
