#include <gtest/gtest.h>
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Core/ResourceManager.h"
#include "Engine/Core/Time.h"
#include "Engine/Data/GameplayData.h"
#include "Engine/Data/SaveManager.h"
#include "Engine/Utils/CutoutProcessor.h"
#include "Engine/Particles/DecalManager.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Physics/PhysicsComponents.h"
#include "Engine/Physics/PhysicsLayer.h"
#include "Engine/Renderer/PerspectiveCamera.h"
#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/FoliageWindComponents.h"
#include "Engine/Scene/Components/PostProcessComponent.h"
#include "Engine/Scene/Components/SquashStretchComponent.h"
#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/EntityTag.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/SceneSerializer.h"
#include "Engine/Terrain/TerrainChunkManager.h"
#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/UI/UIButtonComponent.h"
#include "Engine/UI/UILabel.h"
#include "Engine/UI/UIMinimapComponent.h"
#include "Engine/UI/UIPanel.h"
#include "Engine/UI/UIRadialWheelComponent.h"
#include "Scene/AlphaRunScene.h"
#include "Scene/ISceneBootstrapper.h"
#include "Scene/SceneBootstrapRegistry.h"
#include "Scene/ScenePrefabs.h"
#include "Scripts/AlphaHUDController.h"
#include "Scripts/ArenaStreamingDriver.h"
#include "Scripts/AudioCueHelper.h"
#include "Scripts/BarricadeBehavior.h"
#include "Scripts/BranchDraftOverlay.h"
#include "Scripts/ChronosRuneStrategy.h"
#include "Scripts/CombatDamageHelper.h"
#include "Scripts/CombatFrameCache.h"
#include "Scripts/CombatMath.h"
#include "Scripts/CombatTypes.h"
#include "Scripts/ConsecrationRuneStrategy.h"
#include "Scripts/ConsecrationZoneComponent.h"
#include "Scripts/DeployableRegistry.h"
#include "Scripts/DeployableStructureComponent.h"
#include "Scripts/EnemyAIController.h"
#include "Scripts/EnemyArchetypeRegistry.h"
#include "Scripts/FlarePegBehavior.h"
#include "Scripts/HalberdWeaponBehavior.h"
#include "Scripts/HarvestableComponent.h"
#include "Scripts/HealthComponent.h"
#include "Scripts/IDeployableBehavior.h"
#include "Scripts/IEnemyArchetype.h"
#include "Scripts/IInteractableBehavior.h"
#include "Scripts/IRuneStrategy.h"
#include "Scripts/IUIOverlay.h"
#include "Scripts/IWeaponBehavior.h"
#include "Scripts/IgnitionRuneStrategy.h"
#include "Scripts/KineticBowlingComponent.h"
#include "Scripts/MaulWeaponBehavior.h"
#include "Scripts/PickupComponent.h"
#include "Scripts/PlayerController.h"
#include "Scripts/PlayerInteractionSensor.h"
#include "Scripts/PlayerStatsComponent.h"
#include "Scripts/RootAltarBehavior.h"
#include "Scripts/RuneCasterComponent.h"
#include "Scripts/RunePedestalBehavior.h"
#include "Scripts/RuneRegistry.h"
#include "Scripts/RunProgressionComponent.h"
#include "Scripts/RunSessionManager.h"
#include "Scripts/RunSummaryController.h"
#include "Scripts/RunSummaryOverlay.h"
#include "Scripts/RunTransitionService.h"
#include "Scripts/SanctuaryStationComponent.h"
#include "Scripts/SceneContext.h"
#include "Scripts/CameraController.h"
#include "Scripts/ShockwaveRingComponent.h"
#include "Scripts/ShockwaveRuneStrategy.h"
#include "Scripts/SickleWeaponBehavior.h"
#include "Scripts/SimulationPauseStack.h"
#include "Scripts/SplinterProjectileComponent.h"
#include "Scripts/SplitMixRng.h"
#include "Scripts/StatModifierRegistry.h"
#include "Scripts/StatusEffectsComponent.h"
#include "Scripts/StructurePlacerComponent.h"
#include "Scripts/TarSiphonBehavior.h"
#include "Scripts/ThumperBehavior.h"
#include "Scripts/TorchComponent.h"
#include "Scripts/UmbralGateBehavior.h"
#include "Scripts/WaveDirectorComponent.h"
#include "Scripts/WeaponArchetypeRegistry.h"
#include "Scripts/WeaponController.h"
#include "Scripts/WeaponRackBehavior.h"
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

TEST(SandboxUnitTest, PlayerControllerAwakeAndIdleFixedUpdate) {
    Engine::Scene scene("PlayerControllerTestScene");
    auto* player = scene.CreateGameObject("Player");
    auto* rb = player->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    player->AddComponent<Engine::CircleCollider2D>();
    auto* controller = player->AddComponent<PlayerController>();

    scene.OnRuntimeStart();
    EXPECT_EQ(controller->GetMovementInput(), glm::vec3(0.0f));
    EXPECT_FLOAT_EQ(controller->m_DustProps.lifeTime, 0.45f);

    rb->SetVelocityXZ(4.0f, 0.0f);
    scene.UpdateRuntime(1.0f / 60.0f);
    // Idle braking reduces velocity toward 0
    EXPECT_LT(glm::length(rb->GetVelocityXZ()), 4.0f);
    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, CameraControllerDeadzoneAndSmoothFollow) {
    Engine::Scene scene("CameraControllerTestScene");
    auto* player = scene.CreateGameObject("Player");
    player->GetTransform()->position = { 5.0f, 0.0f, -3.0f };

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 0.0f });

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    auto* camCtrl = player->AddComponent<CameraController>();
    camCtrl->camera = &cam;
    camCtrl->deadzone = { 1.4f, 1.0f };
    camCtrl->smoothSpeed = 10.0f;

    camCtrl->Update(0.1f);
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
    const glm::vec3 focalAfter = cam.GetFocalPoint();
    EXPECT_GT(focalAfter.x, 0.0f);
    EXPECT_LT(focalAfter.z, 0.0f);
    EXPECT_FLOAT_EQ(focalAfter.y, 0.0f);
}

TEST(SandboxUnitTest, PlayerControllerDodgeRollCooldownInvulnAndVaulting) {
    Engine::Scene scene("PlayerDodgeTestScene");
    auto* player = scene.CreateGameObject("Player");
    auto* rb = player->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    rb->UseGravityY = true;
    player->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    auto* ps = player->AddComponent<Engine::ParticleSystem>(64);
    auto* controller = player->AddComponent<PlayerController>();

    scene.OnRuntimeStart();
    EXPECT_FALSE(controller->IsDodging());
    EXPECT_FALSE(controller->IsInvulnerable());

    EXPECT_TRUE(controller->TriggerDodgeRoll({ 1.0f, 0.0f }));
    EXPECT_TRUE(controller->IsDodging());
    EXPECT_TRUE(controller->IsInvulnerable());
    EXPECT_GT(controller->GetDodgeCooldownRemaining(), 0.5f);
    EXPECT_GT(rb->GetVelocityXZ().x, 10.0f);
    EXPECT_TRUE(rb->IsAirborne());
    EXPECT_EQ(ps->GetActiveParticleCount(), 6u);

    // Immediate re-dodge blocked by 0.65s cooldown
    EXPECT_FALSE(controller->TriggerDodgeRoll({ -1.0f, 0.0f }));

    // Advance past 0.22s dodge duration (still inside 0.65s cooldown)
    for (int i = 0; i < 16; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(controller->IsDodging());
    EXPECT_FALSE(controller->IsInvulnerable());
    EXPECT_GT(controller->GetDodgeCooldownRemaining(), 0.0f);
    EXPECT_FALSE(controller->TriggerDodgeRoll({ 0.0f, 1.0f }));

    // Advance past remaining 0.65s cooldown
    for (int i = 0; i < 30; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FLOAT_EQ(controller->GetDodgeCooldownRemaining(), 0.0f);
    EXPECT_TRUE(controller->TriggerDodgeRoll({ 0.0f, 1.0f }));

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, PlayerControllerSurfaceFootworkModulatesSpeedAndDamping) {
    Engine::Scene scene("PlayerSurfaceTestScene");
    auto* terrainGo = scene.CreateGameObject("ArenaTerrain");
    auto* terrain = terrainGo->AddComponent<Engine::TerrainComponent>(16.0f, 16.0f, 32u, 32u);
    // Layer 2 = Tar (slows movement & increases damping), Layer 4 = Cobble (fast)
    terrain->FillLayer(2u);

    auto* player = scene.CreateGameObject("Player");
    player->GetTransform()->position = { 8.0f, 0.0f, 8.0f };
    auto* rb = player->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    player->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    auto* controller = player->AddComponent<PlayerController>();

    scene.OnRuntimeStart();
    scene.UpdateRuntime(1.0f / 60.0f);
    const float tarSpeed = controller->GetEffectiveMoveSpeed();
    const float tarDamping = rb->GetLinearDamping();

    terrain->FillLayer(4u);
    scene.UpdateRuntime(1.0f / 60.0f);
    const float cobbleSpeed = controller->GetEffectiveMoveSpeed();
    const float cobbleDamping = rb->GetLinearDamping();

    EXPECT_GT(cobbleSpeed, tarSpeed);
    EXPECT_GT(tarDamping, cobbleDamping);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, PlayerControllerAimSocketsAndCameraIntegration) {
    Engine::Scene scene("PlayerSocketsCameraTestScene");
    auto* player = scene.CreateGameObject("Player");
    auto* sr = player->AddComponent<Engine::SpriteRenderer>();
    auto* camComp = player->AddComponent<Engine::CameraComponent>();
    auto* controller = player->AddComponent<PlayerController>();

    auto* torchSocket = scene.CreateGameObject("TorchSocket");
    torchSocket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* weaponSocket = scene.CreateGameObject("WeaponSocket");
    weaponSocket->GetTransform()->SetParent(player->GetTransform(), false);

    // Facing left via dodge roll updates m_LastFacingXZ -> FlipX = true and negative X socket offset
    scene.OnRuntimeStart();
    EXPECT_TRUE(controller->TriggerDodgeRoll({ -1.0f, 0.0f }));
    scene.UpdateRuntime(1.0f / 60.0f);

    EXPECT_TRUE(sr->GetFlipX());
    EXPECT_LT(torchSocket->GetTransform()->position.x, -0.4f);
    EXPECT_LT(weaponSocket->GetTransform()->position.x, -0.5f);
    EXPECT_LT(camComp->GetTargetAimDirection().x, -0.5f);

    controller->TriggerImpactFeedback(0.45f, { 0.5f, -0.25f });
    EXPECT_GT(camComp->GetTrauma(), 0.4f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, WeaponControllerDataDrivenStatsAndSwingLifecycle) {
    ASSERT_TRUE(Engine::GameplayData::Init("Sandbox/assets/data"));

    Engine::Scene scene("WeaponLifecycleTestScene");
    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    player->AddComponent<PlayerController>();
    auto* wc = player->AddComponent<WeaponController>();

    auto* enemy = scene.CreateGameObject("Ghoul");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->SetLayer(Engine::EntityLayer::Enemy);
    enemy->GetTransform()->position = { 0.0f, 0.0f, 1.5f };
    auto* enemyRb = enemy->AddComponent<Engine::Rigidbody2D>();
    enemyRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    auto* enemyTarget = enemy->AddComponent<HealthComponent>();
    enemyTarget->ResetHealth(100.0f);
    auto* enemyBowling = enemy->AddComponent<KineticBowlingComponent>();

    scene.OnRuntimeStart();

    EXPECT_TRUE(wc->EquipWeapon("weapon_halberd_t1"));
    EXPECT_FLOAT_EQ(wc->GetEquippedWeapon().Reach, 3.5f);
    EXPECT_TRUE(wc->EquipWeapon("weapon_sickle_t1"));
    EXPECT_FLOAT_EQ(wc->GetEquippedWeapon().AttackRate, 2.0f);
    EXPECT_TRUE(wc->EquipWeapon("weapon_maul_t1"));
    EXPECT_FLOAT_EQ(wc->GetEquippedWeapon().KnockbackImpulse, 22.0f);

    // Aim +Z toward the Ghoul at (0, 0, 1.5)
    wc->SetAimOverrideXZ({ 0.0f, 1.0f });
    EXPECT_TRUE(wc->RequestAttack());
    EXPECT_EQ(wc->GetSwingPhase(), WeaponController::SwingPhase::Windup);

    // Requesting during Windup buffers the follow-up swing
    EXPECT_FALSE(wc->RequestAttack());
    EXPECT_TRUE(wc->IsAttackBuffered());

    // Advance past Windup (~0.31s for Maul) to trigger ActiveCleave
    for (int i = 0; i < 22; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_EQ(wc->GetLastHitCount(), 1u);
    EXPECT_LT(enemyTarget->CurrentHP, 100.0f);
    EXPECT_TRUE(enemyBowling->IsLaunched());
    EXPECT_GT(enemyRb->GetVelocityXZ().y, 1.0f);

    scene.OnRuntimeStop();
    Engine::GameplayData::Shutdown();
}

TEST(SandboxUnitTest, KineticBowlingEnemyDominoAndWallSlam) {
    Engine::Scene scene("KineticBowlingDominoTestScene");

    auto* enemyA = scene.CreateGameObject("EnemyA");
    enemyA->SetTag(Engine::EntityTag::Enemy);
    enemyA->SetLayer(Engine::EntityLayer::Enemy);
    enemyA->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* rbA = enemyA->AddComponent<Engine::Rigidbody2D>();
    rbA->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    rbA->LinearDamping = 0.0f;
    enemyA->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto* targetA = enemyA->AddComponent<HealthComponent>();
    targetA->ResetHealth(200.0f);
    auto* bowlingA = enemyA->AddComponent<KineticBowlingComponent>();

    auto* enemyB = scene.CreateGameObject("EnemyB");
    enemyB->SetTag(Engine::EntityTag::Enemy);
    enemyB->SetLayer(Engine::EntityLayer::Enemy);
    enemyB->GetTransform()->position = { 1.4f, 0.0f, 0.0f };
    auto* rbB = enemyB->AddComponent<Engine::Rigidbody2D>();
    rbB->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemyB->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    enemyB->AddComponent<Engine::SpriteRenderer>();
    auto* targetB = enemyB->AddComponent<HealthComponent>();
    targetB->ResetHealth(200.0f);
    enemyB->AddComponent<KineticBowlingComponent>();

    auto* tree = scene.CreateGameObject("PineTree");
    tree->SetTag(Engine::EntityTag::HarvestableTree);
    tree->SetLayer(Engine::EntityLayer::Environment);
    tree->GetTransform()->position = { -1.5f, 0.0f, 5.0f };
    tree->AddComponent<Engine::BoxCollider2D>()->size = { 0.8f, 0.8f };
    tree->AddComponent<Engine::SquashStretchComponent>();

    auto* enemyC = scene.CreateGameObject("EnemyC");
    enemyC->SetTag(Engine::EntityTag::Enemy);
    enemyC->SetLayer(Engine::EntityLayer::Enemy);
    enemyC->GetTransform()->position = { 0.0f, 0.0f, 5.0f };
    auto* rbC = enemyC->AddComponent<Engine::Rigidbody2D>();
    rbC->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    rbC->LinearDamping = 0.0f;
    enemyC->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto* statusC = enemyC->AddComponent<StatusEffectsComponent>();
    auto* targetC = enemyC->AddComponent<HealthComponent>();
    targetC->ResetHealth(200.0f);
    auto* bowlingC = enemyC->AddComponent<KineticBowlingComponent>();

    scene.OnRuntimeStart();

    // Launch EnemyA +X into EnemyB
    bowlingA->Launch(0.6f);
    rbA->SetVelocityXZ(14.0f, 0.0f);
    for (int i = 0; i < 15; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_LT(targetA->CurrentHP, 200.0f);
    EXPECT_LT(targetB->CurrentHP, 200.0f);
    EXPECT_GT(rbB->GetVelocityXZ().x, 1.0f);

    // Launch EnemyC -X into PineTree for wall-slam bonus damage + 0.6s stun
    bowlingC->Launch(0.6f);
    rbC->SetVelocityXZ(-16.0f, 0.0f);
    for (int i = 0; i < 15; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_LT(targetC->CurrentHP, 200.0f);
    EXPECT_TRUE(statusC->IsStunned());

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, KineticBowlingBarricadeShatterSpawnsSplinters) {
    Engine::Scene scene("BarricadeShatterTestScene");

    auto* enemy = scene.CreateGameObject("LaunchedGhoul");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->SetLayer(Engine::EntityLayer::Enemy);
    enemy->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* rb = enemy->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    rb->LinearDamping = 0.0f;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    enemy->AddComponent<HealthComponent>()->ResetHealth(200.0f);
    auto* bowling = enemy->AddComponent<KineticBowlingComponent>();

    auto* barricade = scene.CreateGameObject("Splinter Barricade");
    barricade->SetTag(Engine::EntityTag::TacticalStructure);
    barricade->SetLayer(Engine::EntityLayer::LowObstacle);
    barricade->GetTransform()->position = { 1.5f, 0.0f, 0.0f };
    barricade->AddComponent<Engine::BoxCollider2D>()->size = { 0.6f, 1.4f };
    auto* bTarget = barricade->AddComponent<HealthComponent>();
    bTarget->ResetHealth(30.0f); // Shatters on single high-speed slam

    scene.OnRuntimeStart();
    bowling->Launch(0.6f);
    rb->SetVelocityXZ(14.0f, 0.0f);
    for (int i = 0; i < 15; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }

    const auto splinters = scene.FindGameObjectsWithTag(Engine::EntityTag::Projectile);
    EXPECT_GE(splinters.size(), 5u);
    EXPECT_LE(splinters.size(), 7u);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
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

TEST(SandboxUnitTest, HealthComponentAppliesMitigationFlashSquashParticlesAndKnockback) {
    Engine::Scene scene("HealthImpactTestScene");

    auto* entity = scene.CreateGameObject("Cultist");
    entity->SetTag(Engine::EntityTag::Enemy);
    entity->SetLayer(Engine::EntityLayer::Enemy);
    auto* sr = entity->AddComponent<Engine::SpriteRenderer>();
    entity->AddComponent<Engine::SquashStretchComponent>();
    entity->AddComponent<Engine::ParticleSystem>(64);
    auto* rb = entity->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    entity->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto* status = entity->AddComponent<StatusEffectsComponent>();
    auto* health = entity->AddComponent<HealthComponent>();
    health->ResetHealth(100.0f);
    health->DamageReduction = 0.25f;
    health->KnockbackResistance = 0.50f;
    health->InvulnOnHitDuration = 0.20f;

    scene.OnRuntimeStart();

    DamageEvent evt;
    evt.Amount = 40.0f;
    evt.ImpulseXZ = { 20.0f, 0.0f };
    evt.StunDuration = 0.30f;
    evt.IsFire = true;

    EXPECT_TRUE(health->ApplyDamage(evt));
    EXPECT_FLOAT_EQ(health->CurrentHP, 70.0f); // 40 * (1 - 0.25) = 30 damage
    EXPECT_TRUE(status->IsStunned());
    EXPECT_TRUE(status->IsInvulnerable());
    EXPECT_FLOAT_EQ(sr->GetFlashAmount(), 1.0f);
    EXPECT_FLOAT_EQ(sr->GetCutoutFX().z, static_cast<float>(Engine::SpriteRenderer::FlashMode::CrimsonImpact));

    // Invulnerability blocks immediate repeat hit
    EXPECT_FALSE(health->ApplyDamage(evt));

    // Flash decays to 0 over 0.12s
    for (int i = 0; i < 8; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FLOAT_EQ(sr->GetFlashAmount(), 0.0f);

    // Burn ticks through StatusEffectsComponent -> HealthComponent
    status->ApplyBurn(0.50f, 20.0f);
    EXPECT_TRUE(status->IsBurning());
    for (int i = 0; i < 30; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_LT(health->CurrentHP, 65.0f);
    EXPECT_FALSE(status->IsBurning());

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, HealthComponentDeathSpawnsDecalDissolvesAndReleasesToPool) {
    Engine::Scene scene("HealthPoolDeathTestScene");

    auto* proto = scene.CreateGameObject("PooledGhoul");
    proto->SetTag(Engine::EntityTag::Enemy);
    proto->AddComponent<Engine::SpriteRenderer>();
    proto->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto prefab = Engine::Prefab::CreateFromGameObject(proto);
    scene.DestroyGameObject(proto);

    auto& poolMgr = scene.GetPoolManager();
    poolMgr.PrewarmPool("ghoul_pool", *prefab, 1u);
    auto* enemy = poolMgr.AcquirePooled("ghoul_pool", *prefab, { 1.0f, 0.0f, 2.0f });
    ASSERT_NE(enemy, nullptr);

    auto* sr = enemy->GetComponent<Engine::SpriteRenderer>();
    ASSERT_NE(sr, nullptr);
    auto* health = enemy->AddComponent<HealthComponent>();
    health->ResetHealth(25.0f);
    health->DissolveDuration = 0.20f;
    health->PoolKey = "ghoul_pool";

    scene.OnRuntimeStart();

    DamageEvent lethal;
    lethal.Amount = 50.0f;
    EXPECT_TRUE(health->ApplyDamage(lethal));
    EXPECT_TRUE(health->IsDying());
    EXPECT_EQ(scene.GetDecalManager().GetActiveCount(), 1u);

    // Advance partway through dissolve
    for (int i = 0; i < 6; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_GT(sr->GetDissolveAmount(), 0.0f);
    EXPECT_LT(sr->GetDissolveAmount(), 1.0f);

    // Finish dissolve -> entity returned to pool
    for (int i = 0; i < 10; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_EQ(poolMgr.GetPoolFreeCount("ghoul_pool"), 1u);
    EXPECT_FALSE(enemy->IsActive());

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

TEST(SandboxUnitTest, RuneCasterIgniteAndShockwaveSpendFuelAndTriggerEffects) {
    Engine::Scene scene("RuneIgniteShockwaveTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->AddComponent<Engine::PointLightComponent>();
    player->AddComponent<PlayerStatsComponent>();
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;
    auto* caster = player->AddComponent<RuneCasterComponent>();
    ASSERT_TRUE(caster->EquipRune("rune_ignite"));

    auto* enemy = scene.CreateGameObject("Cultist");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 3.0f, 0.0f, 0.0f };
    auto* rb = enemy->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    auto* status = enemy->AddComponent<StatusEffectsComponent>();
    auto* health = enemy->AddComponent<HealthComponent>();
    health->ResetHealth(100.0f);

    scene.OnRuntimeStart();

    EXPECT_TRUE(caster->TryCastRune());
    EXPECT_FLOAT_EQ(torch->Fuel, 85.0f); // 100 - 15
    EXPECT_FALSE(caster->TryCastRune()); // Cooldown blocks immediate recast
    EXPECT_LT(health->CurrentHP, 95.0f);
    EXPECT_TRUE(status->IsBurning());

    // Advance past 4.0s cooldown and cast Rune of Shockwave
    for (int i = 0; i < 250; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    const float fuelBeforeShockwave = torch->Fuel;
    ASSERT_TRUE(caster->EquipRune("rune_shockwave"));
    EXPECT_TRUE(caster->TryCastRune());
    EXPECT_FLOAT_EQ(torch->Fuel, fuelBeforeShockwave - 12.0f);

    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_GT(rb->GetVelocityXZ().x, 0.5f);

    bool foundRing = false;
    for (const auto& go : scene.GetGameObjects()) {
        if (go && go->GetComponent<ShockwaveRingComponent>() != nullptr) {
            foundRing = true;
            break;
        }
    }
    EXPECT_TRUE(foundRing);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, RuneCasterChronosStasisQueuesImpulsesUntilUnfreeze) {
    Engine::Scene scene("RuneChronosTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->AddComponent<Engine::PointLightComponent>();
    player->AddComponent<PlayerStatsComponent>();
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;
    auto* caster = player->AddComponent<RuneCasterComponent>();
    ASSERT_TRUE(caster->EquipRune("rune_chronos"));

    auto* enemy = scene.CreateGameObject("FrozenGhoul");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 3.0f, 0.0f, 0.0f };
    auto* sr = enemy->AddComponent<Engine::SpriteRenderer>();
    auto* rb = enemy->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    rb->LinearDamping = 0.5f;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.45f;
    enemy->AddComponent<KineticBowlingComponent>();

    scene.OnRuntimeStart();

    EXPECT_TRUE(caster->TryCastRune());
    EXPECT_FLOAT_EQ(torch->Fuel, 80.0f); // 100 - 20
    scene.UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(rb->IsStasisFrozen());
    EXPECT_FLOAT_EQ(sr->GetCutoutFX().z, static_cast<float>(Engine::SpriteRenderer::FlashMode::SpectralBlue));

    // Queue impulse while frozen
    rb->ApplyImpulseXZ(20.0f, 0.0f);
    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_TRUE(rb->IsStasisFrozen());
    EXPECT_NEAR(glm::length(rb->GetVelocityXZ()), 0.0f, 0.05f);

    // Advance past 4.0s stasis duration -> queued impulse erupts
    for (int i = 0; i < 190; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(rb->IsStasisFrozen());
    EXPECT_GT(rb->GetVelocityXZ().x, 1.0f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, RuneCasterConsecrationHealsPlayerAndBurnsEnemies) {
    Engine::Scene scene("RuneConsecrateTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->AddComponent<Engine::PointLightComponent>();
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->HP = 70.0f;
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    torch->BaseBurnRate = 0.0f;
    auto* caster = player->AddComponent<RuneCasterComponent>();
    ASSERT_TRUE(caster->EquipRune("rune_consecrate"));

    auto* enemy = scene.CreateGameObject("ShadowFoe");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 4.0f, 0.0f, 0.0f };
    auto* health = enemy->AddComponent<HealthComponent>();
    health->ResetHealth(100.0f);

    scene.OnRuntimeStart();

    EXPECT_TRUE(caster->TryCastRune());
    EXPECT_FLOAT_EQ(torch->Fuel, 75.0f); // 100 - 25

    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_GT(stats->HP, 73.0f);
    EXPECT_LT(health->CurrentHP, 95.0f);

    // Advance past 6.0s duration -> ConsecrationZone expires
    for (int i = 0; i < 320; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    bool foundZone = false;
    for (const auto& go : scene.GetGameObjects()) {
        if (go && go->IsActive() && go->GetComponent<ConsecrationZoneComponent>() != nullptr) {
            foundZone = true;
            break;
        }
    }
    EXPECT_FALSE(foundZone);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, StructurePlacerValidatesClearanceDeductsWoodAndSpawnsAll4Structures) {
    Engine::Scene scene("StructurePlacerTestScene");

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    player->AddComponent<PlayerController>();
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->Wood = 50;
    auto* placer = player->AddComponent<StructurePlacerComponent>();

    // Solid tree trunk at 2.2m in front of player blocks placement
    auto* tree = scene.CreateGameObject("BlockingTree");
    tree->SetTag(Engine::EntityTag::HarvestableTree);
    tree->SetLayer(Engine::EntityLayer::Environment);
    tree->GetTransform()->position = { 0.0f, 0.0f, 2.2f };
    auto* treeCol = tree->AddComponent<Engine::BoxCollider2D>();
    treeCol->size = { 0.6f, 0.6f };
    treeCol->CategoryBits = Engine::PhysicsLayer::Environment;

    scene.OnRuntimeStart();

    EXPECT_EQ(placer->TryPlaceStructure(Engine::RadialWheelItem::SplinterBarricade), nullptr);
    EXPECT_EQ(stats->Wood, 50);

    // Move tree away and place all 4 structures (4 + 10 + 15 + 20 = 49 Wood)
    scene.DestroyGameObject(tree);
    scene.UpdateRuntime(1.0f / 60.0f);

    auto* bar = placer->TryPlaceStructure(Engine::RadialWheelItem::SplinterBarricade);
    ASSERT_NE(bar, nullptr);
    auto* barComp = bar->GetComponent<DeployableStructureComponent>();
    ASSERT_NE(barComp, nullptr);
    EXPECT_EQ(barComp->GetKind(), Engine::RadialWheelItem::SplinterBarricade);
    EXPECT_EQ(stats->Wood, 46);
    scene.DestroyGameObject(bar);
    scene.UpdateRuntime(1.0f / 60.0f);

    auto* flare = placer->TryPlaceStructure(Engine::RadialWheelItem::FlarePeg);
    ASSERT_NE(flare, nullptr);
    auto* flareComp = flare->GetComponent<DeployableStructureComponent>();
    ASSERT_NE(flareComp, nullptr);
    EXPECT_EQ(flareComp->GetKind(), Engine::RadialWheelItem::FlarePeg);
    EXPECT_EQ(stats->Wood, 36);
    scene.DestroyGameObject(flare);
    scene.UpdateRuntime(1.0f / 60.0f);

    auto* thumper = placer->TryPlaceStructure(Engine::RadialWheelItem::Thumper);
    ASSERT_NE(thumper, nullptr);
    auto* thumperComp = thumper->GetComponent<DeployableStructureComponent>();
    ASSERT_NE(thumperComp, nullptr);
    EXPECT_EQ(thumperComp->GetKind(), Engine::RadialWheelItem::Thumper);
    EXPECT_EQ(stats->Wood, 21);
    scene.DestroyGameObject(thumper);
    scene.UpdateRuntime(1.0f / 60.0f);

    auto* siphon = placer->TryPlaceStructure(Engine::RadialWheelItem::TarSiphon);
    ASSERT_NE(siphon, nullptr);
    auto* siphonComp = siphon->GetComponent<DeployableStructureComponent>();
    ASSERT_NE(siphonComp, nullptr);
    EXPECT_EQ(siphonComp->GetKind(), Engine::RadialWheelItem::TarSiphon);
    EXPECT_EQ(stats->Wood, 1);

    // Insufficient wood (1 < 4) blocks next placement
    EXPECT_EQ(placer->TryPlaceStructure(Engine::RadialWheelItem::SplinterBarricade), nullptr);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, DeployableStructuresExecuteBarricadeFlareThumperAndTarSiphon) {
    Engine::Scene scene("DeployableBehaviorsTestScene");

    // 1. SplinterBarricade shatters into 5-7 projectiles at 0 HP
    auto* barGo = scene.CreateGameObject("Barricade");
    barGo->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    barGo->AddComponent<DeployableStructureComponent>()->SetKind(Engine::RadialWheelItem::SplinterBarricade);

    // 2. FlarePeg emits 7.5m SafeLifeline light
    auto* flareGo = scene.CreateGameObject("Flare");
    flareGo->GetTransform()->position = { 10.0f, 0.0f, 0.0f };
    auto* flareComp = flareGo->AddComponent<DeployableStructureComponent>();
    flareComp->SetKind(Engine::RadialWheelItem::FlarePeg);
    auto* flare = flareComp->GetBehavior<Sandbox::FlarePegBehavior>();
    ASSERT_NE(flare, nullptr);
    flare->RemainingLifetime = 0.25f;

    // 3. Thumper + Enemy within 2.2m
    auto* thumperGo = scene.CreateGameObject("Thumper");
    thumperGo->GetTransform()->position = { 20.0f, 0.0f, 0.0f };
    auto* thumperComp = thumperGo->AddComponent<DeployableStructureComponent>();
    thumperComp->SetKind(Engine::RadialWheelItem::Thumper);
    auto* thumper = thumperComp->GetBehavior<Sandbox::ThumperBehavior>();
    ASSERT_NE(thumper, nullptr);
    auto* enemy = scene.CreateGameObject("Enemy");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 21.2f, 0.0f, 0.0f };
    auto* eRb = enemy->AddComponent<Engine::Rigidbody2D>();
    eRb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    eRb->UseGravityY = true;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;

    // 4. TarSiphon spawns AshEmber every 3.0s
    auto* siphonGo = scene.CreateGameObject("TarSiphon");
    siphonGo->GetTransform()->position = { -10.0f, 0.0f, 0.0f };
    auto* siphonComp = siphonGo->AddComponent<DeployableStructureComponent>();
    siphonComp->SetKind(Engine::RadialWheelItem::TarSiphon);
    auto* siphon = siphonComp->GetBehavior<Sandbox::TarSiphonBehavior>();
    ASSERT_NE(siphon, nullptr);
    siphon->CycleInterval = 0.20f;

    scene.OnRuntimeStart();

    // Shatter barricade
    DamageEvent lethal;
    lethal.Amount = 200.0f;
    lethal.ImpulseXZ = { 10.0f, 0.0f };
    EXPECT_TRUE(barGo->GetComponent<HealthComponent>()->ApplyDamage(lethal));
    const auto splinters = scene.FindGameObjectsWithTag(Engine::EntityTag::Projectile);
    EXPECT_GE(splinters.size(), 5u);
    EXPECT_LE(splinters.size(), 7u);

    // Check FlarePeg light
    auto* flareLight = flareGo->GetComponent<Engine::PointLightComponent>();
    ASSERT_NE(flareLight, nullptr);
    EXPECT_FLOAT_EQ(flareLight->Radius, 7.5f);
    EXPECT_EQ(flareLight->Semantic, Engine::LightSemantic::SafeLifeline);

    // Trigger Thumper blast
    thumper->TriggerBlast(*thumperGo);
    EXPECT_GT(thumper->CooldownTimer, 2.0f);
    EXPECT_GE(eRb->VerticalVelocity, 5.5f);
    EXPECT_GE(scene.GetDecalManager().GetActiveCount(), 1u);

    // Step 0.30s -> Flare expires, TarSiphon spawns AshEmber, Enemy moves backward
    for (int i = 0; i < 20; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_GT(eRb->GetVelocityXZ().x, 1.0f);
    EXPECT_GE(scene.FindGameObjectsWithTag(Engine::EntityTag::ResourcePickup).size(), 1u);

    bool flareAlive = false;
    for (const auto& go : scene.GetGameObjects()) {
        if (go.get() == flareGo && !go->IsPendingDestroy()) {
            flareAlive = true;
            break;
        }
    }
    EXPECT_FALSE(flareAlive);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, TorchDashAndStokeIgniteContiguousTarAndBurnCrossingEnemies) {
    auto scene = Sandbox::AlphaRunScene::Create(42ULL);
    ASSERT_NE(scene, nullptr);
    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(scene);

    Engine::GameObject* player = nullptr;
    Engine::GameObject* torchSocket = nullptr;
    for (const auto& go : scene->GetGameObjects()) {
        if (go && go->GetName() == "Player") {
            player = go.get();
        } else if (go && go->GetName() == "TorchSocket") {
            torchSocket = go.get();
        }
    }
    ASSERT_NE(player, nullptr);
    ASSERT_NE(torchSocket, nullptr);
    auto* stats = player->GetComponent<PlayerStatsComponent>();
    auto* torch = torchSocket->GetComponent<TorchComponent>();
    ASSERT_NE(stats, nullptr);
    ASSERT_NE(torch, nullptr);
    stats->Wood = 4;

    auto* enemy = scene->CreateGameObject("TarCrosser");
    enemy->SetTag(Engine::EntityTag::Enemy);
    enemy->GetTransform()->position = { 3.0f, 0.0f, 2.5f };
    auto* eStatus = enemy->AddComponent<StatusEffectsComponent>();
    auto* eHealth = enemy->AddComponent<HealthComponent>();
    eHealth->ResetHealth(100.0f);

    scene->OnRuntimeStart();

    // Paint contiguous Tar strip from Player (0, 2.5) to Enemy (3.0, 2.5)
    scene->PaintMaterialWorld({ 0.5f, 2.5f }, 2u, 1.8f, 1.0f);
    scene->PaintMaterialWorld({ 2.0f, 2.5f }, 2u, 1.8f, 1.0f);
    scene->PaintMaterialWorld({ 3.2f, 2.5f }, 2u, 1.5f, 1.0f);

    // Stoking over Tar ignites it, spreads at 10 Hz across contiguous Tar, and burns crossing enemy (14 DPS)
    EXPECT_TRUE(torch->StokeTorch());
    for (int i = 0; i < 65; ++i) {
        scene->UpdateRuntime(1.0f / 60.0f);
    }

    EXPECT_TRUE(scene->IsBurningAtXZ(3.0f, 2.5f));
    EXPECT_LT(eHealth->CurrentHP, 96.0f);
    EXPECT_TRUE(eStatus->IsBurning());

    scene->OnRuntimeStop();
}

TEST(SandboxUnitTest, BurningBodySpreadsFireToTarAndScorchesToLayer5) {
    Engine::Scene scene("BurningBodyTarTestScene");

    auto* terrainGo = scene.CreateGameObject("Terrain");
    auto* chunkMgr = terrainGo->AddComponent<Engine::TerrainChunkManager>(16.0f, 65u, 1, 2);
    chunkMgr->AutoStreamWithCamera = false;
    chunkMgr->UpdateStreaming({ 0.0f, 0.0f, 0.0f });
    chunkMgr->FlushPendingGenerations();
    chunkMgr->DrainReadyPayloads();

    auto* runner = scene.CreateGameObject("BurningRunner");
    runner->SetTag(Engine::EntityTag::Enemy);
    runner->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* status = runner->AddComponent<StatusEffectsComponent>();
    status->ApplyBurn(1.0f, 5.0f);

    scene.OnRuntimeStart();

    // Paint flammable Tar at (0, 0)
    scene.PaintMaterialWorld({ 0.0f, 0.0f }, 2u, 2.5f, 1.0f);

    // Burning body ignites the Tar beneath it
    for (int i = 0; i < 20; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_TRUE(scene.IsBurningAtXZ(0.0f, 0.0f));

    // Stop burning body and advance past 4.5s MaxBurnDuration -> scorches Tar into Scorched Ash (Layer 5)
    status->BurnTimer = 0.0f;
    status->BurnDPS = 0.0f;
    for (int i = 0; i < 300; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(scene.IsBurningAtXZ(0.0f, 0.0f));
    EXPECT_LT(chunkMgr->SampleSurfaceAtXZ(0.0f, 0.0f).Flammability, 0.35f);

    scene.OnRuntimeStop();
    Engine::Time::Reset();
}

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

TEST(SandboxUnitTest, AlphaHUDUpdatesBarsClockMinimapAndBossBar) {
    Engine::Time::Reset();
    auto scene = Sandbox::AlphaRunScene::Create(777ULL);
    ASSERT_NE(scene, nullptr);
    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(scene);

    AlphaHUDController* hud = nullptr;
    WaveDirectorComponent* director = nullptr;
    Engine::GameObject* player = nullptr;
    TorchComponent* torch = nullptr;

    for (const auto& go : scene->GetGameObjects()) {
        if (!go) continue;
        if (auto* h = go->GetComponent<AlphaHUDController>()) hud = h;
        if (auto* d = go->GetComponent<WaveDirectorComponent>()) director = d;
        if (go->GetName() == "Player") player = go.get();
        if (auto* t = go->GetComponent<TorchComponent>()) torch = t;
    }
    ASSERT_NE(hud, nullptr);
    ASSERT_NE(director, nullptr);
    ASSERT_NE(player, nullptr);
    ASSERT_NE(torch, nullptr);

    auto* stats = player->GetComponent<PlayerStatsComponent>();
    ASSERT_NE(stats, nullptr);
    stats->HP = 50.0f;
    stats->Wood = 12;
    stats->RunAshes = 40;
    torch->Fuel = 15.0f; // Ash Frenzy
    torch->BaseBurnRate = 0.0f;

    scene->OnRuntimeStart();
    scene->UpdateRuntime(1.0f / 60.0f);

    ASSERT_NE(hud->GetHealthBar(), nullptr);
    ASSERT_NE(hud->GetTorchBar(), nullptr);
    ASSERT_NE(hud->GetRuneCooldownPanel(), nullptr);
    ASSERT_NE(hud->GetMinimap(), nullptr);
    ASSERT_NE(hud->GetRadialWheel(), nullptr);

    EXPECT_FLOAT_EQ(hud->GetHealthBar()->fillAmount, 0.50f);
    EXPECT_FLOAT_EQ(hud->GetTorchBar()->fillAmount, 0.15f);
    EXPECT_GT(hud->GetTorchBar()->color.r, 0.8f);
    EXPECT_LT(hud->GetTorchBar()->color.g, 0.4f); // Crimson Ash Frenzy tint
    EXPECT_EQ(hud->GetPhaseLabel()->text, "Dusk");
    EXPECT_NE(hud->GetResourcesLabel()->text.find("Wood: 12"), std::string::npos);

    // MinimapFogSystem explored origin and registered Sanctuary Brazier pin
    ASSERT_NE(hud->GetMinimap()->fogSystem, nullptr);
    EXPECT_TRUE(hud->GetMinimap()->fogSystem->IsDiscovered({ 0.0f, 2.5f }));
    EXPECT_GE(hud->GetMinimap()->fogSystem->GetActivePins().size(), 1u);

    // Advance WaveDirector to Umbral Surge -> Apex Wendigo Boss Bar appears
    director->AdvanceClockForTest(166.0f);
    scene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(hud->GetPhaseLabel()->text, "Umbral Surge");
    EXPECT_FLOAT_EQ(hud->GetBossBar()->fillAmount, 1.0f);

    scene->OnRuntimeStop();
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

TEST(SandboxUnitTest, KineticBowlingAndSplintersDamageHealthComponentTargets) {
    Engine::Scene scene("BowlingHealthTargetsTestScene");

    auto* enemyA = scene.CreateGameObject("EnemyA");
    enemyA->SetTag(Engine::EntityTag::Enemy);
    enemyA->GetTransform()->position = { 0.0f, 0.0f, 0.0f };
    auto* rbA = enemyA->AddComponent<Engine::Rigidbody2D>();
    rbA->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemyA->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    auto* healthA = enemyA->AddComponent<HealthComponent>();
    healthA->ResetHealth(100.0f);
    auto* bowlingA = enemyA->AddComponent<KineticBowlingComponent>();

    auto* enemyB = scene.CreateGameObject("EnemyB");
    enemyB->SetTag(Engine::EntityTag::Enemy);
    enemyB->GetTransform()->position = { 1.0f, 0.0f, 0.0f };
    auto* rbB = enemyB->AddComponent<Engine::Rigidbody2D>();
    rbB->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemyB->AddComponent<Engine::CircleCollider2D>()->Radius = 0.4f;
    auto* healthB = enemyB->AddComponent<HealthComponent>();
    healthB->ResetHealth(100.0f);
    enemyB->AddComponent<KineticBowlingComponent>();

    auto* barricade = scene.CreateGameObject("SplinterBarricade");
    barricade->SetTag(Engine::EntityTag::TacticalStructure);
    barricade->GetTransform()->position = { 3.0f, 0.0f, 0.0f };
    auto* barHealth = barricade->AddComponent<HealthComponent>();
    barHealth->ResetHealth(30.0f);
    barHealth->DestroyOnDeath = true;
    int shatterCalls = 0;
    barHealth->OnKilled = [&](const DamageEvent&) { ++shatterCalls; };

    auto* splinter = scene.CreateGameObject("Splinter");
    splinter->SetTag(Engine::EntityTag::Projectile);
    splinter->GetTransform()->position = { 2.0f, 0.0f, 0.0f };
    auto* proj = splinter->AddComponent<SplinterProjectileComponent>();
    proj->DirectionXZ = { -1.0f, 0.0f };
    proj->Damage = 18.0f;

    scene.OnRuntimeStart();

    // 1. Domino collision between two HealthComponent enemies
    bowlingA->Launch(0.5f);
    Engine::Collision2DInfo dominoInfo;
    dominoInfo.Other = enemyB;
    dominoInfo.NormalXZ = { 1.0f, 0.0f };
    dominoInfo.ApproachSpeed = 10.0f;
    bowlingA->OnCollisionEnter2D(dominoInfo);
    EXPECT_LT(healthA->CurrentHP, 100.0f);
    EXPECT_LT(healthB->CurrentHP, 100.0f);

    // 2. Barricade impact against HealthComponent barricade triggers shatter & death
    bowlingA->Launch(0.5f);
    Engine::Collision2DInfo barInfo;
    barInfo.Other = barricade;
    barInfo.NormalXZ = { 1.0f, 0.0f };
    barInfo.ApproachSpeed = 12.0f;
    bowlingA->OnCollisionEnter2D(barInfo);
    EXPECT_FALSE(barHealth->IsAlive());
    EXPECT_EQ(shatterCalls, 1);

    // 3. Splinter projectile damages HealthComponent enemy
    const float hpBeforeSplinter = healthB->CurrentHP;
    proj->OnTriggerEnter2D(enemyB);
    EXPECT_FLOAT_EQ(healthB->CurrentHP, hpBeforeSplinter - 18.0f);

    scene.OnRuntimeStop();
}

TEST(SandboxUnitTest, AllRootsAndBranchesModifiersAreSupportedAndApply) {
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    for (const auto& root : Engine::GameplayData::Roots().GetAll()) {
        EXPECT_TRUE(Sandbox::StatModifierRegistry::IsSupported(root.StatModifier))
            << "Unsupported root StatModifier: " << root.StatModifier << " (" << root.Id << ")";
    }
    for (const auto& branch : Engine::GameplayData::Branches().GetAll()) {
        EXPECT_TRUE(Sandbox::StatModifierRegistry::IsSupported(branch.StatModifier))
            << "Unsupported branch StatModifier: " << branch.StatModifier << " (" << branch.Id << ")";
    }

    Engine::Scene scene("AllModifiersTestScene");
    auto* player = scene.CreateGameObject("Player");
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    auto* health = player->AddComponent<HealthComponent>();
    health->ResetHealth(100.0f);
    player->AddComponent<WeaponController>();
    auto* torchGo = scene.CreateGameObject("TorchSocket");
    torchGo->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = torchGo->AddComponent<TorchComponent>();

    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "MaxTorchFuel", 25.0f));
    EXPECT_FLOAT_EQ(torch->MaxFuel, 125.0f);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "FuelDepletionRate", -0.06f));
    EXPECT_NEAR(torch->BurnRateMultiplier, 0.94f, 1e-4f);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "BaseDamage", 5.0f));
    EXPECT_FLOAT_EQ(stats->BonusDamage, 5.0f);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "RuneCooldownReduction", 0.08f));
    EXPECT_NEAR(stats->RuneCooldownMultiplier, 0.92f, 1e-4f);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "SecondChanceRevive", 1.0f));
    EXPECT_EQ(stats->ReviveCharges, 1);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "AshFrenzyBoost", 0.4f));
    EXPECT_NEAR(torch->AshFrenzySpeedBonus, 0.60f, 1e-4f);
}

TEST(SandboxUnitTest, PlayerHealthComponentReceivesUpgradesAndPreventsDoubleDreadDamage) {
    auto scene = Sandbox::AlphaRunScene::Create(42ULL);
    Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(scene);

    Engine::GameObject* player = nullptr;
    for (const auto& go : scene->GetGameObjects()) {
        if (go && go->GetName() == "Player") {
            player = go.get();
            break;
        }
    }
    ASSERT_NE(player, nullptr);

    auto* stats = player->GetComponent<PlayerStatsComponent>();
    auto* health = player->GetComponent<HealthComponent>();
    ASSERT_NE(stats, nullptr);
    ASSERT_NE(health, nullptr);

    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "DamageReduction", 0.25f));
    EXPECT_FLOAT_EQ(health->DamageReduction, 0.25f);
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(*player, "KnockbackResistance", 0.30f));
    EXPECT_FLOAT_EQ(health->KnockbackResistance, 0.30f);

    // Move outside Sanctuary Brazier safe zone and trigger Darkness Dread for 1 second
    player->GetTransform()->position = { 25.0f, 0.0f, 0.0f };
    if (auto* rb = player->GetComponent<Engine::Rigidbody2D>()) {
        rb->SetPositionXZ(25.0f, 0.0f);
    }
    TorchComponent* torch = Sandbox::StatModifierRegistry::FindTorch(*player);
    ASSERT_NE(torch, nullptr);
    torch->BaseBurnRate = 0.0f;
    torch->Fuel = 0.0f;
    health->DamageReduction = 0.0f; // Measure exact 1x DreadDamagePerSec

    scene->OnRuntimeStart();
    for (int i = 0; i < 60; ++i) {
        scene->UpdateRuntime(1.0f / 60.0f);
    }
    // 6.0 HP/s for 1s -> ~94.0 HP (NOT 88.0 HP from double damage)
    EXPECT_NEAR(health->CurrentHP, 100.0f - torch->DreadDamagePerSec, 0.25f);
    EXPECT_FLOAT_EQ(stats->HP, health->CurrentHP);
    scene->OnRuntimeStop();
}

TEST(SandboxUnitTest, ChronosStasisRefreshesAndResetsCleanlyAcrossPoolReuse) {
    Engine::Scene scene("ChronosPoolTestScene");
    auto* enemy = scene.CreateGameObject("PooledGhoul");
    enemy->SetTag(Engine::EntityTag::Enemy);
    auto* rb = enemy->AddComponent<Engine::Rigidbody2D>();
    rb->Type = Engine::Rigidbody2D::BodyType::Dynamic;
    enemy->AddComponent<Engine::CircleCollider2D>()->Radius = 0.35f;
    auto* status = enemy->AddComponent<StatusEffectsComponent>();

    scene.OnRuntimeStart();
    status->ApplyStasis(0.10f);
    EXPECT_TRUE(status->IsStasisFrozen());
    EXPECT_TRUE(rb->IsStasisFrozen());

    // 1. Let first stasis expire naturally
    for (int i = 0; i < 10; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(status->IsStasisFrozen());
    EXPECT_FALSE(rb->IsStasisFrozen());

    // 2. Re-cast Chronos (ApplyStasis after previous release) must freeze AND unfreeze cleanly
    status->ApplyStasis(0.10f);
    EXPECT_TRUE(status->IsStasisFrozen());
    EXPECT_TRUE(rb->IsStasisFrozen());
    for (int i = 0; i < 10; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(status->IsStasisFrozen());
    EXPECT_FALSE(rb->IsStasisFrozen());

    // 3. Pool release mid-stasis and re-acquire must unfreeze
    status->ApplyStasis(2.0f);
    EXPECT_TRUE(rb->IsStasisFrozen());
    status->OnPoolRelease();
    EXPECT_FALSE(status->IsStasisFrozen());
    EXPECT_FALSE(rb->IsStasisFrozen());
    status->OnPoolAcquire();
    EXPECT_FALSE(rb->IsStasisFrozen());
    for (int i = 0; i < 5; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    EXPECT_FALSE(rb->IsStasisFrozen());

    scene.OnRuntimeStop();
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

TEST(SandboxUnitTest, RuneRegistryResolvesAllFourRunesAndFallbackDefinitions) {
    for (const char* id : { "rune_ignite", "rune_chronos", "rune_shockwave", "rune_consecrate" }) {
        EXPECT_NE(Sandbox::RuneRegistry::FindStrategy(id), nullptr) << id;
        Engine::RuneDefinition def;
        EXPECT_TRUE(Sandbox::RuneRegistry::TryGetFallbackDefinition(id, def)) << id;
        EXPECT_EQ(def.Id, id);
    }
    EXPECT_EQ(Sandbox::RuneRegistry::FindStrategy("rune_unknown"), nullptr);
}

TEST(SandboxUnitTest, WeaponArchetypeRegistryResolvesConfigsAndBehaviors) {
    const auto& maul = Sandbox::WeaponArchetypeRegistry::Resolve("Maul");
    EXPECT_FLOAT_EQ(maul.GetConfig().WindupFraction, 0.28f);
    EXPECT_FLOAT_EQ(maul.GetConfig().Trauma, 0.38f);

    const auto& halberd = Sandbox::WeaponArchetypeRegistry::Resolve("Halberd");
    EXPECT_FLOAT_EQ(halberd.GetConfig().StunSec, 0.35f);
    Engine::Scene scene("WeaponBehaviorTestScene");
    auto* hopper = scene.CreateGameObject("Hopper");
    auto* rb = hopper->AddComponent<Engine::Rigidbody2D>();
    rb->VerticalVelocity = 8.0f;
    halberd.OnTargetHit(*hopper);
    EXPECT_FLOAT_EQ(rb->VerticalVelocity, 0.0f);

    const auto& sickle = Sandbox::WeaponArchetypeRegistry::Resolve("Sickle");
    EXPECT_TRUE(sickle.GetConfig().IsFire);
    EXPECT_FLOAT_EQ(sickle.GetConfig().InnateBurnDPS, 4.0f);
    int stacks = 0;
    float decay = 0.0f;
    sickle.OnSwingConnected(stacks, decay);
    EXPECT_EQ(stacks, 1);
    EXPECT_FLOAT_EQ(decay, 3.0f);
}

TEST(SandboxUnitTest, StatAccumulatorStacksPermanentRunAndTransientLayersCleanly) {
    Engine::Scene scene("StatAccumulatorTestScene");
    auto* player = scene.CreateGameObject("Player");
    auto* stats = player->AddComponent<PlayerStatsComponent>();

    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(
        *player, Sandbox::StatModifierKey::MoveSpeed, 1.0f, StatLayer::Permanent));
    EXPECT_TRUE(Sandbox::StatModifierRegistry::Apply(
        *player, Sandbox::StatModifierKey::MoveSpeed, 2.0f, StatLayer::Run));
    stats->MoveSpeed.SetTransientMultiplier(1.20f);

    // (1.0 base + 0.10 permanent + 0.20 run) * 1.20 transient = 1.56
    EXPECT_NEAR(stats->GetEffectiveMoveSpeedMultiplier(), 1.56f, 1e-4f);
    stats->MoveSpeed.SetTransientMultiplier(1.0f);
    EXPECT_NEAR(stats->GetEffectiveMoveSpeedMultiplier(), 1.30f, 1e-4f);
}

TEST(SandboxUnitTest, SimulationPauseStackRefCountsOverlappingOverlays) {
    Engine::Time::Reset();
    Sandbox::UI::SimulationPauseStack::Reset();

    Engine::Scene scene("OverlayPauseTestScene");
    Sandbox::UI::BranchDraftOverlay draft;
    Engine::BranchDefinition card;
    card.Id = "branch_test";
    card.Name = "Test Branch";
    card.Rarity = "Common";
    draft.Cards = { card };

    Sandbox::UI::RunSummaryOverlay summary;
    summary.SurvivalSec = 12.0f;

    draft.Open(scene);
    EXPECT_TRUE(draft.IsOpen());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1u);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    summary.Open(scene);
    EXPECT_TRUE(summary.IsOpen());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 2u);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    draft.Close(&scene);
    EXPECT_FALSE(draft.IsOpen());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1u);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    summary.Close(&scene);
    EXPECT_FALSE(summary.IsOpen());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0u);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);

    Engine::Time::Reset();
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

TEST(SandboxUnitTest, StructurePlacerCachesPrefabsByDropId) {
    StructurePlacerComponent::ClearPrefabCache();
    const auto prevRoot = Engine::ResourceManager::GetAssetRoot();
    Engine::ResourceManager::SetAssetRoot(std::filesystem::current_path() / "Sandbox");

    Engine::Scene scene("PrefabCacheTest");
    auto* player = scene.CreateGameObject("Player");
    auto* stats = player->AddComponent<PlayerStatsComponent>();
    stats->Wood = 100;
    auto* placer = player->AddComponent<StructurePlacerComponent>();

    EXPECT_TRUE(placer->TryPlaceStructure(Engine::RadialWheelItem::SplinterBarricade));
    EXPECT_EQ(StructurePlacerComponent::GetCachedPrefabCount(), 1u);

    player->GetTransform()->position = { 6.0f, 0.0f, 0.0f };
    EXPECT_TRUE(placer->TryPlaceStructure(Engine::RadialWheelItem::SplinterBarricade));
    EXPECT_EQ(StructurePlacerComponent::GetCachedPrefabCount(), 1u);

    StructurePlacerComponent::ClearPrefabCache();
    Engine::ResourceManager::SetAssetRoot(prevRoot);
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

TEST(SandboxUnitTest, CombatMathSafeNormalizeAndTorchFinderWork) {
    const glm::vec2 n1 = Sandbox::CombatMath::SafeNormalizeXZ({ 3.0f, 4.0f });
    EXPECT_NEAR(n1.x, 0.6f, 1e-5f);
    EXPECT_NEAR(n1.y, 0.8f, 1e-5f);

    float len = -1.0f;
    const glm::vec2 nZero = Sandbox::CombatMath::SafeNormalizeXZ({ 0.0f, 0.0f }, len, { 0.0f, 1.0f });
    EXPECT_FLOAT_EQ(len, 0.0f);
    EXPECT_FLOAT_EQ(nZero.x, 0.0f);
    EXPECT_FLOAT_EQ(nZero.y, 1.0f);

    Engine::Scene scene("TorchFinderTest");
    auto* player = scene.CreateGameObject("Player");
    EXPECT_EQ(TorchComponent::FindOnEntityOrChildren(player), nullptr);
    auto* socket = scene.CreateGameObject("TorchSocket");
    socket->GetTransform()->SetParent(player->GetTransform(), false);
    auto* torch = socket->AddComponent<TorchComponent>();
    EXPECT_EQ(TorchComponent::FindOnEntityOrChildren(player), torch);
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

TEST(SandboxUnitTest, BurnDoTThrottlesToQuarterSecondTicksWithIdenticalDPS) {
    Engine::Scene scene("BurnDoTThrottleScene");
    auto* go = scene.CreateGameObject("BurningDummy");
    auto* status = go->AddComponent<Sandbox::StatusEffectsComponent>();
    auto* health = go->AddComponent<Sandbox::HealthComponent>();
    health->MaxHP = 100.0f;
    health->CurrentHP = 100.0f;

    int dotHitCount = 0;
    bool allMarkedDot = true;
    health->OnDamaged = [&](const Sandbox::DamageEvent& evt, float) {
        ++dotHitCount;
        if (!evt.IsDotTick) {
            allMarkedDot = false;
        }
    };

    status->ApplyBurn(1.0f, 20.0f);
    scene.OnRuntimeStart();
    for (int i = 0; i < 60; ++i) {
        scene.UpdateRuntime(1.0f / 60.0f);
    }
    scene.OnRuntimeStop();

    EXPECT_EQ(dotHitCount, 4);
    EXPECT_TRUE(allMarkedDot);
    EXPECT_NEAR(health->CurrentHP, 80.0f, 0.05f);
}

TEST(SandboxUnitTest, AlphaHUDControllerUpdatesLabelsWhenValuesChange) {
    Engine::Scene scene("HUDLabelCacheTestScene");
    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    auto* stats = player->AddComponent<Sandbox::PlayerStatsComponent>();
    stats->HP = 100.0f;
    stats->MaxHP = 100.0f;
    stats->Wood = 5;
    stats->RunAshes = 10;

    auto* hudGo = scene.CreateGameObject("HUD");
    auto* hud = hudGo->AddComponent<Sandbox::AlphaHUDController>();
    scene.Update(0.016f);

    ASSERT_NE(hud->GetResourcesLabel(), nullptr);
    EXPECT_EQ(hud->GetResourcesLabel()->text, "Wood: 5   Ashes: 10");

    stats->Wood = 12;
    stats->RunAshes = 25;
    scene.Update(0.016f);
    EXPECT_EQ(hud->GetResourcesLabel()->text, "Wood: 12   Ashes: 25");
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

TEST(SandboxUnitTest, PooledSplintersAndRingsReusePoolSlots) {
    Engine::Scene scene("PooledVfxTest");
    Sandbox::SceneContext::Invalidate(scene);

    Sandbox::SplinterProjectileComponent::SpawnBurst(scene, { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.0f }, 5);
    auto& poolMgr = scene.GetPoolManager();
    EXPECT_EQ(poolMgr.GetPoolTotalCount("pool_barricade_splinter"), 16u);
    EXPECT_EQ(poolMgr.GetPoolFreeCount("pool_barricade_splinter"), 11u);

    for (int i = 0; i < 45; ++i) {
        scene.Update(1.0f / 60.0f);
    }
    EXPECT_EQ(poolMgr.GetPoolFreeCount("pool_barricade_splinter"), 16u);

    auto* caster = scene.CreateGameObject("Caster");
    Engine::RuneDefinition runeDef;
    runeDef.Id = "rune_shockwave";
    runeDef.Radius = 5.0f;
    runeDef.DurationSec = 0.2f;
    const auto* strategy = Sandbox::RuneRegistry::FindStrategy("rune_shockwave");
    ASSERT_NE(strategy, nullptr);
    strategy->Cast(Sandbox::RuneCastContext{ scene, *caster, runeDef, { 0.0f, 0.0f, 0.0f } });

    EXPECT_EQ(poolMgr.GetPoolTotalCount("pool_shockwave_ring"), 4u);
    EXPECT_EQ(poolMgr.GetPoolFreeCount("pool_shockwave_ring"), 3u);

    for (int i = 0; i < 20; ++i) {
        scene.Update(1.0f / 60.0f);
    }
    EXPECT_EQ(poolMgr.GetPoolFreeCount("pool_shockwave_ring"), 4u);

    Sandbox::SceneContext::Invalidate(scene);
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

} // namespace
