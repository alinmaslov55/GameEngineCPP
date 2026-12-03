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

TEST(SandboxUnitTest, RuneRegistryResolvesAllFourRunesAndFallbackDefinitions) {
    for (const char* id : { "rune_ignite", "rune_chronos", "rune_shockwave", "rune_consecrate" }) {
        EXPECT_NE(Sandbox::RuneRegistry::FindStrategy(id), nullptr) << id;
        Engine::RuneDefinition def;
        EXPECT_TRUE(Sandbox::RuneRegistry::TryGetFallbackDefinition(id, def)) << id;
        EXPECT_EQ(def.Id, id);
    }
    EXPECT_EQ(Sandbox::RuneRegistry::FindStrategy("rune_unknown"), nullptr);
}

} // namespace
