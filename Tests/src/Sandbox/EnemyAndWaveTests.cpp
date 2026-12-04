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

TEST(SandboxUnitTest, EnemyAIStatesYieldDuringStunAndDissolveOnDeath) {
    Engine::Scene scene("EnemyAIStateTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };

    auto* ghoul = scene.CreateGameObject("Ghoul");
    ghoul->GetTransform()->position = { 6.0f, 0.0f, 0.0f };
    auto* sr = ghoul->AddComponent<Engine::SpriteRenderer>();
    auto* rb = ghoul->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    ghoul->AddComponent<Engine::CircleCollider2D>()->Radius = 0.40f;
    auto* ai = ghoul->AddComponent<EnemyAIController>();
    ai->EnemyId = "enemy_ghoul";

    scene.OnRuntimeStart();
    EXPECT_FLOAT_EQ(ai->GetStats().Health, 35.0f);
    EXPECT_FLOAT_EQ(ai->GetStats().Mass, 25.0f);
    EXPECT_EQ(ai->GetCurrentState(), EnemyAIState::Chase);

    for (int i = 0; i < 15; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_LT(ghoul->GetTransform()->position.x, 5.9f);

    // Knockback + Stun yields velocity control to Box2D
    auto* health = ghoul->GetComponent<HealthComponent>();
    ASSERT_NE(health, nullptr);
    const float xBeforeKnockback = ghoul->GetTransform()->position.x;
    DamageEvent kbEvt;
    kbEvt.Amount = 10.0f;
    kbEvt.ImpulseXZ = { 80.0f, 0.0f };
    kbEvt.StunDuration = 0.50f;
    EXPECT_TRUE(health->ApplyDamage(kbEvt));
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(ai->GetCurrentState(), EnemyAIState::Stunned);
    for (int i = 0; i < 10; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_GT(ghoul->GetTransform()->position.x, xBeforeKnockback);

    // Lethal damage transitions to Dying with 0.45s RND-01 dissolve
    DamageEvent lethal;
    lethal.Amount = 100.0f;
    EXPECT_TRUE(health->ApplyDamage(lethal));
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(ai->GetCurrentState(), EnemyAIState::Dying);
    for (int i = 0; i < 12; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_GT(sr->GetDissolveAmount(), 0.2f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, EnemyAIThrallPrioritizesBarricadeAndJiangshiHopsOverIt) {
    Engine::Scene scene("ThrallAndJiangshiTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    player->AddComponent<PlayerStatsComponent>();

    auto* bar = scene.CreateGameObject("Splinter Barricade");
    bar->GetTransform()->position = { 2.5f, 0.0f, 0.0f };
    bar->AddComponent<DeployableStructureComponent>()->SetKind(Engine::RadialWheelItem::SplinterBarricade);
    auto* barHealth = bar->GetComponent<HealthComponent>();
    ASSERT_NE(barHealth, nullptr);

    auto* thrall = scene.CreateGameObject("Thrall");
    thrall->GetTransform()->position = { 3.5f, 0.0f, 0.0f };
    auto* tRb = thrall->AddComponent<Engine::Rigidbody2D>();
    tRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    thrall->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto* thrallAI = thrall->AddComponent<EnemyAIController>();
    thrallAI->ConfigureArchetype("enemy_thrall");

    auto* jiangshi = scene.CreateGameObject("Jiangshi");
    jiangshi->GetTransform()->position = { 4.2f, 0.0f, 1.0f };
    auto* jRb = jiangshi->AddComponent<Engine::Rigidbody2D>();
    jRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    jRb->UseGravityY = true;
    jiangshi->AddComponent<Engine::CircleCollider2D>()->Radius = 0.40f;
    auto* jiangshiAI = jiangshi->AddComponent<EnemyAIController>();
    jiangshiAI->ConfigureArchetype("enemy_jiangshi");
    jiangshiAI->HopCooldown = 0.1f;

    scene.OnRuntimeStart();
    EXPECT_FLOAT_EQ(thrallAI->GetStats().Health, 50.0f);
    EXPECT_FLOAT_EQ(jiangshiAI->GetStats().Health, 65.0f);

    bool jiangshiWentAirborne = false;
    bool sawLandingRing = false;
    for (int i = 0; i < 120; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
        if (jRb->VerticalVelocity > 1.0f) {
            jiangshiWentAirborne = true;
        }
        if (jiangshiAI->HasLandingIndicator()) {
            sawLandingRing = true;
        }
    }

    EXPECT_LT(barHealth->CurrentHP, 120.0f);
    EXPECT_TRUE(jiangshiWentAirborne);
    EXPECT_TRUE(sawLandingRing);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, EnemyAIWispSiphonsTorchFuelAndWendigoDropsAshJackpot) {
    Engine::Scene scene("WispAndWendigoTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    player->AddComponent<Engine::PointLightComponent>();
    player->AddComponent<PlayerStatsComponent>();
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;

    auto* wisp = scene.CreateGameObject("Wisp");
    wisp->GetTransform()->position = { 5.5f, 0.0f, 0.0f };
    auto* wRb = wisp->AddComponent<Engine::Rigidbody2D>();
    wRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    wisp->AddComponent<Engine::CircleCollider2D>()->Radius = 0.35f;
    auto* wispAI = wisp->AddComponent<EnemyAIController>();
    wispAI->ConfigureArchetype("enemy_wisp");

    auto* wendigo = scene.CreateGameObject("Wendigo");
    wendigo->GetTransform()->position = { 8.0f, 0.0f, 0.0f };
    auto* eRb = wendigo->AddComponent<Engine::Rigidbody2D>();
    eRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    wendigo->AddComponent<Engine::CircleCollider2D>()->Radius = 0.60f;
    auto* wendigoAI = wendigo->AddComponent<EnemyAIController>();
    wendigoAI->ConfigureArchetype("enemy_wendigo");

    scene.OnRuntimeStart();
    EXPECT_FLOAT_EQ(wispAI->GetStats().Health, 20.0f);
    EXPECT_FLOAT_EQ(wispAI->GetStats().LightVulnerability, 2.0f);
    EXPECT_FLOAT_EQ(wendigoAI->GetStats().Health, 180.0f);
    EXPECT_FLOAT_EQ(wendigoAI->GetStats().Mass, 90.0f);

    // Step 1.0s -> Wisp darts in and siphons -8 Torch Fuel
    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_LE(torch->Fuel, 92.0f);

    // Defeat Apex Wendigo -> drops guaranteed 5 AshEmber + 1 CrimsonBerry jackpot
    DamageEvent lethal;
    lethal.Amount = 300.0f;
    EXPECT_TRUE(wendigo->GetComponent<HealthComponent>()->ApplyDamage(lethal));
    EXPECT_GE(scene.FindGameObjectsWithTag(Engine::EntityTag::ResourcePickup).size(), 6u);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, WaveDirectorProgressesPhasesSpawnsPooledInDarknessAndTriggersDawn) {
    Engine::Scene scene("WaveDirectorTestScene");

    auto* moonGo = scene.CreateGameObject("MoonLight");
    auto* moon = moonGo->AddComponent<Engine::DirectionalLightComponent>();
    moon->SunIntensity = 0.25f;

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* torchLight = player->AddComponent<Engine::PointLightComponent>();
    torchLight->Radius = 7.5f;
    torchLight->Intensity = 2.2f;
    torchLight->Semantic = Engine::LightSemantic::SafeLifeline;

    auto* dirGo = scene.CreateGameObject("WaveDirector");
    auto* director = dirGo->AddComponent<WaveDirectorComponent>();
    bool dawnFired = false;
    director->OnDawnVictory = [&]() { dawnFired = true; };

    scene.OnRuntimeStart();
    scene.UpdateRuntime(1.0f / 60.0f);

    EXPECT_EQ(director->GetCurrentPhase(), NightPhase::Dusk);

    // Pooled enemy spawns outside SafeLifeline light & outside camera frustum (>= 11.5m)
    auto* ghoul = director->SpawnPooledEnemy("enemy_ghoul");
    ASSERT_NE(ghoul, nullptr);
    const glm::vec3 gPos = ghoul->GetTransform()->GetWorldPosition();
    EXPECT_FALSE(scene.EvaluateIlluminationAtXZ({ gPos.x, gPos.z }).IsInSafeLight(0.05f));
    EXPECT_GE(glm::length(glm::vec2(gPos.x, gPos.z)), 11.0f);

    // 1:15 -> Deep Night dims MoonLight
    director->AdvanceClockForTest(76.0f);
    EXPECT_EQ(director->GetCurrentPhase(), NightPhase::DeepNight);
    EXPECT_LT(moon->SunIntensity, 0.20f);

    // 2:45 -> Umbral Surge spawns Apex Wendigo boss
    director->AdvanceClockForTest(166.0f);
    EXPECT_EQ(director->GetCurrentPhase(), NightPhase::UmbralSurge);
    ASSERT_NE(director->GetActiveBoss(), nullptr);
    EXPECT_EQ(director->GetActiveBoss()->GetComponent<EnemyAIController>()->EnemyId, "enemy_wendigo");

    // 4:15 -> Eclipse Climax
    director->AdvanceClockForTest(256.0f);
    EXPECT_EQ(director->GetCurrentPhase(), NightPhase::EclipseClimax);

    // 5:00 -> Dawn Break triggers golden sunrise & dissolves remaining enemies
    director->AdvanceClockForTest(300.0f);
    EXPECT_EQ(director->GetCurrentPhase(), NightPhase::DawnBreak);
    EXPECT_TRUE(director->IsVictory());
    EXPECT_TRUE(dawnFired);
    EXPECT_GE(moon->SunIntensity, 1.0f);
    EXPECT_TRUE(ghoul->GetComponent<HealthComponent>()->IsDying());

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, WaveDirectorTracksTwinBossesByUUIDWithoutUAF) {
    Engine::Scene scene("TwinBossUUIDTestScene");
    auto* dirGo = scene.CreateGameObject("WaveDirector");
    auto* director = dirGo->AddComponent<WaveDirectorComponent>();
    scene.OnRuntimeStart();

    auto* boss1 = director->SpawnPooledEnemy("enemy_wendigo");
    auto* boss2 = director->SpawnPooledEnemy("enemy_wendigo");
    ASSERT_NE(boss1, nullptr);
    ASSERT_NE(boss2, nullptr);
    EXPECT_EQ(director->GetActiveBossCount(), 2u);
    EXPECT_EQ(director->GetActiveBoss(), boss1);

    // Destroy boss1 -> GetActiveBoss() safely falls back to boss2 without UAF
    scene.DestroyGameObject(boss1);
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(director->GetActiveBossCount(), 1u);
    EXPECT_EQ(director->GetActiveBoss(), boss2);

    // Destroy boss2 -> GetActiveBoss() returns nullptr cleanly
    scene.DestroyGameObject(boss2);
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(director->GetActiveBossCount(), 0u);
    EXPECT_EQ(director->GetActiveBoss(), nullptr);

    scene.OnRuntimeStop();
}

TEST(SandboxUnitTest, EnemyArchetypeRegistryResolvesKnownIdsAndFallsBackByDefinitionArchetype) {
    EXPECT_STREQ(Sandbox::EnemyArchetypeRegistry::Resolve("enemy_ghoul").GetTexturePath(), "assets/diorama/ghoul.png");
    EXPECT_STREQ(Sandbox::EnemyArchetypeRegistry::Resolve("enemy_thrall").GetTexturePath(), "assets/diorama/thrall.png");
    EXPECT_STREQ(Sandbox::EnemyArchetypeRegistry::Resolve("enemy_jiangshi").GetTexturePath(), "assets/diorama/jiangshi.png");
    EXPECT_STREQ(Sandbox::EnemyArchetypeRegistry::Resolve("enemy_wisp").GetTexturePath(), "assets/diorama/blight_wisp.png");
    EXPECT_STREQ(Sandbox::EnemyArchetypeRegistry::Resolve("enemy_wendigo").GetTexturePath(), "assets/diorama/wendigo.png");

    // Fallback by EnemyDefinition::Archetype for future data-driven enemy IDs
    const auto& customJumper = Sandbox::EnemyArchetypeRegistry::Resolve("enemy_custom_hopper", "Jumper");
    EXPECT_FLOAT_EQ(customJumper.GetWindupSpec().DurationSec, 0.35f);
    const auto& customBoss = Sandbox::EnemyArchetypeRegistry::Resolve("enemy_custom_boss", "EliteStalker");
    EXPECT_EQ(customBoss.GetWindupSpec().Flash, Engine::SpriteRenderer::FlashMode::CrimsonImpact);
}

TEST(SandboxUnitTest, SceneBootstrapRegistryResolvesAndBindsWithoutWaveDirectorInHub) {
    auto hub = Sandbox::AlphaRunScene::CreateSanctuaryHubScene();
    auto run = Sandbox::AlphaRunScene::Create(77ULL);
    Engine::Scene village("Cult Diorama Clearing");

    auto hubBoot = Sandbox::SceneBootstrapRegistry::Resolve(*hub);
    auto runBoot = Sandbox::SceneBootstrapRegistry::Resolve(*run);
    auto villageBoot = Sandbox::SceneBootstrapRegistry::Resolve(village);

    EXPECT_STREQ(hubBoot->GetName(), "SanctuaryHubBootstrapper");
    EXPECT_STREQ(runBoot->GetName(), "AlphaRunBootstrapper");
    EXPECT_STREQ(villageBoot->GetName(), "DemoVillageBootstrapper");

    Sandbox::SceneBootstrapRegistry::BindScene(hub);
    Engine::GameObject* player = hub->FindFirstGameObjectWithTag(Engine::EntityTag::Player);
    ASSERT_NE(player, nullptr);
    EXPECT_NE(player->GetComponent<Engine::SpriteRenderer>(), nullptr);
    EXPECT_NE(player->GetComponent<Engine::CameraComponent>(), nullptr);

    bool hasWaveDirector = false;
    for (const auto& go : hub->GetGameObjects()) {
        if (go && go->GetComponent<WaveDirectorComponent>()) {
            hasWaveDirector = true;
        }
    }
    EXPECT_FALSE(hasWaveDirector);
}

TEST(SandboxUnitTest, WaveDirectorNightPhaseConfigTableCoversAllPhases) {
    Engine::Scene scene("PhaseConfigTestScene");
    auto* wdGo = scene.CreateGameObject("WaveDirector");
    auto* wd = wdGo->AddComponent<WaveDirectorComponent>();

    const auto& configs = wd->GetPhaseConfigs();
    ASSERT_EQ(configs.size(), 5u);
    EXPECT_EQ(configs[0].Phase, NightPhase::Dusk);
    EXPECT_EQ(configs[1].Phase, NightPhase::DeepNight);
    EXPECT_EQ(configs[2].Phase, NightPhase::UmbralSurge);
    EXPECT_EQ(configs[3].Phase, NightPhase::EclipseClimax);
    EXPECT_EQ(configs[4].Phase, NightPhase::DawnBreak);
    EXPECT_TRUE(configs[4].TriggersDawnVictory);
    for (size_t i = 0; i < 4; ++i) {
        EXPECT_FALSE(configs[i].WeightedPool.empty());
        EXPECT_LT(configs[i].StartTimeSec, configs[i + 1].StartTimeSec);
    }
}

TEST(SandboxUnitTest, EnemyAIControllerTracksConfiguredIdAcrossPoolReacquire) {
    Engine::Scene scene("EnemyPoolReacquireTest");
    auto* enemy = scene.CreateGameObject("Ghoul");
    enemy->AddComponent<Engine::SpriteRenderer>();
    auto* ai = enemy->AddComponent<EnemyAIController>();
    ai->ConfigureArchetype("enemy_ghoul");
    EXPECT_EQ(ai->GetConfiguredId(), "enemy_ghoul");

    auto* sr = enemy->GetComponent<Engine::SpriteRenderer>();
    auto sentinelTex = Engine::ResourceManager::Load<Engine::Texture>("assets/diorama/hero_lamb.png");
    sr->SetTexture(sentinelTex);

    // Same EnemyId on pool reacquire must skip texture reload, preserving sentinelTex
    ai->OnPoolAcquire();
    EXPECT_EQ(ai->GetConfiguredId(), "enemy_ghoul");
    EXPECT_EQ(sr->GetTexture().get(), sentinelTex.get());

    // Switching to a different archetype updates m_ConfiguredId
    ai->ConfigureArchetype("enemy_wendigo");
    EXPECT_EQ(ai->GetConfiguredId(), "enemy_wendigo");
}

TEST(SandboxUnitTest, WaveDirectorPrunesDeadBossUUIDs) {
    Engine::Scene scene("BossPruneTest");
    Sandbox::SceneContext::Invalidate(scene);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);

    auto* wdGo = scene.CreateGameObject("WaveDirector");
    auto* wd = wdGo->AddComponent<Sandbox::WaveDirectorComponent>();
    scene.OnRuntimeStart();

    Engine::GameObject* boss = wd->SpawnPooledEnemy("enemy_wendigo");
    ASSERT_NE(boss, nullptr);
    EXPECT_EQ(wd->GetActiveBossCount(), 1u);
    EXPECT_EQ(wd->GetActiveBoss(), boss);

    boss->SetActive(false);
    scene.Update(0.016f);
    EXPECT_EQ(wd->GetActiveBossCount(), 0u);
    EXPECT_EQ(wd->GetActiveBoss(), nullptr);

    scene.OnRuntimeStop();
    Sandbox::SceneContext::Invalidate(scene);
}

TEST(SandboxUnitTest, WaveSpawnedEnemiesDynamicWithStaggeredSteeringAndWindupFlashReset) {
    Engine::Scene scene("WaveDynamicAndAISafetyScene");
    Sandbox::SceneContext::Invalidate(scene);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };

    auto* wdGo = scene.CreateGameObject("WaveDirector");
    auto* wd = wdGo->AddComponent<Sandbox::WaveDirectorComponent>();
    scene.OnRuntimeStart();

    // 1. Pooled wave enemies must have BodyType::Dynamic and move on knockback impulse
    Engine::GameObject* enemyForFlashTest = nullptr;
    Engine::GameObject* enemyForDynamicTest = nullptr;
    for (int i = 0; i < 6; ++i) {
        Engine::GameObject* enemy = wd->SpawnPooledEnemy("enemy_ghoul");
        ASSERT_NE(enemy, nullptr);
        auto* rb = enemy->GetComponent<Engine::Rigidbody2D>();
        ASSERT_NE(rb, nullptr);
        EXPECT_EQ(rb->Type, Engine::Rigidbody2D::BodyType::Dynamic);
        if (i == 0) {
            enemyForFlashTest = enemy;
        } else if (i == 1) {
            enemyForDynamicTest = enemy;
        }
        enemy->GetTransform()->position = { 8.0f + static_cast<float>(i), 0.0f, 0.0f };
    }

    ASSERT_NE(enemyForDynamicTest, nullptr);
    ASSERT_NE(enemyForFlashTest, nullptr);
    scene.UpdateRuntime(1.0f / 60.0f);

    const float startX = enemyForDynamicTest->GetTransform()->position.x;
    enemyForDynamicTest->GetComponent<Engine::Rigidbody2D>()->ApplyImpulseXZ(12.0f, 0.0f);
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_GT(enemyForDynamicTest->GetTransform()->position.x, startX + 0.005f);

    // 2. Staggered steering keeps UUID % 4 spread instead of resetting every enemy to 0.08s on frame 1
    std::vector<Engine::GameObject*> spawnedEnemies = scene.FindGameObjectsWithTag(Engine::EntityTag::Enemy);
    float minTimer = 10.0f;
    float maxTimer = 0.0f;
    for (auto* e : spawnedEnemies) {
        if (auto* ai = e->GetComponent<Sandbox::EnemyAIController>()) {
            minTimer = std::min(minTimer, ai->GetSteeringTimer());
            maxTimer = std::max(maxTimer, ai->GetSteeringTimer());
        }
    }
    EXPECT_GT(maxTimer - minTimer, 0.01f);

    // 3. Interrupting Windup via Stunned clears SpriteRenderer flash amount
    enemyForFlashTest->GetTransform()->position = { 0.8f, 0.0f, 0.0f };
    scene.Update(0.016f);
    auto* ai = enemyForFlashTest->GetComponent<Sandbox::EnemyAIController>();
    auto* sr = enemyForFlashTest->GetComponent<Engine::SpriteRenderer>();
    ASSERT_NE(ai, nullptr);
    ASSERT_NE(sr, nullptr);
    EXPECT_EQ(ai->GetCurrentState(), Sandbox::EnemyAIState::Windup);
    EXPECT_GT(sr->GetFlashAmount(), 0.5f);

    if (auto* bowl = enemyForFlashTest->GetComponent<Sandbox::KineticBowlingComponent>()) {
        bowl->Launch(0.5f);
    }
    scene.Update(0.016f);
    EXPECT_EQ(ai->GetCurrentState(), Sandbox::EnemyAIState::Stunned);
    EXPECT_FLOAT_EQ(sr->GetFlashAmount(), 0.0f);

    scene.OnRuntimeStop();
    Sandbox::SceneContext::Invalidate(scene);
}

} // namespace
