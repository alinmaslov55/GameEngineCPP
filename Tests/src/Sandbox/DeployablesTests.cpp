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

} // namespace
