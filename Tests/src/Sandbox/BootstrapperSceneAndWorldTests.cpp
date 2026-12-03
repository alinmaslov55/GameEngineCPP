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

TEST(SandboxUnitTest, SanitizeFilenameHandlesInvalidCharsAndReservedNames) {
    EXPECT_EQ(Sandbox::SanitizeFilename("  My:Prop*Name?  .. "), "My_Prop_Name_");
    EXPECT_EQ(Sandbox::SanitizeFilename("a/b\\c<d>e|f\"g"), "a_b_c_d_e_f_g");
    EXPECT_EQ(Sandbox::SanitizeFilename("   ...  "), "GameObject");
    EXPECT_EQ(Sandbox::SanitizeFilename(""), "GameObject");
    EXPECT_EQ(Sandbox::SanitizeFilename("con"), "_con");
    EXPECT_EQ(Sandbox::SanitizeFilename("COM1.prefab"), "_COM1.prefab");
    EXPECT_EQ(Sandbox::SanitizeFilename("NUL"), "_NUL");
    EXPECT_EQ(Sandbox::SanitizeFilename("RitualBrazier_01"), "RitualBrazier_01");
}

TEST(SandboxUnitTest, AlphaRunSceneCreatesSafeClearingAndNightLighting) {
    auto scene = Sandbox::AlphaRunScene::Create(1337ULL);
    ASSERT_NE(scene, nullptr);

    auto findByName = [](Engine::Scene& s, const char* name) -> Engine::GameObject* {
        for (const auto& go : s.GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    auto* moonGo = findByName(*scene, "MoonLight");
    ASSERT_NE(moonGo, nullptr);
    auto* moonLight = moonGo->GetComponent<Engine::DirectionalLightComponent>();
    ASSERT_NE(moonLight, nullptr);
    EXPECT_FLOAT_EQ(moonLight->SunIntensity, Sandbox::AlphaRunScene::kNightMoonIntensity);

    auto* terrainGo = findByName(*scene, "Terrain");
    ASSERT_NE(terrainGo, nullptr);
    auto* chunkMgr = terrainGo->GetComponent<Engine::TerrainChunkManager>();
    ASSERT_NE(chunkMgr, nullptr);
    EXPECT_TRUE(chunkMgr->GetWorldGenConfig().Enabled);
    EXPECT_EQ(chunkMgr->GetWorldGenConfig().Seed, 1337ULL);
    EXPECT_FLOAT_EQ(chunkMgr->GetWorldGenConfig().OriginSafeRadius, 8.0f);
    EXPECT_EQ(chunkMgr->GetActiveChunkCount(), 49u);

    const auto originBiome = chunkMgr->SampleBiomeAtXZ(0.0f, 0.0f);
    const auto spawnBiome = chunkMgr->SampleBiomeAtXZ(0.0f, 2.5f);
    EXPECT_EQ(originBiome.DominantBiome, Engine::BiomeType::SanctuaryCobble);
    EXPECT_EQ(spawnBiome.DominantBiome, Engine::BiomeType::SanctuaryCobble);

    auto* brazierGo = findByName(*scene, "Sanctuary Brazier");
    ASSERT_NE(brazierGo, nullptr);
    auto* brazierLight = brazierGo->GetComponent<Engine::PointLightComponent>();
    ASSERT_NE(brazierLight, nullptr);
    EXPECT_EQ(brazierLight->Semantic, Engine::LightSemantic::SafeLifeline);
    EXPECT_TRUE(brazierLight->CastShadows);

    auto* playerGo = findByName(*scene, "Player");
    ASSERT_NE(playerGo, nullptr);
    auto* heroTorch = playerGo->GetComponent<Engine::PointLightComponent>();
    ASSERT_NE(heroTorch, nullptr);
    EXPECT_EQ(heroTorch->Priority, Engine::LightPriority::Critical_HeroTorch);
    EXPECT_TRUE(heroTorch->CastShadows);
    EXPECT_NE(playerGo->GetComponent<Engine::CameraComponent>(), nullptr);
    EXPECT_NE(findByName(*scene, "TorchSocket"), nullptr);
    EXPECT_NE(findByName(*scene, "WeaponSocket"), nullptr);
}

TEST(SandboxUnitTest, AlphaRunSceneStreamsBiomesOnPlayerMovement) {
    auto scene = Sandbox::AlphaRunScene::Create(2026ULL);
    ASSERT_NE(scene, nullptr);
    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(scene);

    auto findByName = [](Engine::Scene& s, const char* name) -> Engine::GameObject* {
        for (const auto& go : s.GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    auto* terrainGo = findByName(*scene, "Terrain");
    auto* playerGo = findByName(*scene, "Player");
    ASSERT_NE(terrainGo, nullptr);
    ASSERT_NE(playerGo, nullptr);
    auto* chunkMgr = terrainGo->GetComponent<Engine::TerrainChunkManager>();
    ASSERT_NE(chunkMgr, nullptr);
    EXPECT_NE(playerGo->GetComponent<PlayerController>(), nullptr);
    EXPECT_NE(playerGo->GetComponent<WeaponController>(), nullptr);
    EXPECT_NE(playerGo->GetComponent<Sandbox::ArenaStreamingDriver>(), nullptr);

    scene->OnRuntimeStart();

    // Move Player 32m east (2 chunks at 16m/chunk) and step runtime
    playerGo->GetTransform()->position = { 32.0f, 0.0f, 0.0f };
    if (auto* rb = playerGo->GetComponent<Engine::Rigidbody2D>()) {
        rb->SetPositionXZ(32.0f, 0.0f);
    }
    scene->UpdateRuntime(1.0f / 60.0f);
    chunkMgr->FlushPendingGenerations();
    chunkMgr->DrainReadyPayloads();

    const Engine::ChunkCoord expectedCoord{ 2, 0 };
    EXPECT_EQ(chunkMgr->GetLastViewerChunk().cx, expectedCoord.cx);
    EXPECT_EQ(chunkMgr->GetLastViewerChunk().cz, expectedCoord.cz);
    const auto* streamedChunk = chunkMgr->GetChunk(expectedCoord);
    ASSERT_NE(streamedChunk, nullptr);
    EXPECT_TRUE(streamedChunk->State == Engine::ChunkLoadState::Resident ||
                streamedChunk->State == Engine::ChunkLoadState::ReadyForGpuUpload);

    scene->OnRuntimeStop();
}

TEST(SandboxUnitTest, HarvestablePropShakesAndDropsBouncingPickupsOnFell) {
    Engine::Scene scene("HarvestableTestScene");

    auto* pine = scene.CreateGameObject("Procedural Pine");
    pine->SetTag(Engine::EntityTag::HarvestableTree);
    pine->SetLayer(Engine::EntityLayer::Environment);
    pine->GetTransform()->position = { 2.0f, 0.0f, 0.0f };
    auto* col = pine->AddComponent<Engine::BoxCollider2D>();
    col->size = { 0.55f, 0.45f };
    col->CategoryBits = Engine::PhysicsLayer::Environment;
    auto* harvestable = pine->AddComponent<HarvestableComponent>();
    harvestable->DefaultTreeHealth = 30.0f;

    scene.OnRuntimeStart();

    auto* target = pine->GetComponent<HealthComponent>();
    ASSERT_NE(target, nullptr);
    target->ResetHealth(30.0f);

    // Chipping hit shakes and emits wood-chip particles without felling
    DamageEvent chipEvt;
    chipEvt.Amount = 10.0f;
    EXPECT_TRUE(target->ApplyDamage(chipEvt));
    EXPECT_FALSE(harvestable->IsFelled());
    EXPECT_NE(pine->GetComponent<Engine::SquashStretchComponent>(), nullptr);
    EXPECT_NE(pine->GetComponent<Engine::ParticleSystem>(), nullptr);

    // Lethal hit fells tree and spawns 2-4 bouncing PickupComponent entities
    DamageEvent lethalEvt;
    lethalEvt.Amount = 25.0f;
    EXPECT_TRUE(target->ApplyDamage(lethalEvt));
    EXPECT_TRUE(harvestable->IsFelled());

    const auto pickups = scene.FindGameObjectsWithTag(Engine::EntityTag::ResourcePickup);
    EXPECT_GE(pickups.size(), 2u);
    EXPECT_LE(pickups.size(), 4u);
    for (Engine::GameObject* p : pickups) {
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(p->GetLayer(), Engine::EntityLayer::Pickup);
        auto* pCol = p->GetComponent<Engine::CircleCollider2D>();
        ASSERT_NE(pCol, nullptr);
        EXPECT_TRUE(pCol->IsSensor);
        EXPECT_EQ(pCol->CategoryBits, Engine::PhysicsLayer::Pickup);
        auto* pRb = p->GetComponent<Engine::Rigidbody2D>();
        ASSERT_NE(pRb, nullptr);
        EXPECT_FLOAT_EQ(pRb->GroundRestitutionY, 0.45f);
        EXPECT_GE(pRb->VerticalVelocity, 4.5f);
        EXPECT_LE(pRb->VerticalVelocity, 6.5f);
    }

    // Dissolve finishes within 0.30s and removes felled tree
    for (int i = 0; i < 20; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_EQ(scene.FindGameObjectsWithTag(Engine::EntityTag::HarvestableTree).size(), 0u);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, PickupCollectionGrantsWoodAshAndHeal) {
    Engine::Scene scene("PickupCollectionTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->SetLayer(Engine::EntityLayer::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* rb = player->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    auto* col = player->AddComponent<Engine::CircleCollider2D>();
    col->Radius = 0.5f;
    col->CategoryBits = Engine::PhysicsLayer::Player;
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->MaxHP = 100.0f;
    stats->HP = 60.0f;
    stats->AshAttractionRange = 6.0f;

    scene.OnRuntimeStart();

    // 1. WoodLog collected on overlap (+1 Wood)
    PickupComponent::SpawnPickup(scene, PickupKind::WoodLog, { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f }, 4.5f);
    // 2. CrimsonBerry collected on overlap (+20 HP)
    PickupComponent::SpawnPickup(scene, PickupKind::CrimsonBerry, { 0.0f, 0.2f, 0.0f }, { 0.0f, 0.0f }, 4.5f);
    // 3. AshEmber spawned at 3.2m magnetically accelerates to player (+XP, +RunAshes)
    PickupComponent::SpawnPickup(scene, PickupKind::AshEmber, { 3.2f, 0.2f, 0.0f }, { 0.0f, 0.0f }, 4.5f);

    for (int i = 0; i < 90; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }

    EXPECT_EQ(stats->Wood, 1);
    EXPECT_FLOAT_EQ(stats->HP, 80.0f);
    EXPECT_GT(stats->XP, 0);
    EXPECT_GT(stats->RunAshes, 0);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, TorchComponentFuelBurnRadiusAndStoke) {
    Engine::Scene scene("TorchFuelTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* light = player->AddComponent<Engine::PointLightComponent>();
    light->Priority = Engine::LightPriority::Critical_HeroTorch;
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->Wood = 3;
    player->AddComponent<Engine::ParticleSystem>(64);

    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();

    scene.OnRuntimeStart();

    for (int i = 0; i < 600; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }

    EXPECT_NEAR(torch->Fuel, 78.0f, 0.25f);
    EXPECT_GT(light->Radius, torch->MinRadius);
    EXPECT_LT(light->Radius, torch->MaxRadius);
    EXPECT_LT(light->Intensity, torch->MaxIntensity);

    EXPECT_TRUE(torch->StokeTorch());
    EXPECT_EQ(stats->Wood, 1);
    EXPECT_FLOAT_EQ(torch->Fuel, 100.0f);
    EXPECT_FALSE(torch->StokeTorch()); // Only 1 Wood left

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, TorchComponentSearingRimBurnsVulnerableEnemies) {
    Engine::Scene scene("TorchSearingRimTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->AddComponent<Engine::PointLightComponent>();
    player->AddComponent<PlayerStatsComponent>();
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->AuraDamage = 20.0f;
    torch->BaseBurnRate = 0.0f;

    auto makeEnemy = [&](const char* name, float xPos, float vuln) -> HealthComponent* {
        auto* e = scene.CreateGameObject(name);
        e->SetTag(Engine::EntityTag::Enemy);
        e->GetTransform()->position = { xPos, 0.0f, 0.0f };
        e->AddComponent<Engine::SpriteRenderer>();
        e->AddComponent<Engine::ParticleSystem>(32);
        auto* h = e->AddComponent<HealthComponent>();
        h->ResetHealth(100.0f);
        h->LightVulnerability = vuln;
        return h;
    };

    auto* innerHealth = makeEnemy("InnerEnemy", 2.5f, 2.0f); // < 0.75 * 9.5
    auto* rimHealth = makeEnemy("RimEnemy", 8.5f, 2.0f);     // in [7.125, 9.975]
    auto* farHealth = makeEnemy("FarEnemy", 12.0f, 2.0f);    // > 1.05 * 9.5

    scene.OnRuntimeStart();

    for (int i = 0; i < 30; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }

    EXPECT_FLOAT_EQ(innerHealth->CurrentHP, 100.0f);
    EXPECT_LT(rimHealth->CurrentHP, 90.0f); // 20 DPS * 0.5s * 2.0 vuln = 20 dmg
    EXPECT_FLOAT_EQ(farHealth->CurrentHP, 100.0f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, TorchComponentAshFrenzyAndDarknessDread) {
    Engine::Scene scene("TorchFrenzyDreadTestScene");

    auto* ppGo = scene.CreateGameObject("PostProcess");
    auto* pp = ppGo->AddComponent<Engine::PostProcessComponent>();
    pp->ApplyPreset(Engine::PostProcessComponent::Preset::CultStorybook);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* light = player->AddComponent<Engine::PointLightComponent>();
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->HP = 100.0f;
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;

    scene.OnRuntimeStart();

    // 1. Ash Frenzy (Fuel <= 20%)
    torch->Fuel = 15.0f;
    for (int i = 0; i < 6; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_TRUE(torch->IsAshFrenzy());
    EXPECT_FLOAT_EQ(stats->GetEffectiveMoveSpeedMultiplier(), 1.20f);
    EXPECT_FLOAT_EQ(stats->GetEffectiveAttackSpeedMultiplier(), 1.20f);

    // Upgrades on MoveSpeedMultiplier / AttackSpeedMultiplier must not be clobbered by Ash Frenzy
    stats->MoveSpeedMultiplier = 1.15f;
    stats->AttackSpeedMultiplier = 1.10f;
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_FLOAT_EQ(stats->MoveSpeedMultiplier, 1.15f);
    EXPECT_FLOAT_EQ(stats->AttackSpeedMultiplier, 1.10f);
    EXPECT_NEAR(stats->GetEffectiveMoveSpeedMultiplier(), 1.15f * 1.20f, 1e-4f);
    EXPECT_NEAR(stats->GetEffectiveAttackSpeedMultiplier(), 1.10f * 1.20f, 1e-4f);
    EXPECT_GT(pp->VignetteColor.r, 0.4f);
    EXPECT_EQ(Engine::MusicDirector::GetCombatTier(), Engine::CombatMusicTier::AshFrenzyCombat);

    // 2. Darkness Dread (Fuel == 0%) deals 6 HP/s
    torch->Fuel = 0.0f;
    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_TRUE(torch->IsDarknessDread());
    EXPECT_FLOAT_EQ(light->Radius, torch->DreadRadius);
    EXPECT_NEAR(stats->HP, 94.0f, 0.25f);

    // 3. Lit SafeLifeline brazier shelters player from Darkness Dread
    auto* brazier = scene.CreateGameObject("Sanctuary Brazier");
    brazier->SetTag(Engine::EntityTag::SafeZoneBrazier);
    auto* bLight = brazier->AddComponent<Engine::PointLightComponent>();
    bLight->Semantic = Engine::LightSemantic::SafeLifeline;
    bLight->Radius = 6.0f;
    bLight->Intensity = 2.0f;

    const float hpBeforeShelter = stats->HP;
    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FLOAT_EQ(stats->HP, hpBeforeShelter);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, AlphaArtPackLoadsAndProcessesViaCutoutProcessor) {
    const auto prevRoot = Engine::ResourceManager::GetAssetRoot();
    Engine::ResourceManager::SetAssetRoot(std::filesystem::current_path() / "Sandbox");
    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::Texture>();
    static constexpr const char* kAssets[] = {
        "assets/diorama/ghoul.png",
        "assets/diorama/thrall.png",
        "assets/diorama/jiangshi.png",
        "assets/diorama/wendigo.png",
        "assets/diorama/blight_wisp.png",
        "assets/diorama/splinter_barricade.png",
        "assets/diorama/flare_peg.png",
        "assets/diorama/thumper_trap.png",
        "assets/diorama/tar_siphon.png",
        "assets/diorama/wood_log.png",
        "assets/diorama/ash_ember.png",
        "assets/diorama/crimson_heart.png",
        "assets/diorama/tar_seamless.png",
        "assets/diorama/chalk_seamless.png",
        "assets/diorama/torch_flame_flipbook.png",
        "assets/diorama/slash_arc.png"
    };

    for (const char* relPath : kAssets) {
        const std::string resolved = Engine::ResourceManager::ResolvePath(relPath);
        ASSERT_TRUE(std::filesystem::exists(resolved)) << "Missing art asset: " << relPath;
        auto tex = Engine::ResourceManager::LoadTexture(relPath);
        ASSERT_NE(tex, nullptr) << "Failed to load texture: " << relPath;
        EXPECT_GT(tex->GetWidth(), 0u);
        EXPECT_GT(tex->GetHeight(), 0u);
    }

    const std::string ghoulIn = Engine::ResourceManager::ResolvePath("assets/diorama/ghoul.png");
    const auto tempOut = std::filesystem::temp_directory_path() / "gam15_ghoul_cutout_check.png";
    std::filesystem::remove(tempOut);

    Engine::CutoutProcessSettings settings;
    settings.BackgroundMode = Engine::CutoutKeyMode::AutoDetectCorner;
    settings.AutoTrimAndBottomFlush = true;
    settings.AlphaBleedPasses = 4;
    const auto res = Engine::CutoutProcessor::ProcessFile(ghoulIn, tempOut.string(), settings);
    EXPECT_TRUE(res.Success);
    EXPECT_GT(res.OutputWidth, 0u);
    EXPECT_GT(res.OutputHeight, 0u);
    EXPECT_TRUE(std::filesystem::exists(tempOut));
    std::filesystem::remove(tempOut);
    Engine::ResourceManager::SetAssetRoot(prevRoot);
    Engine::ResourceManager::ClearPathCache();
}

TEST(SandboxUnitTest, AlphaAudioPackLoadsAndDrivesMusicDirector) {
    const auto prevRoot = Engine::ResourceManager::GetAssetRoot();
    Engine::ResourceManager::SetAssetRoot(std::filesystem::current_path() / "Sandbox");
    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::AudioClip>();

    const bool wasAudioInit = Engine::AudioManager::IsInitialized();
    if (!wasAudioInit) {
        Engine::AudioManager::Init();
    }

    static constexpr const char* kSfxAssets[] = {
        "assets/audio/sfx_maul_swing.wav",
        "assets/audio/sfx_hit_heavy.wav",
        "assets/audio/sfx_domino_crunch.wav",
        "assets/audio/sfx_wood_chop.wav",
        "assets/audio/sfx_barricade_shatter.wav",
        "assets/audio/sfx_pickup_wood.wav",
        "assets/audio/sfx_pickup_ash.wav",
        "assets/audio/sfx_torch_stoke.wav",
        "assets/audio/sfx_fire_ignite.wav",
        "assets/audio/sfx_rune_cast.wav",
        "assets/audio/sfx_player_hurt.wav",
        "assets/audio/sfx_level_up.wav"
    };

    for (const char* relPath : kSfxAssets) {
        const std::string resolved = Engine::ResourceManager::ResolvePath(relPath);
        ASSERT_TRUE(std::filesystem::exists(resolved)) << "Missing SFX asset: " << relPath;
        auto clip = Engine::ResourceManager::Load<Engine::AudioClip>(relPath);
        ASSERT_NE(clip, nullptr) << "Failed to load AudioClip: " << relPath;
        EXPECT_GT(clip->GetFrameCount(), 0u) << relPath;
        EXPECT_GT(clip->GetDurationSeconds(), 0.0f) << relPath;
        const auto handle = Engine::AudioManager::PlayOneShot(clip);
        EXPECT_NE(handle, Engine::kInvalidVoiceHandle) << relPath;
    }

    Engine::MusicDirector::PlaySingleTrack("assets/audio/mus_sanctuary_hub.ogg", 0.1f);
    EXPECT_TRUE(Engine::MusicDirector::IsPlayingSingleTrack());

    Engine::MusicDirector::PlaySynchronizedStems({
        "assets/audio/mus_run_dread.ogg",
        "assets/audio/mus_run_combat.ogg",
        "assets/audio/mus_run_frenzy.ogg"
    }, 0.1f);
    EXPECT_TRUE(Engine::MusicDirector::IsPlayingStems());

    Engine::MusicDirector::UpdateCombatState(0.10f, 0u, 0.25f);
    EXPECT_EQ(Engine::MusicDirector::GetCombatTier(), Engine::CombatMusicTier::PitchBlackAmbience);

    Engine::MusicDirector::UpdateCombatState(0.50f, 2u, 0.25f);
    EXPECT_EQ(Engine::MusicDirector::GetCombatTier(), Engine::CombatMusicTier::MediumTorchExploration);

    Engine::MusicDirector::UpdateCombatState(0.90f, 8u, 0.25f);
    EXPECT_EQ(Engine::MusicDirector::GetCombatTier(), Engine::CombatMusicTier::AshFrenzyCombat);

    Engine::MusicDirector::Shutdown();
    if (!wasAudioInit) {
        Engine::AudioManager::Shutdown();
    }
    Engine::ResourceManager::SetAssetRoot(prevRoot);
    Engine::ResourceManager::ClearPathCache();
}

TEST(SandboxUnitTest, AlphaTestSceneSerializesLoadsAndRunsInPlayMode) {
    const auto prevRoot = Engine::ResourceManager::GetAssetRoot();
    Engine::ResourceManager::SetAssetRoot(std::filesystem::current_path() / "Sandbox");
    Engine::ResourceManager::ClearPathCache();

    ASSERT_TRUE(Sandbox::AlphaRunScene::SaveAlphaTestScene("assets/AlphaTest.scene", 42ULL));
    const std::string resolvedPath = Engine::ResourceManager::ResolvePath("assets/AlphaTest.scene");
    ASSERT_TRUE(std::filesystem::exists(resolvedPath));
    EXPECT_LT(std::filesystem::file_size(resolvedPath), 50u * 1024u);

    auto loadedScene = std::make_shared<Engine::Scene>("Loaded");
    Engine::SceneSerializer deserializer(loadedScene);
    ASSERT_TRUE(deserializer.Deserialize("assets/AlphaTest.scene"));
    EXPECT_TRUE(Sandbox::AlphaRunScene::IsAlphaScene(*loadedScene));
    EXPECT_LT(loadedScene->GetGameObjects().size(), 50u);

    auto findByName = [&](const char* name) -> Engine::GameObject* {
        for (const auto& go : loadedScene->GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    EXPECT_NE(findByName("Player"), nullptr);
    EXPECT_NE(findByName("Sanctuary Brazier"), nullptr);
    EXPECT_NE(findByName("Terrain"), nullptr);
    EXPECT_NE(findByName("MoonLight"), nullptr);

    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(loadedScene);
    loadedScene->OnRuntimeStart();
    for (int i = 0; i < 3; ++i) {
        loadedScene->UpdateRuntime(1.0f / 60.0f);
    }

    auto* player = findByName("Player");
    ASSERT_NE(player, nullptr);
    EXPECT_NE(player->GetComponent<PlayerController>(), nullptr);
    EXPECT_NE(player->GetComponent<WeaponController>(), nullptr);
    EXPECT_NE(player->GetComponent<RuneCasterComponent>(), nullptr);
    EXPECT_NE(player->GetComponent<RunProgressionComponent>(), nullptr);
    EXPECT_NE(findByName("WaveDirector"), nullptr);
    EXPECT_NE(findByName("AlphaHUD"), nullptr);

    loadedScene->OnRuntimeStop();
    Engine::ResourceManager::SetAssetRoot(prevRoot);
    Engine::ResourceManager::ClearPathCache();
}

TEST(SandboxUnitTest, SceneSerializerJsonCloneSkipsPooledPropsAndAvoidsDuplication) {
    auto editorScene = Sandbox::AlphaRunScene::Create(42ULL);
    ASSERT_NE(editorScene, nullptr);
    const size_t editorEntityCount = editorScene->GetGameObjects().size();
    EXPECT_GT(editorEntityCount, 100u);

    const nlohmann::json snapshot = Engine::SceneSerializer(editorScene).SerializeToJson();
    ASSERT_TRUE(snapshot.contains("GameObjects"));
    EXPECT_LT(snapshot["GameObjects"].size(), 50u);

    auto runtimeScene = std::make_shared<Engine::Scene>(editorScene->GetName());
    ASSERT_TRUE(Engine::SceneSerializer(runtimeScene).DeserializeFromJson(snapshot));
    EXPECT_LT(runtimeScene->GetGameObjects().size(), 50u);

    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(runtimeScene);
    runtimeScene->OnRuntimeStart();
    runtimeScene->UpdateRuntime(1.0f / 60.0f);

    // Runtime scene regenerates procedural props once from seed without duplicating editor's pooled props
    // (small delta accounts for WaveDirector + AlphaHUD + prewarmed enemy pool)
    EXPECT_LE(runtimeScene->GetGameObjects().size(), editorEntityCount + 64u);
    runtimeScene->OnRuntimeStop();
}

TEST(SandboxUnitTest, TorchComponentRestoresVignetteOnDestroyAndEnemyUsesDeltaTime) {
    Engine::Scene scene("VignetteAndDtTestScene");
    auto* ppGo = scene.CreateGameObject("PostProcess");
    auto* pp = ppGo->AddComponent<Engine::PostProcessComponent>();
    pp->VignetteEnabled = false;
    pp->VignetteColor = { 0.10f, 0.20f, 0.30f };
    pp->VignetteIntensity = 0.15f;

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 20.0f, 0.0f, 0.0f };
    auto* stats = player->AddComponent<PlayerStatsComponent>();

    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;
    torch->Fuel = 15.0f; // Ash Frenzy

    auto* enemy = scene.CreateGameObject("NonRbGhoul");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* ai = enemy->AddComponent<EnemyAIController>();
    ai->ConfigureArchetype("enemy_ghoul");

    scene.OnRuntimeStart();
    // Step with dt = 0.1s (6x larger than 1/60) so non-RB movement scales with dt
    scene.UpdateRuntime(0.1f);

    EXPECT_TRUE(pp->VignetteEnabled);
    EXPECT_GT(pp->VignetteColor.r, 0.4f);
    EXPECT_GT(stats->MoveSpeed.TransientMultiplier, 1.0f);
    EXPECT_GT(enemy->GetTransform()->position.x, ai->GetStats().MoveSpeed * 0.05f);

    // Destroy torch mid-frenzy -> baseline vignette and speed must be restored
    scene.DestroyGameObject(socket);
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(pp->VignetteEnabled);
    EXPECT_FLOAT_EQ(pp->VignetteColor.r, 0.10f);
    EXPECT_FLOAT_EQ(pp->VignetteIntensity, 0.15f);
    EXPECT_FLOAT_EQ(stats->MoveSpeed.TransientMultiplier, 1.0f);

    scene.OnRuntimeStop();
}

TEST(SandboxUnitTest, PickupSpecAndPoolingReusesCollectedPickups) {
    Engine::Scene scene("PickupPoolTestScene");
    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* stats = player->AddComponent<PlayerStatsComponent>();

    EXPECT_FALSE(PickupComponent::GetSpec(PickupKind::WoodLog).MagnetizeToPlayer);
    EXPECT_TRUE(PickupComponent::GetSpec(PickupKind::AshEmber).MagnetizeToPlayer);
    EXPECT_FLOAT_EQ(PickupComponent::GetSpec(PickupKind::CrimsonBerry).DefaultHealAmount, 20.0f);

    auto* first = PickupComponent::SpawnPickup(scene, PickupKind::AshEmber, { 1.0f, 0.2f, 1.0f }, { 0.0f, 0.0f }, 5.0f);
    ASSERT_NE(first, nullptr);
    EXPECT_TRUE(first->IsPooled());
    EXPECT_TRUE(first->IsActive());

    auto* comp = first->GetComponent<PickupComponent>();
    ASSERT_NE(comp, nullptr);
    comp->OnTriggerEnter2D(player);
    EXPECT_EQ(stats->XP, 10);
    EXPECT_EQ(stats->RunAshes, 5);
    EXPECT_FALSE(first->IsActive());

    auto* second = PickupComponent::SpawnPickup(scene, PickupKind::AshEmber, { 2.0f, 0.2f, 2.0f }, { 0.0f, 0.0f }, 5.0f);
    EXPECT_EQ(second, first);
    EXPECT_TRUE(second->IsActive());

    second->GetComponent<PickupComponent>()->OnTriggerEnter2D(player);
    EXPECT_EQ(stats->XP, 20);
    EXPECT_EQ(stats->RunAshes, 10);
}

TEST(SandboxUnitTest, SceneContextCachesByUUIDAndHandlesDestroyedEntities) {
    Engine::Scene scene("SceneContextTest");
    Sandbox::SceneContext::Invalidate(scene);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* torchGo = scene.CreateGameObject("TorchSocket");
    torchGo->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = torchGo->AddComponent<TorchComponent>();

    auto* ppGo = scene.CreateGameObject("PostProcess");
    auto* pp = ppGo->AddComponent<Engine::PostProcessComponent>();

    auto* wdGo = scene.CreateGameObject("WaveDirector");
    auto* wd = wdGo->AddComponent<WaveDirectorComponent>();

    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), player);
    EXPECT_EQ(Sandbox::SceneContext::GetTorch<TorchComponent>(scene), torch);
    EXPECT_EQ(Sandbox::SceneContext::GetPostProcess<Engine::PostProcessComponent>(scene), pp);
    EXPECT_EQ(Sandbox::SceneContext::GetWaveDirector<WaveDirectorComponent>(scene), wd);

    // Destroy original player and create a replacement: SceneContext must invalidate stale UUID
    scene.DestroyGameObject(player);
    scene.FlushEntityLifecycleQueues();
    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), nullptr);

    auto* player2 = scene.CreateGameObject("Player2");
    player2->SetTag(Engine::EntityTag::Player);
    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), player2);

    Sandbox::SceneContext::Invalidate(scene);
}

TEST(SandboxUnitTest, ArenaStreamingDriverSkipsHarvestableScanWhenNoChunksLoad) {
    Engine::Scene scene("StreamingHarvestableTest");
    auto* terrain = scene.CreateGameObject("Terrain");
    terrain->AddComponent<Engine::TerrainChunkManager>(16.0f, 33u, 1, 2);

    auto* player = scene.CreateGameObject("Player");
    auto* driver = player->AddComponent<Sandbox::ArenaStreamingDriver>();

    auto* tree1 = scene.CreateGameObject("Tree1");
    tree1->SetTag(Engine::EntityTag::HarvestableTree);
    auto* chunkMgr = terrain->GetComponent<Engine::TerrainChunkManager>();
    driver->Update(1.0f / 60.0f);
    for (int i = 0; i < 16; ++i) {
        chunkMgr->FlushPendingGenerations();
        chunkMgr->DrainReadyPayloads();
        driver->Update(1.0f / 60.0f);
        if (chunkMgr->GetPendingUploadCount() == 0u && chunkMgr->GetLastFrameUploadCount() == 0u) {
            break;
        }
    }
    EXPECT_NE(tree1->GetComponent<HarvestableComponent>(), nullptr);

    // On steady frames where no new chunks load/upload, ArenaStreamingDriver skips full-scene harvestable scan
    auto* tree2 = scene.CreateGameObject("Tree2");
    tree2->SetTag(Engine::EntityTag::HarvestableTree);
    driver->Update(1.0f / 60.0f);
    EXPECT_EQ(tree2->GetComponent<HarvestableComponent>(), nullptr);

    Sandbox::SceneContext::Invalidate(scene);
}

TEST(SandboxUnitTest, AudioCueHelperCachesClipHandlesAndSupportsSpatialSfx) {
    Sandbox::ClearAudioCueCache();
    const auto prevRoot = Engine::ResourceManager::GetAssetRoot();
    Engine::ResourceManager::SetAssetRoot(std::filesystem::current_path() / "Sandbox");

    auto clip1 = Sandbox::GetCachedAudioClip("jump.wav");
    if (clip1) {
        EXPECT_EQ(Sandbox::GetCachedAudioClipCount(), 1u);
        auto clip2 = Sandbox::GetCachedAudioClip("jump.wav");
        EXPECT_EQ(clip1.get(), clip2.get());
        EXPECT_EQ(Sandbox::GetCachedAudioClipCount(), 1u);
    }
    // Safe no-op / spatial call even in headless test mode
    Sandbox::PlaySpatialSfx("jump.wav", { 2.0f, 0.0f, 3.0f }, 0.8f, 3.0f, 20.0f);

    Sandbox::ClearAudioCueCache();
    Engine::ResourceManager::SetAssetRoot(prevRoot);
}

TEST(SandboxUnitTest, SplitMixRngIsDeterministicPerRunSeed) {
    Sandbox::SplitMixRng a(12345ULL);
    Sandbox::SplitMixRng b(12345ULL);
    Sandbox::SplitMixRng c(99999ULL);

    for (int i = 0; i < 8; ++i) {
        const float va = a.NextFloat01();
        const float vb = b.NextFloat01();
        const float vc = c.NextFloat01();
        EXPECT_FLOAT_EQ(va, vb);
        EXPECT_GE(va, 0.0f);
        EXPECT_LT(va, 1.0f);
        if (i == 0) {
            EXPECT_NE(va, vc);
        }
    }
}

TEST(SandboxUnitTest, SceneContextNegativeCachesMissingLookupsAndInvalidates) {
    Engine::Scene scene("SceneContextTest");
    Sandbox::SceneContext::Invalidate(scene);

    EXPECT_EQ(Sandbox::SceneContext::GetWaveDirector<Sandbox::WaveDirectorComponent>(scene), nullptr);
    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), nullptr);
    glm::vec2 posXZ{ -1.0f, -1.0f };
    EXPECT_FALSE(Sandbox::SceneContext::TryGetPlayerPosXZ(scene, posXZ));

    auto* playerGo = scene.CreateGameObject("Player");
    playerGo->SetTag(Engine::EntityTag::Player);
    playerGo->GetTransform()->position = { 4.5f, 0.0f, -7.25f };

    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), playerGo);
    EXPECT_TRUE(Sandbox::SceneContext::TryGetPlayerPosXZ(scene, posXZ));
    EXPECT_FLOAT_EQ(posXZ.x, 4.5f);
    EXPECT_FLOAT_EQ(posXZ.y, -7.25f);

    auto* wdGo = scene.CreateGameObject("WaveDirector");
    auto* wd = wdGo->AddComponent<Sandbox::WaveDirectorComponent>();
    EXPECT_EQ(Sandbox::SceneContext::GetWaveDirector<Sandbox::WaveDirectorComponent>(scene), wd);

    Sandbox::SceneContext::Invalidate(scene);
    EXPECT_EQ(Sandbox::SceneContext::GetPlayer(scene), playerGo);
    Sandbox::SceneContext::ClearAll();
}

} // namespace
