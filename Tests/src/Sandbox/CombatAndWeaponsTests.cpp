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

TEST(SandboxUnitTest, SplinterPrefabKinematicAndPickupPrefabDynamic) {
    Engine::Scene scene("PrefabBodyTypeVerificationScene");
    Sandbox::SceneContext::Invalidate(scene);

    Sandbox::SplinterProjectileComponent::SpawnBurst(scene, { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.0f }, 5);
    std::vector<Engine::GameObject*> projectiles = scene.FindGameObjectsWithTag(Engine::EntityTag::Projectile);
    ASSERT_FALSE(projectiles.empty());
    for (auto* proj : projectiles) {
        auto* rb = proj->GetComponent<Engine::Rigidbody2D>();
        ASSERT_NE(rb, nullptr);
        EXPECT_EQ(rb->Type, Engine::Rigidbody2D::BodyType::Kinematic);
    }

    auto* pickupGo = Sandbox::PickupComponent::SpawnPickup(
        scene, Sandbox::PickupKind::WoodLog, { 2.0f, 0.5f, -3.0f }, { 0.0f, 0.0f }, 3.0f);
    ASSERT_NE(pickupGo, nullptr);
    auto* pickupRb = pickupGo->GetComponent<Engine::Rigidbody2D>();
    ASSERT_NE(pickupRb, nullptr);
    EXPECT_EQ(pickupRb->Type, Engine::Rigidbody2D::BodyType::Dynamic);

    Sandbox::SceneContext::Invalidate(scene);
}

} // namespace
