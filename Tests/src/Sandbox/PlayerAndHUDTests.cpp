#include <gtest/gtest.h>
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Audio/AudioClip.h"
#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Core/Input/Input.h"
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
#include "Scene/StartMenuScene.h"
#include "Scene/Bootstrappers/ISceneBootstrapper.h"
#include "Scene/Bootstrappers/SceneBootstrapRegistry.h"
#include "Scene/ScenePrefabs.h"
#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/UI/PauseControllerComponent.h"
#include "Scripts/UI/UIWidgetBuilder.h"
#include "Scripts/World/ArenaStreamingDriver.h"
#include "Scripts/Utils/AudioCueHelper.h"
#include "Scripts/Deployables/BarricadeBehavior.h"
#include "Scripts/UI/Overlays/BranchDraftOverlay.h"
#include "Scripts/UI/Overlays/ConfirmModalOverlay.h"
#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/SaveLoadMenuOverlay.h"
#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"
#include "Scripts/UI/Overlays/TitleMenuOverlay.h"
#include "Scripts/UI/Overlays/ToastNotificationOverlay.h"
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

TEST(SandboxUnitTest, AlphaHUDPromptDetectsStationOffsetAlongZ) {
    Engine::Scene scene("HUDPromptZOffsetScene");
    Sandbox::SceneContext::Invalidate(scene);

    auto* player = scene.CreateGameObject("Player");
    player->SetTag(Engine::EntityTag::Player);
    player->GetTransform()->position = { 0.0f, 0.0f, 0.0f };

    auto* stationGo = scene.CreateGameObject("UmbralGateStation");
    stationGo->GetTransform()->position = { 0.0f, 0.0f, -2.0f };
    auto* station = stationGo->AddComponent<Sandbox::SanctuaryStationComponent>();
    station->Kind = Sandbox::SanctuaryStationKind::UmbralGate;
    station->InteractRadius = 3.0f;

    auto* hudGo = scene.CreateGameObject("HUD");
    auto* hud = hudGo->AddComponent<Sandbox::AlphaHUDController>();
    scene.Update(0.016f);

    ASSERT_NE(hud->GetPromptLabel(), nullptr);
    EXPECT_FALSE(hud->GetPromptLabel()->text.empty());

    // Move player far away along Z -> prompt clears
    player->GetTransform()->position = { 0.0f, 0.0f, 20.0f };
    scene.Update(0.016f);
    EXPECT_TRUE(hud->GetPromptLabel()->text.empty());

    Sandbox::SceneContext::Invalidate(scene);
}

TEST(SandboxUnitTest, WidgetBuilderPopulatesFontRectTransformAndToolkitWidgets) {
    Engine::Font::ClearDefaultCache();
    Engine::Scene scene("WidgetBuilderTestScene");

    // 1. Button inherits centered font, rectTransform, and ZOrder + 1
    int clickCount = 0;
    auto* btn0 = Sandbox::UI::WidgetBuilder::MakeButton(
        scene, "BtnResume", nullptr,
        { 0.0f, 40.0f }, { 240.0f, 48.0f }, 50,
        { 0.2f, 0.2f, 0.25f, 1.0f }, "Resume", 0.9f,
        [&]() { ++clickCount; });
    ASSERT_NE(btn0, nullptr);
    auto* btn0Label = btn0->GetComponent<Engine::UILabel>();
    ASSERT_NE(btn0Label, nullptr);
    EXPECT_NE(btn0Label->font, nullptr);
    EXPECT_TRUE(btn0Label->useRectTransform);
    EXPECT_EQ(btn0Label->alignment, Engine::TextAlignH::Center);
    EXPECT_EQ(btn0Label->alignmentV, Engine::TextAlignV::Middle);
    EXPECT_EQ(btn0Label->rectTransform.ZOrder, 51);
    EXPECT_FLOAT_EQ(btn0Label->rectTransform.Size.x, 240.0f);
    EXPECT_FLOAT_EQ(btn0Label->rectTransform.Size.y, 48.0f);

    // 2. Toggle button updates [ON]/[OFF] text and invokes callback
    bool toggledState = false;
    auto* toggleGo = Sandbox::UI::WidgetBuilder::MakeToggleButton(
        scene, "BtnFullscreen", nullptr,
        { 0.0f, 100.0f }, { 260.0f, 44.0f }, 50,
        { 0.2f, 0.2f, 0.25f, 1.0f }, "Fullscreen", false, 0.85f,
        [&](bool newState) { toggledState = newState; });
    ASSERT_NE(toggleGo, nullptr);
    auto* toggleLabel = toggleGo->GetComponent<Engine::UILabel>();
    auto* toggleBtn = toggleGo->GetComponent<Engine::UIButtonComponent>();
    ASSERT_NE(toggleLabel, nullptr);
    ASSERT_NE(toggleBtn, nullptr);
    EXPECT_EQ(toggleLabel->text, "Fullscreen: [OFF]");
    toggleBtn->OnClick();
    EXPECT_TRUE(toggledState);
    EXPECT_EQ(toggleLabel->text, "Fullscreen: [ON]");
    toggleBtn->OnClick();
    EXPECT_FALSE(toggledState);
    EXPECT_EQ(toggleLabel->text, "Fullscreen: [OFF]");

    // 3. Stepper row builds < Value > controls
    int volume = 80;
    const auto stepper = Sandbox::UI::WidgetBuilder::MakeStepperRow(
        scene, "MasterVolumeRow", nullptr,
        { 0.0f, 160.0f }, { 360.0f, 44.0f }, 50,
        { 0.15f, 0.15f, 0.2f, 1.0f }, "Master Volume", "80%", 0.8f,
        [&](Engine::UILabel* val) { volume -= 10; val->text = std::to_string(volume) + "%"; },
        [&](Engine::UILabel* val) { volume += 10; val->text = std::to_string(volume) + "%"; });
    ASSERT_NE(stepper.Root, nullptr);
    ASSERT_NE(stepper.DecrementButton, nullptr);
    ASSERT_NE(stepper.IncrementButton, nullptr);
    ASSERT_NE(stepper.ValueLabel, nullptr);
    EXPECT_NE(stepper.ValueLabel->font, nullptr);
    EXPECT_EQ(stepper.ValueLabel->text, "80%");
    stepper.DecrementButton->GetComponent<Engine::UIButtonComponent>()->OnClick();
    EXPECT_EQ(volume, 70);
    EXPECT_EQ(stepper.ValueLabel->text, "70%");
    stepper.IncrementButton->GetComponent<Engine::UIButtonComponent>()->OnClick();
    EXPECT_EQ(volume, 80);
    EXPECT_EQ(stepper.ValueLabel->text, "80%");

    // 4. Vertical focus wiring (wrap-around)
    Sandbox::UI::WidgetBuilder::WireVerticalFocus({ btn0, toggleGo, stepper.DecrementButton }, true);
    auto* nav0 = btn0->GetComponent<Engine::UIButtonComponent>();
    auto* nav1 = toggleGo->GetComponent<Engine::UIButtonComponent>();
    auto* nav2 = stepper.DecrementButton->GetComponent<Engine::UIButtonComponent>();
    EXPECT_EQ(nav0->DownNeighborUUID, toggleGo->GetUUID());
    EXPECT_EQ(nav0->UpNeighborUUID, stepper.DecrementButton->GetUUID());
    EXPECT_EQ(nav1->UpNeighborUUID, btn0->GetUUID());
    EXPECT_EQ(nav1->DownNeighborUUID, stepper.DecrementButton->GetUUID());
    EXPECT_EQ(nav2->DownNeighborUUID, btn0->GetUUID());

    // 5. Grid focus wiring (with ragged/different column counts per row)
    auto* row2Extra = Sandbox::UI::WidgetBuilder::MakeButton(
        scene, "ExtraBtn", nullptr, { 0.0f, 220.0f }, { 120.0f, 40.0f }, 50,
        { 0.2f, 0.2f, 0.25f, 1.0f }, "Back", 0.8f, nullptr);
    Sandbox::UI::WidgetBuilder::WireGridFocus({
        { btn0 },
        { stepper.DecrementButton, stepper.IncrementButton },
        { row2Extra }
    }, true, true);
    EXPECT_EQ(btn0->GetComponent<Engine::UIButtonComponent>()->DownNeighborUUID, stepper.DecrementButton->GetUUID());
    EXPECT_EQ(stepper.IncrementButton->GetComponent<Engine::UIButtonComponent>()->LeftNeighborUUID, stepper.DecrementButton->GetUUID());
    EXPECT_EQ(stepper.IncrementButton->GetComponent<Engine::UIButtonComponent>()->RightNeighborUUID, stepper.DecrementButton->GetUUID());
    EXPECT_EQ(stepper.IncrementButton->GetComponent<Engine::UIButtonComponent>()->UpNeighborUUID, btn0->GetUUID());
    EXPECT_EQ(stepper.IncrementButton->GetComponent<Engine::UIButtonComponent>()->DownNeighborUUID, row2Extra->GetUUID());
}

TEST(SandboxUnitTest, MenuOverlayStackRestoresFocusAcrossNestedOverlaysAndBlocksCancelOnRoot) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_uix06_stack_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::Scene scene("MenuOverlayStackTestScene");

    class MockSettingsOverlay final : public Sandbox::UI::IUIOverlay {
    public:
        void Open(Engine::Scene& sc) override {
            m_Open = true;
            m_Scene = &sc;
            m_Root = Sandbox::UI::WidgetBuilder::MakeButton(
                sc, "Btn_MockSettingsBack", nullptr,
                { 0.0f, 0.0f }, { 200.0f, 44.0f }, 260,
                { 0.25f, 0.25f, 0.35f, 1.0f }, "Back", 0.9f,
                [this]() { ++BackClicks; });
        }
        void Close(Engine::Scene* sc) override {
            m_Open = false;
            Engine::Scene* target = sc ? sc : m_Scene;
            if (target && m_Root) {
                target->DestroyGameObject(m_Root);
            }
            m_Root = nullptr;
            m_Scene = nullptr;
        }
        [[nodiscard]] bool IsOpen() const noexcept override { return m_Open; }
        [[nodiscard]] bool PausesSimulation() const noexcept override { return true; }
        [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene&) const noexcept override { return m_Root; }
        int BackClicks = 0;

    private:
        bool m_Open = false;
        Engine::Scene* m_Scene = nullptr;
        Engine::GameObject* m_Root = nullptr;
    };

    Sandbox::UI::TitleMenuOverlay titleOverlay;
    MockSettingsOverlay settingsOverlay;
    Sandbox::UI::MenuOverlayStack overlayStack;

    // 1. Push root Start Menu (non-cancellable); initial focus claims Btn_Play
    ASSERT_TRUE(overlayStack.Push(&titleOverlay, scene));
    EXPECT_EQ(overlayStack.Size(), 1u);
    auto* playGo = titleOverlay.GetPlayButton(scene);
    auto* settingsGo = titleOverlay.GetSettingsButton(scene);
    ASSERT_NE(playGo, nullptr);
    ASSERT_NE(settingsGo, nullptr);
    auto* playBtn = playGo->GetComponent<Engine::UIButtonComponent>();
    auto* settingsBtn = settingsGo->GetComponent<Engine::UIButtonComponent>();
    ASSERT_NE(playBtn, nullptr);
    ASSERT_NE(settingsBtn, nullptr);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), playBtn);

    // Navigate Down to Btn_Settings
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), settingsBtn);

    // Track if any underlying button accidentally fires during cancel
    int underlyingQuitClicks = 0;
    titleOverlay.OnQuitRequested = [&]() { ++underlyingQuitClicks; };

    // 2. Push child Settings overlay: underlying buttons disabled, child claims focus
    ASSERT_TRUE(overlayStack.Push(&settingsOverlay, scene));
    EXPECT_EQ(overlayStack.Size(), 2u);
    EXPECT_FALSE(playBtn->Interactable);
    EXPECT_FALSE(settingsBtn->Interactable);
    auto* backGo = settingsOverlay.GetInitialFocusButton(scene);
    ASSERT_NE(backGo, nullptr);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), backGo->GetComponent<Engine::UIButtonComponent>());

    // 3. Cancel via Esc ("UICancel") -> closes child, re-enables Start Menu buttons, restores focus to Btn_Settings
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(overlayStack.Update(scene));
    EXPECT_EQ(overlayStack.Size(), 1u);
    EXPECT_FALSE(settingsOverlay.IsOpen());
    EXPECT_TRUE(playBtn->Interactable);
    EXPECT_TRUE(settingsBtn->Interactable);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), settingsBtn);
    EXPECT_EQ(underlyingQuitClicks, 0);

    // 4. Push child again and cancel via Gamepad East (B)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    Engine::Input::SetGamepadConnectedForTesting(true);
    ASSERT_TRUE(overlayStack.Push(&settingsOverlay, scene));
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_EAST, true);
    EXPECT_TRUE(overlayStack.Update(scene));
    EXPECT_EQ(overlayStack.Size(), 1u);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), settingsBtn);

    // 5. Pressing UICancel on non-cancellable root Start Menu leaves root open
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_EAST, false);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_FALSE(overlayStack.Update(scene));
    EXPECT_EQ(overlayStack.Size(), 1u);
    EXPECT_TRUE(titleOverlay.IsOpen());

    // 6. Push pausing BranchDraftOverlay and call Clear(&scene) -> cleanly unwinds stack & restores pause depth
    Sandbox::UI::BranchDraftOverlay draftOverlay;
    ASSERT_TRUE(overlayStack.Push(&draftOverlay, scene));
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);
    overlayStack.Clear(&scene);
    EXPECT_TRUE(overlayStack.IsEmpty());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), nullptr);

    Engine::Input::SetGamepadConnectedForTesting(false);
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, ConfirmModalOverlayFocusesCancelAndSupportsEscRevert) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();

    Engine::Scene scene("ConfirmModalTestScene");
    Sandbox::UI::MenuOverlayStack stack;
    Sandbox::UI::ConfirmModalOverlay modal;
    modal.Title = "Delete Slot 1?";
    modal.Body = "This cannot be undone.";
    modal.PrimaryLabel = "Delete";
    modal.SecondaryLabel = "Cancel";
    modal.FocusCancelByDefault = true;
    modal.OwnerStack = &stack;

    int confirms = 0;
    int cancels = 0;
    modal.OnConfirm = [&]() { ++confirms; };
    modal.OnCancel = [&]() { ++cancels; };

    ASSERT_TRUE(stack.Push(&modal, scene));
    EXPECT_TRUE(modal.IsOpen());

    auto* primaryGo = modal.GetPrimaryButton(scene);
    auto* secondaryGo = modal.GetSecondaryButton(scene);
    ASSERT_NE(primaryGo, nullptr);
    ASSERT_NE(secondaryGo, nullptr);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), secondaryGo->GetComponent<Engine::UIButtonComponent>());

    // Esc aborts via UICancel without calling OnConfirm
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(stack.Update(scene));
    EXPECT_FALSE(modal.IsOpen());
    EXPECT_EQ(confirms, 0);

    // Re-open, navigate Left from Cancel to Delete, and confirm
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    ASSERT_TRUE(stack.Push(&modal, scene));
    primaryGo = modal.GetPrimaryButton(scene);
    ASSERT_NE(primaryGo, nullptr);
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Left, scene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), primaryGo->GetComponent<Engine::UIButtonComponent>());
    primaryGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(modal.IsOpen());
    EXPECT_EQ(confirms, 1);
    EXPECT_EQ(cancels, 0);

    Engine::UIButtonComponent::ClearFocus();
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, ToastNotificationOverlayFadesAndDismissesOnUnscaledTime) {
    Engine::Time::Reset();
    Engine::Time::SetTimeScale(0.0f); // Must still fade cleanly when simulation is paused
    Engine::Time::SetMockDeltaTime(0.10f); // Respects Time's 0.10s spiral-of-death clamp

    Engine::Scene scene("ToastFadeTestScene");
    Sandbox::UI::ToastNotificationOverlay toast;
    toast.FadeOutSeconds = 1.0f;
    toast.Show(scene, "Game Saved — Slot 1", false, 2.5f);
    ASSERT_TRUE(toast.IsOpen());
    EXPECT_FLOAT_EQ(toast.GetAlpha(), 1.0f);

    // Advance 1.5s -> 1.0s left (at start of fade window, alpha == 1.0f)
    for (int i = 0; i < 15; ++i) {
        Engine::Time::Update();
        scene.Update(0.0f);
    }
    EXPECT_TRUE(toast.IsOpen());
    EXPECT_NEAR(toast.GetRemainingSeconds(), 1.0f, 1e-4f);
    EXPECT_NEAR(toast.GetAlpha(), 1.0f, 1e-4f);

    // Advance 0.5s more -> 0.5s left -> alpha == 0.5f
    for (int i = 0; i < 5; ++i) {
        Engine::Time::Update();
        scene.Update(0.0f);
    }
    EXPECT_TRUE(toast.IsOpen());
    EXPECT_NEAR(toast.GetAlpha(), 0.5f, 1e-4f);

    // Advance final 0.5s -> dismissed cleanly
    for (int i = 0; i < 5; ++i) {
        Engine::Time::Update();
        scene.Update(0.0f);
    }
    EXPECT_FALSE(toast.IsOpen());

    Engine::Time::Reset();
}

TEST(SandboxUnitTest, SettingsMenuOverlayLivePreviewApplyPersistsAndCancelReverts) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();

    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_uix07_settings_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::AudioManager::SetBusVolume(Engine::AudioBus::Master, 0.8f);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);

    Engine::Scene scene("SettingsMenuOverlayTestScene");
    Sandbox::UI::MenuOverlayStack stack;
    Sandbox::UI::TitleMenuOverlay titleOverlay;
    titleOverlay.OwnerStack = &stack;

    ASSERT_TRUE(stack.Push(&titleOverlay, scene));
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    auto* settingsBtnGo = titleOverlay.GetSettingsButton(scene);
    ASSERT_NE(settingsBtnGo, nullptr);
    ASSERT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
              settingsBtnGo->GetComponent<Engine::UIButtonComponent>());
    settingsBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    ASSERT_TRUE(titleOverlay.IsSettingsOpen());
    auto& settings = titleOverlay.GetSettingsOverlay();

    // Decrement Master Volume live (0.8 -> 0.7) and cycle Control Scheme (Auto -> Mouse + KB)
    auto masterRow = settings.GetBusVolumeRow(static_cast<size_t>(Engine::AudioBus::Master));
    ASSERT_NE(masterRow.DecrementButton, nullptr);
    ASSERT_NE(masterRow.ValueLabel, nullptr);
    masterRow.DecrementButton->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.7f, 1e-4f);
    EXPECT_EQ(masterRow.ValueLabel->text, "70%");

    auto schemeRow = settings.GetControlSchemeRow();
    ASSERT_NE(schemeRow.IncrementButton, nullptr);
    schemeRow.IncrementButton->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_EQ(Engine::Input::GetControlSchemePreference(), Engine::ControlSchemePreference::KeyboardMouse);

    // Cancel / Back reverts live audio & control scheme changes and restores focus to Btn_Settings
    auto* cancelBtnGo = settings.GetCancelButton(scene);
    ASSERT_NE(cancelBtnGo, nullptr);
    cancelBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(titleOverlay.IsSettingsOpen());
    EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.8f, 1e-4f);
    EXPECT_EQ(Engine::Input::GetControlSchemePreference(), Engine::ControlSchemePreference::Auto);
    EXPECT_FALSE(Engine::SaveManager::HasUserSettings());
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
              titleOverlay.GetSettingsButton(scene)->GetComponent<Engine::UIButtonComponent>());

    // Re-open, set Master Volume to 0.50f and Fullscreen ON, click Apply & Back -> persists to user_settings.json
    titleOverlay.ToggleSettings();
    ASSERT_TRUE(titleOverlay.IsSettingsOpen());
    masterRow = settings.GetBusVolumeRow(static_cast<size_t>(Engine::AudioBus::Master));
    for (int i = 0; i < 3; ++i) {
        masterRow.DecrementButton->GetComponent<Engine::UIButtonComponent>()->Click();
    }
    EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.5f, 1e-4f);

    auto* fsGo = settings.GetFullscreenButton(scene);
    ASSERT_NE(fsGo, nullptr);
    fsGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(settings.GetWorkingSettings().Fullscreen);

    auto* applyGo = settings.GetApplyButton(scene);
    ASSERT_NE(applyGo, nullptr);
    applyGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(titleOverlay.IsSettingsOpen());
    EXPECT_TRUE(Engine::SaveManager::HasUserSettings());

    // Delete any save slots and verify user_settings.json persists independently
    Engine::UserSettingsData reloaded;
    ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(reloaded));
    EXPECT_NEAR(reloaded.BusVolumes[0], 0.5f, 1e-4f);
    EXPECT_TRUE(reloaded.Fullscreen);

    // Esc revert check: open Settings, increment Master Volume (0.5 -> 0.6), press Esc ("UICancel") -> reverts to 0.5
    titleOverlay.ToggleSettings();
    ASSERT_TRUE(titleOverlay.IsSettingsOpen());
    settings.GetBusVolumeRow(0).IncrementButton->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.6f, 1e-4f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(stack.Update(scene));
    EXPECT_FALSE(titleOverlay.IsSettingsOpen());
    EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.5f, 1e-4f);

    stack.Clear(&scene);
    Engine::AudioManager::SetBusVolume(Engine::AudioBus::Master, 1.0f);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, GlobalUserSettingsSurviveAcrossSlotsAndSlotDeletion) {
    Engine::Time::Reset();
    Engine::Input::Init();
    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_sav03_global_settings_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::UserSettingsData globalSettings;
    globalSettings.BusVolumes[0] = 0.35f;
    globalSettings.ControlScheme = Engine::ControlSchemePreference::KeyboardOnly;
    globalSettings.LastPlayedSlotIndex = 1;
    ASSERT_TRUE(Engine::SaveManager::SaveUserSettingsAtomic(globalSettings));

    // Populate slots 0, 1, 2 with stale legacy BusVolumes[0] == 1.0f and load each via RunSessionManager
    for (uint32_t slot = 0; slot < 3; ++slot) {
        Engine::PlayerProfileData p;
        p.ProfileName = "Hero_" + std::to_string(slot);
        p.BusVolumes[0] = 1.0f;
        p.SelectedWeaponId = (slot == 1) ? "weapon_halberd_t1" : "weapon_maul_t1";
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(slot, p));
    }

    auto& session = RunSessionManager::Get();
    for (uint32_t slot = 0; slot < 3; ++slot) {
        ASSERT_TRUE(session.LoadOrCreateProfile(slot));
        EXPECT_NEAR(Engine::AudioManager::GetBusVolume(Engine::AudioBus::Master), 0.35f, 1e-4f);
        EXPECT_EQ(Engine::Input::GetControlSchemePreference(), Engine::ControlSchemePreference::KeyboardOnly);
        EXPECT_EQ(session.Profile.ProfileName, "Hero_" + std::to_string(slot));
    }

    // Delete all 3 save slots -> user_settings.json survives untouched
    for (uint32_t slot = 0; slot < 3; ++slot) {
        EXPECT_TRUE(Engine::SaveManager::DeleteProfile(slot));
    }
    EXPECT_TRUE(Engine::SaveManager::HasUserSettings());
    Engine::UserSettingsData reloaded;
    ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(reloaded));
    EXPECT_NEAR(reloaded.BusVolumes[0], 0.35f, 1e-4f);
    EXPECT_EQ(reloaded.ControlScheme, Engine::ControlSchemePreference::KeyboardOnly);
    EXPECT_EQ(reloaded.LastPlayedSlotIndex, 1);

    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.NextRunSeed = 42ULL;
    session.ResetRunTelemetry();

    Engine::AudioManager::SetBusVolume(Engine::AudioBus::Master, 1.0f);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, ActiveRunSnapshotCaptureSaveAndRestorePreservesExactMidRunState) {
    Engine::Time::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_sav04_midrun_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.Profile.UnlockedRootRanks["root_iron_sinew"] = 1u;
    session.SelectedWeaponId = "weapon_halberd_t1";
    session.SelectedRuneId = "rune_chronos";

    // 1. Run until 01:45 (105s), draft 2 branches, spend/set resources, place 1 SplinterBarricade
    {
        auto runScene = Sandbox::AlphaRunScene::Create(1337ULL);
        Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(runScene);
        runScene->OnRuntimeStart();

        auto* player = Sandbox::SceneContext::GetPlayer(*runScene);
        ASSERT_NE(player, nullptr);
        player->GetTransform()->position = { 6.5f, 0.0f, -4.25f };
        player->GetTransform()->SnapshotPrevious();

        auto* stats = player->GetComponent<Sandbox::PlayerStatsComponent>();
        auto* health = player->GetComponent<Sandbox::HealthComponent>();
        auto* torch = Sandbox::TorchComponent::FindOnEntityOrChildren(player);
        auto* weapon = player->GetComponent<Sandbox::WeaponController>();
        auto* prog = player->GetComponent<Sandbox::RunProgressionComponent>();
        auto* placer = player->GetComponent<Sandbox::StructurePlacerComponent>();
        ASSERT_NE(stats, nullptr);
        ASSERT_NE(health, nullptr);
        ASSERT_NE(torch, nullptr);
        ASSERT_NE(weapon, nullptr);
        ASSERT_NE(prog, nullptr);
        ASSERT_NE(placer, nullptr);

        // Find WaveDirector
        Sandbox::WaveDirectorComponent* director = nullptr;
        for (const auto& go : runScene->GetGameObjects()) {
            if (go) {
                if (auto* d = go->GetComponent<Sandbox::WaveDirectorComponent>()) {
                    director = d;
                    break;
                }
            }
        }
        ASSERT_NE(director, nullptr);
        director->AdvanceClockForTest(105.0f);

        prog->RestoreProgress(2, { "branch_thick_bark", "branch_cleaving_momentum" });
        const float swingArcWithBranches = weapon->GetEquippedWeapon().SwingArcDeg;

        stats->Wood = 20;
        stats->XP = 40;
        stats->RunAshes = 88;
        health->MaxHP = 145.0f;
        health->CurrentHP = 72.0f;
        torch->Fuel = 65.0f;
        session.EnemiesSlain = 23u;
        session.DominoKills = 4u;

        // Place 1 SplinterBarricade (wood: 20 -> 14 if cost is 6; explicitly test Wood=14 before capture)
        auto* barricadeGo = placer->RestoreStructureAt(
            Engine::RadialWheelItem::SplinterBarricade, { 8.0f, 0.0f, -3.5f }, 85.0f);
        ASSERT_NE(barricadeGo, nullptr);
        stats->Wood = 14;

        ASSERT_TRUE(session.CaptureActiveRunSnapshot(*runScene));
        ASSERT_EQ(session.Profile.ActiveRun.PlacedDeployables.size(), 1u);
        ASSERT_TRUE(session.SaveProfile());
        EXPECT_GT(swingArcWithBranches, 90.0f);

        runScene->OnRuntimeStop();
        Sandbox::SceneContext::Invalidate(*runScene);
    }

    // 2. Simulate restart: wipe in-memory session state, reload slot 0, restore into fresh AlphaRunScene
    session.Profile = Engine::PlayerProfileData{};
    session.ActiveRunSeed = 1ULL;
    session.EnemiesSlain = 0;
    session.DominoKills = 0;

    ASSERT_TRUE(session.LoadOrCreateProfile(0));
    ASSERT_TRUE(session.Profile.ActiveRun.HasActiveRun);
    EXPECT_EQ(session.Profile.ActiveRun.RunSeed, 1337ULL);

    {
        auto resumedScene = Sandbox::AlphaRunScene::Create(session.Profile.ActiveRun.RunSeed);
        Sandbox::AlphaRunScene::BindRuntimeGameplayScripts(resumedScene);
        ASSERT_TRUE(session.RestoreActiveRunSnapshot(*resumedScene));
        resumedScene->OnRuntimeStart();

        auto* player = Sandbox::SceneContext::GetPlayer(*resumedScene);
        ASSERT_NE(player, nullptr);
        EXPECT_NEAR(player->GetTransform()->position.x, 6.5f, 1e-3f);
        EXPECT_NEAR(player->GetTransform()->position.z, -4.25f, 1e-3f);

        auto* stats = player->GetComponent<Sandbox::PlayerStatsComponent>();
        auto* health = player->GetComponent<Sandbox::HealthComponent>();
        auto* torch = Sandbox::TorchComponent::FindOnEntityOrChildren(player);
        auto* weapon = player->GetComponent<Sandbox::WeaponController>();
        auto* rune = player->GetComponent<Sandbox::RuneCasterComponent>();
        auto* prog = player->GetComponent<Sandbox::RunProgressionComponent>();
        ASSERT_NE(stats, nullptr);
        ASSERT_NE(health, nullptr);
        ASSERT_NE(torch, nullptr);
        ASSERT_NE(weapon, nullptr);
        ASSERT_NE(rune, nullptr);
        ASSERT_NE(prog, nullptr);

        EXPECT_NEAR(health->CurrentHP, 72.0f, 1e-3f);
        EXPECT_NEAR(health->MaxHP, 145.0f, 1e-3f);
        EXPECT_NEAR(torch->Fuel, 65.0f, 1e-3f);
        EXPECT_EQ(stats->Wood, 14);
        EXPECT_EQ(stats->XP, 40);
        EXPECT_EQ(stats->RunAshes, 88);
        EXPECT_EQ(weapon->GetEquippedWeapon().Id, "weapon_halberd_t1");
        EXPECT_EQ(rune->GetEquippedRune().Id, "rune_chronos");
        EXPECT_EQ(prog->GetLevel(), 2);
        ASSERT_EQ(prog->GetAcquiredBranchIds().size(), 2u);
        EXPECT_FLOAT_EQ(weapon->GetEquippedWeapon().SwingArcDeg, 110.0f);

        Sandbox::WaveDirectorComponent* director = nullptr;
        Sandbox::DeployableStructureComponent* restoredBarricade = nullptr;
        for (const auto& go : resumedScene->GetGameObjects()) {
            if (!go) continue;
            if (auto* d = go->GetComponent<Sandbox::WaveDirectorComponent>()) director = d;
            if (auto* dep = go->GetComponent<Sandbox::DeployableStructureComponent>()) restoredBarricade = dep;
        }
        ASSERT_NE(director, nullptr);
        EXPECT_NEAR(director->GetElapsedSeconds(), 105.0f, 1e-3f);
        EXPECT_EQ(director->GetCurrentPhase(), Sandbox::NightPhase::DeepNight);
        ASSERT_NE(restoredBarricade, nullptr);
        EXPECT_EQ(restoredBarricade->GetKind(), Engine::RadialWheelItem::SplinterBarricade);
        auto* depHealth = restoredBarricade->GetGameObject()->GetComponent<Sandbox::HealthComponent>();
        ASSERT_NE(depHealth, nullptr);
        EXPECT_NEAR(depHealth->CurrentHP, 85.0f, 1e-3f);

        resumedScene->OnRuntimeStop();
        Sandbox::SceneContext::Invalidate(*resumedScene);
    }

    // 3. Finishing or dying clears HasActiveRun
    session.BankRunSummary(120.0f, 30u, 5u, 45ULL, false);
    Engine::PlayerProfileData reloadedAfterFinish;
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, reloadedAfterFinish));
    EXPECT_FALSE(reloadedAfterFinish.ActiveRun.HasActiveRun);
    EXPECT_FALSE(Engine::SaveManager::ReadSlotMetadata(0).HasActiveRun);

    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.NextRunSeed = 42ULL;
    session.ResetRunTelemetry();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, SlotLifecycleNewGameSaveContinueLoadDeleteAndReturnToMenu) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_sav05_lifecycle_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.ResetRunTelemetry();

    // 1. Empty directory -> CanContinue == false
    EXPECT_FALSE(session.CanContinue());
    EXPECT_EQ(session.ResolveContinueSlot(), -1);
    EXPECT_FALSE(session.ContinueGame(0.04f));

    // Seed initial scene so SceneManager::UpdateTransition has an active scene
    auto bootScene = std::make_shared<Engine::Scene>("BootTemp");
    Engine::SceneManager::LoadScene(bootScene);
    bootScene->OnRuntimeStart();

    // Simulate paused/blocked state right before StartNewGame -> transition must clear pause & block
    Sandbox::UI::SimulationPauseStack::Acquire();
    Engine::Input::SetGameplayInputBlocked(true);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);

    // 2. New Game on Slot 1 ("NightWatch") -> transitions to SanctuaryHub cleanly
    ASSERT_TRUE(session.StartNewGame(1, "NightWatch", 0.04f));
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    for (int i = 0; i < 8; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto hubScene = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(hubScene, nullptr);
    EXPECT_EQ(hubScene->GetName(), "SanctuaryHub");
    EXPECT_EQ(session.SlotIndex, 1u);
    EXPECT_EQ(session.Profile.ProfileName, "NightWatch");
    EXPECT_EQ(session.Profile.BankedAshes, 0ULL);
    EXPECT_FALSE(session.Profile.ActiveRun.HasActiveRun);
    EXPECT_TRUE(session.CanContinue());
    EXPECT_EQ(session.ResolveContinueSlot(), 1);

    // 3. Transition to AlphaRun on Slot 1, advance run state, and SaveCurrentGame
    ASSERT_TRUE(RunTransitionService::StartRunWithSeed(777ULL, 0.04f));
    for (int i = 0; i < 8; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto runScene = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(runScene, nullptr);
    EXPECT_EQ(runScene->GetName(), "AlphaRun");

    auto* player = Sandbox::SceneContext::GetPlayer(*runScene);
    ASSERT_NE(player, nullptr);
    auto* stats = player->GetComponent<Sandbox::PlayerStatsComponent>();
    ASSERT_NE(stats, nullptr);
    stats->Wood = 17;
    Sandbox::WaveDirectorComponent* director = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (go) {
            if (auto* d = go->GetComponent<Sandbox::WaveDirectorComponent>()) {
                director = d;
                break;
            }
        }
    }
    ASSERT_NE(director, nullptr);
    director->AdvanceClockForTest(75.0f);

    ASSERT_TRUE(session.SaveCurrentGame(runScene.get()));
    EXPECT_TRUE(session.Profile.ActiveRun.HasActiveRun);
    EXPECT_EQ(session.Profile.ActiveRun.Wood, 17);
    EXPECT_NEAR(session.Profile.ActiveRun.ElapsedSeconds, 75.0f, 1e-3f);

    // 4. Create Slot 0 (hub-only, Ashes = 333) and LoadSlotAndEnter(0) -> swaps to SanctuaryHub on Slot 0
    {
        Engine::PlayerProfileData slot0;
        slot0.ProfileName = "AshenZero";
        slot0.BankedAshes = 333ULL;
        slot0.LastSavedUnixSec = 10ULL;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(0, slot0));
    }
    ASSERT_TRUE(session.LoadSlotAndEnter(0, 0.04f));
    for (int i = 0; i < 8; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto loadedHub = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(loadedHub, nullptr);
    EXPECT_EQ(loadedHub->GetName(), "SanctuaryHub");
    EXPECT_EQ(session.SlotIndex, 0u);
    EXPECT_EQ(session.Profile.BankedAshes, 333ULL);
    EXPECT_EQ(session.ResolveContinueSlot(), 0);

    // 5. Delete active Slot 0 -> clears stale state and Continue falls back to valid Slot 1
    ASSERT_TRUE(session.DeleteSlot(0));
    EXPECT_FALSE(Engine::SaveManager::HasProfile(0));
    EXPECT_EQ(session.Profile.BankedAshes, 0ULL);
    EXPECT_TRUE(session.CanContinue());
    EXPECT_EQ(session.ResolveContinueSlot(), 1);

    // 6. ContinueGame() resumes Slot 1 mid-run with exact Wood=17 & ElapsedSeconds=75.0f
    ASSERT_TRUE(session.ContinueGame(0.04f));
    for (int i = 0; i < 8; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto continuedRun = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(continuedRun, nullptr);
    EXPECT_EQ(continuedRun->GetName(), "AlphaRun");
    EXPECT_EQ(session.SlotIndex, 1u);
    auto* resumedPlayer = Sandbox::SceneContext::GetPlayer(*continuedRun);
    ASSERT_NE(resumedPlayer, nullptr);
    EXPECT_EQ(resumedPlayer->GetComponent<Sandbox::PlayerStatsComponent>()->Wood, 17);

    // 7. RegisterStartMenuFactory & ReturnToStartMenu
    Sandbox::RunTransitionService::RegisterStartMenuFactory([]() {
        return std::make_shared<Engine::Scene>("StartMenuMock");
    });
    EXPECT_TRUE(Sandbox::RunTransitionService::HasStartMenuFactory());
    ASSERT_TRUE(Sandbox::RunTransitionService::ReturnToStartMenu(0.04f));
    for (int i = 0; i < 8; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
    EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "StartMenuMock");

    Sandbox::RunTransitionService::RegisterStartMenuFactory(nullptr);
    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.NextRunSeed = 42ULL;
    session.ResetRunTelemetry();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(SandboxUnitTest, SaveLoadMenuOverlayRendersSlotsAndHandlesNewGameOverwriteLoadAndDelete) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    const auto tempDir = std::filesystem::temp_directory_path() / "umbral_sav06_browser_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    // Prepare 3 distinct slot states:
    // Slot 0 = Hub save (Ashes=120)
    // Slot 1 = Active run (Wave 1 -> Wave 2 display, 105s = 01:45, Ashes=50)
    // Slot 2 = Corrupt file on disk
    {
        Engine::PlayerProfileData s0;
        s0.ProfileName = "LanternOne";
        s0.BankedAshes = 120ULL;
        s0.TotalRuns = 3u;
        s0.BestSurvivalSeconds = 215u;
        s0.TotalPlaytimeSec = 605ULL;
        s0.LastSavedUnixSec = 1765380000ULL;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(0, s0));

        Engine::PlayerProfileData s1;
        s1.ProfileName = "NightRunner";
        s1.BankedAshes = 50ULL;
        s1.LastSavedUnixSec = 1765380100ULL;
        s1.ActiveRun.HasActiveRun = true;
        s1.ActiveRun.RunSeed = 808ULL;
        s1.ActiveRun.ElapsedSeconds = 105.0f;
        s1.ActiveRun.WaveIndex = 1u;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(1, s1));

        std::ofstream corrupt(tempDir / "profile_2.json", std::ios::trunc | std::ios::binary);
        corrupt << "{ corrupt_slot_bytes ";
    }

    auto hostScene = std::make_shared<Engine::Scene>("BrowserHostScene");
    Engine::SceneManager::LoadScene(hostScene);
    hostScene->OnRuntimeStart();

    Sandbox::UI::MenuOverlayStack stack;
    Sandbox::UI::SaveLoadMenuOverlay browser;
    browser.OwnerStack = &stack;

    // 1. Load Mode (Pause-style with ConfirmLoad = true)
    browser.Mode = Sandbox::UI::SaveLoadMode::Load;
    browser.ConfirmLoad = true;
    ASSERT_TRUE(stack.Push(&browser, *hostScene));

    EXPECT_EQ(browser.GetSlotStatusLabel(*hostScene, 0)->text, "Sanctuary Hub");
    EXPECT_NE(browser.GetSlotStatusLabel(*hostScene, 1)->text.find("Active Run"), std::string::npos);
    EXPECT_NE(browser.GetSlotStatusLabel(*hostScene, 1)->text.find("01:45"), std::string::npos);
    EXPECT_EQ(browser.GetSlotStatusLabel(*hostScene, 2)->text, "Corrupt Save — Delete to Reuse");
    EXPECT_EQ(browser.GetSlotTitleLabel(*hostScene, 0)->text, "Slot 1 — LanternOne");
    EXPECT_NE(browser.GetSlotStatsLabel(*hostScene, 0)->text.find("120"), std::string::npos);

    // Slot 2 card is disabled in Load mode, Delete stays interactable for cleanup
    auto* card0 = browser.GetSlotCardButton(*hostScene, 0)->GetComponent<Engine::UIButtonComponent>();
    auto* card1 = browser.GetSlotCardButton(*hostScene, 1)->GetComponent<Engine::UIButtonComponent>();
    auto* card2 = browser.GetSlotCardButton(*hostScene, 2)->GetComponent<Engine::UIButtonComponent>();
    auto* del2 = browser.GetDeleteButton(*hostScene, 2)->GetComponent<Engine::UIButtonComponent>();
    auto* backBtn = browser.GetBackButton(*hostScene)->GetComponent<Engine::UIButtonComponent>();
    EXPECT_TRUE(card0->Interactable);
    EXPECT_TRUE(card1->Interactable);
    EXPECT_FALSE(card2->Interactable);
    EXPECT_TRUE(del2->Interactable);
    EXPECT_TRUE(backBtn->Interactable);

    // Focus navigation traverses Card0 -> Card1 -> Del2 -> Back -> Card0 cleanly
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), card0);
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, *hostScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), card1);
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, *hostScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), del2);
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, *hostScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), backBtn);
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, *hostScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), card0);

    // Delete corrupt Slot 2 via Delete button -> ConfirmModalOverlay defaults focus to Cancel -> confirm deletes Slot 2
    del2->Click();
    ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
              browser.GetConfirmModal().GetSecondaryButton(*hostScene)->GetComponent<Engine::UIButtonComponent>());
    browser.GetConfirmModal().GetPrimaryButton(*hostScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(browser.GetConfirmModal().IsOpen());
    EXPECT_FALSE(Engine::SaveManager::HasProfile(2));
    EXPECT_EQ(browser.GetSlotStatusLabel(*hostScene, 2)->text, "Empty Slot");
    EXPECT_FALSE(del2->Interactable);

    // Pause-menu Load prompts ConfirmModalOverlay ("Load Slot 1?") -> Esc aborts without loading
    card0->Click();
    ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(stack.Update(*hostScene));
    EXPECT_FALSE(browser.GetConfirmModal().IsOpen());
    EXPECT_FALSE(Engine::SceneManager::IsTransitioning());

    // Start-menu Load (ConfirmLoad = false) loads immediately without modal
    browser.ConfirmLoad = false;
    card0->Click();
    EXPECT_FALSE(browser.IsOpen());
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 24; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto loadedHub = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(loadedHub, nullptr);
    EXPECT_EQ(loadedHub->GetName(), "SanctuaryHub");
    EXPECT_EQ(RunSessionManager::Get().SlotIndex, 0u);
    EXPECT_EQ(RunSessionManager::Get().Profile.BankedAshes, 120ULL);

    // 2. Save Mode: saving to active Slot 0 saves immediately; saving over occupied Slot 1 opens Overwrite modal
    browser.Mode = Sandbox::UI::SaveLoadMode::Save;
    ASSERT_TRUE(stack.Push(&browser, *loadedHub));
    RunSessionManager::Get().Profile.BankedAshes = 444ULL;
    browser.GetSlotCardButton(*loadedHub, 0)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(browser.GetConfirmModal().IsOpen());
    EXPECT_EQ(Engine::SaveManager::ReadSlotMetadata(0).BankedAshes, 444ULL);

    browser.GetSlotCardButton(*loadedHub, 1)->GetComponent<Engine::UIButtonComponent>()->Click();
    ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
    browser.GetConfirmModal().GetPrimaryButton(*loadedHub)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_EQ(RunSessionManager::Get().SlotIndex, 1u);
    EXPECT_EQ(Engine::SaveManager::ReadSlotMetadata(1).BankedAshes, 444ULL);
    stack.Clear(loadedHub.get());

    // 3. NewGame Mode: empty Slot 2 starts immediately; occupied Slot 0 opens Overwrite modal
    browser.Mode = Sandbox::UI::SaveLoadMode::NewGame;
    ASSERT_TRUE(stack.Push(&browser, *loadedHub));
    browser.GetSlotCardButton(*loadedHub, 0)->GetComponent<Engine::UIButtonComponent>()->Click();
    ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
    EXPECT_EQ(browser.GetConfirmModal().PrimaryLabel, "Overwrite");
    browser.GetConfirmModal().GetPrimaryButton(*loadedHub)->GetComponent<Engine::UIButtonComponent>()->Click();
    for (int i = 0; i < 24; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    EXPECT_EQ(RunSessionManager::Get().SlotIndex, 0u);
    EXPECT_EQ(RunSessionManager::Get().Profile.BankedAshes, 0ULL);

    auto& session = RunSessionManager::Get();
    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.NextRunSeed = 42ULL;
    session.ResetRunTelemetry();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, StartMenuSceneHasNoPlayerAppliesUserSettingsAndBlocksGameplayInput) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();

    std::error_code ec;
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu01_scene_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::UserSettingsData savedSettings;
    savedSettings.ControlScheme = Engine::ControlSchemePreference::KeyboardOnly;
    savedSettings.KeyboardPreset = Engine::KeyboardLayoutPreset::ClassicSingle;
    savedSettings.BusVolumes[0] = 0.45f;
    ASSERT_TRUE(Engine::SaveManager::SaveUserSettingsAtomic(savedSettings));

    auto menuScene = Sandbox::StartMenuScene::Create();
    ASSERT_NE(menuScene, nullptr);
    EXPECT_TRUE(Sandbox::StartMenuScene::IsStartMenuScene(*menuScene));
    EXPECT_TRUE(RunTransitionService::HasStartMenuFactory());
    EXPECT_EQ(Engine::Input::GetControlSchemePreference(), Engine::ControlSchemePreference::KeyboardOnly);

    bool hasCamera = false;
    bool hasWind = false;
    bool hasFlickeringBrazierLight = false;
    bool hasAutoEmbers = false;
    bool hasPlayerController = false;
    bool hasWeaponController = false;
    bool hasRuneCaster = false;
    for (const auto& go : menuScene->GetGameObjects()) {
        if (!go) {
            continue;
        }
        if (go->GetComponent<Engine::CameraComponent>()) {
            hasCamera = true;
        }
        if (go->GetComponent<Engine::WindComponent>()) {
            hasWind = true;
        }
        if (auto* pt = go->GetComponent<Engine::PointLightComponent>()) {
            if (pt->Flicker && pt->Semantic == Engine::LightSemantic::SafeLifeline) {
                hasFlickeringBrazierLight = true;
            }
        }
        if (auto* ps = go->GetComponent<Engine::ParticleSystem>()) {
            if (ps->AutoEmit && ps->EmissiveParticles) {
                hasAutoEmbers = true;
            }
        }
        if (go->GetComponent<PlayerController>()) {
            hasPlayerController = true;
        }
        if (go->GetComponent<WeaponController>()) {
            hasWeaponController = true;
        }
        if (go->GetComponent<RuneCasterComponent>()) {
            hasRuneCaster = true;
        }
    }
    EXPECT_TRUE(hasCamera);
    EXPECT_TRUE(hasWind);
    EXPECT_TRUE(hasFlickeringBrazierLight);
    EXPECT_TRUE(hasAutoEmbers);
    EXPECT_FALSE(hasPlayerController);
    EXPECT_FALSE(hasWeaponController);
    EXPECT_FALSE(hasRuneCaster);

    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(menuScene);
    menuScene->OnRuntimeStart();
    menuScene->UpdateRuntime(1.0f / 60.0f);

    auto findByName = [](const Engine::Scene& scene, std::string_view name) -> Engine::GameObject* {
        for (const auto& go : scene.GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    auto* host = findByName(*menuScene, "StartMenuHost");
    ASSERT_NE(host, nullptr);
    auto* ctrl = host->GetComponent<Sandbox::StartMenuControllerComponent>();
    ASSERT_NE(ctrl, nullptr);
    EXPECT_TRUE(ctrl->GetTitleOverlay().IsOpen());
    EXPECT_EQ(ctrl->GetOverlayStack().Top(), &ctrl->GetTitleOverlay());
    EXPECT_NE(findByName(*menuScene, "TitleOverlayRoot"), nullptr);

    // Initially Btn_Play has default focus in KeyboardOnly mode; move focus to Settings, click it, then Esc pops back
    auto* playBtnGo = ctrl->GetTitleOverlay().GetPlayButton(*menuScene);
    ASSERT_NE(playBtnGo, nullptr);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), playBtnGo->GetComponent<Engine::UIButtonComponent>());

    auto* settingsBtnGo = ctrl->GetTitleOverlay().GetSettingsButton(*menuScene);
    ASSERT_NE(settingsBtnGo, nullptr);
    Engine::UIButtonComponent::SetFocusedButton(settingsBtnGo->GetComponent<Engine::UIButtonComponent>());
    settingsBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(ctrl->GetTitleOverlay().IsSettingsOpen());
    EXPECT_EQ(ctrl->GetOverlayStack().Top(), &ctrl->GetTitleOverlay().GetSettingsOverlay());

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    menuScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(ctrl->GetTitleOverlay().IsSettingsOpen());
    EXPECT_EQ(ctrl->GetOverlayStack().Top(), &ctrl->GetTitleOverlay());
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), settingsBtnGo->GetComponent<Engine::UIButtonComponent>());

    // Root TitleMenuOverlay is non-cancellable
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    menuScene->UpdateRuntime(1.0f / 60.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    menuScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(ctrl->GetTitleOverlay().IsOpen());
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);

    menuScene->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, ReturnToStartMenuFactoryTransitionsCleanlyToStartMenuScene) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();

    std::error_code ec;
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu01_transition_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    // Creating SanctuaryHub registers both gameplay and start-menu factories
    auto hub = AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    EXPECT_TRUE(RunTransitionService::HasStartMenuFactory());

    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(hub);
    EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");

    EXPECT_TRUE(RunTransitionService::ReturnToStartMenu(0.20f));
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 20; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }

    auto active = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(active, nullptr);
    EXPECT_EQ(active->GetName(), "StartMenu");
    EXPECT_TRUE(Sandbox::StartMenuScene::IsStartMenuScene(*active));

    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, StartMenuOverlayFreshInstallHidesContinueAndLoadAndFocusesNewGame) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu02_fresh_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::Scene scene("FreshInstallTitleScene");
    Sandbox::UI::TitleMenuOverlay title;
    Sandbox::UI::MenuOverlayStack stack;
    title.OwnerStack = &stack;
    ASSERT_TRUE(stack.Push(&title, scene, false));

    auto* headerLbl = title.GetHeaderLabel(scene);
    ASSERT_NE(headerLbl, nullptr);
    EXPECT_EQ(headerLbl->text, "Defend The Light");
    EXPECT_TRUE(headerLbl->dropShadow);
    ASSERT_NE(title.GetSubtitleLabel(scene), nullptr);

    auto* continueGo = title.GetContinueButton(scene);
    auto* newGameGo = title.GetNewGameButton(scene);
    auto* loadGo = title.GetLoadGameButton(scene);
    auto* settingsGo = title.GetSettingsButton(scene);
    auto* quitGo = title.GetQuitButton(scene);
    ASSERT_NE(continueGo, nullptr);
    ASSERT_NE(newGameGo, nullptr);
    ASSERT_NE(loadGo, nullptr);
    ASSERT_NE(settingsGo, nullptr);
    ASSERT_NE(quitGo, nullptr);

    EXPECT_FALSE(continueGo->IsActive());
    EXPECT_FALSE(continueGo->GetComponent<Engine::UIButtonComponent>()->Interactable);
    EXPECT_FALSE(loadGo->IsActive());
    EXPECT_FALSE(loadGo->GetComponent<Engine::UIButtonComponent>()->Interactable);

    EXPECT_EQ(title.GetInitialFocusButton(scene), newGameGo);
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), newGameGo->GetComponent<Engine::UIButtonComponent>());

    // Vertical focus wraps cleanly across [New Game, Settings, Exit]
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), settingsGo->GetComponent<Engine::UIButtonComponent>());
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), quitGo->GetComponent<Engine::UIButtonComponent>());
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), newGameGo->GetComponent<Engine::UIButtonComponent>());

    // Clicking New Game pushes SaveLoadMenuOverlay(NewGame)
    newGameGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(title.IsSaveLoadOpen());
    EXPECT_EQ(title.GetSaveLoadOverlay().Mode, Sandbox::UI::SaveLoadMode::NewGame);
    EXPECT_EQ(stack.Top(), &title.GetSaveLoadOverlay());

    stack.Clear(&scene);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, StartMenuOverlayWithSavesShowsContinueSubtitleAndResumesSlot) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu02_saves_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    // Slot 0 = Sanctuary Hub, Slot 1 = Active Run (WaveIndex 2 -> Wave 3), LastPlayedSlotIndex = 1
    {
        Engine::PlayerProfileData s0;
        s0.BankedAshes = 75ULL;
        s0.LastSavedUnixSec = 1000ULL;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(0, s0));

        Engine::PlayerProfileData s1;
        s1.BankedAshes = 180ULL;
        s1.LastSavedUnixSec = 2000ULL;
        s1.ActiveRun.HasActiveRun = true;
        s1.ActiveRun.RunSeed = 31337ULL;
        s1.ActiveRun.WaveIndex = 2u;
        s1.ActiveRun.ElapsedSeconds = 95.0f;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(1, s1));

        Engine::UserSettingsData us;
        us.LastPlayedSlotIndex = 1;
        ASSERT_TRUE(Engine::SaveManager::SaveUserSettingsAtomic(us));
    }

    auto hostScene = Sandbox::StartMenuScene::Create();
    ASSERT_NE(hostScene, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(hostScene);
    hostScene->OnRuntimeStart();
    hostScene->UpdateRuntime(1.0f / 60.0f);

    Sandbox::StartMenuControllerComponent* ctrl = nullptr;
    for (const auto& go : hostScene->GetGameObjects()) {
        if (go && go->GetName() == "StartMenuHost") {
            ctrl = go->GetComponent<Sandbox::StartMenuControllerComponent>();
            break;
        }
    }
    ASSERT_NE(ctrl, nullptr);
    auto& title = ctrl->GetTitleOverlay();
    auto& stack = ctrl->GetOverlayStack();

    auto* continueGo = title.GetContinueButton(*hostScene);
    auto* loadGo = title.GetLoadGameButton(*hostScene);
    auto* contSubLbl = title.GetContinueSubtitleLabel(*hostScene);
    ASSERT_NE(continueGo, nullptr);
    ASSERT_NE(loadGo, nullptr);
    ASSERT_NE(contSubLbl, nullptr);

    EXPECT_TRUE(continueGo->IsActive());
    EXPECT_TRUE(loadGo->IsActive());
    EXPECT_EQ(contSubLbl->text, "Slot 2 | Active Run (Wave 3)");
    EXPECT_EQ(title.GetInitialFocusButton(*hostScene), continueGo);

    // Load Game pushes SaveLoadMenuOverlay(Load)
    loadGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(title.IsSaveLoadOpen());
    EXPECT_EQ(title.GetSaveLoadOverlay().Mode, Sandbox::UI::SaveLoadMode::Load);
    EXPECT_EQ(stack.Top(), &title.GetSaveLoadOverlay());

    // Delete both saves directly, hit Esc -> OnResume updates Continue/Load visibility & falls back to New Game
    RunSessionManager::Get().DeleteSlot(0);
    RunSessionManager::Get().DeleteSlot(1);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    hostScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(title.IsSaveLoadOpen());
    EXPECT_FALSE(continueGo->IsActive());
    EXPECT_FALSE(loadGo->IsActive());
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
              title.GetNewGameButton(*hostScene)->GetComponent<Engine::UIButtonComponent>());

    // Restore a Sanctuary Hub save in Slot 0, refresh, check subtitle, and click Continue
    {
        Engine::Input::BeginFrame();
        Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
        Engine::PlayerProfileData s0;
        s0.LastSavedUnixSec = 3000ULL;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(0, s0));
        Engine::UserSettingsData us;
        us.LastPlayedSlotIndex = 0;
        ASSERT_TRUE(Engine::SaveManager::SaveUserSettingsAtomic(us));
    }
    title.RefreshSaveState();
    EXPECT_TRUE(continueGo->IsActive());
    EXPECT_EQ(contSubLbl->text, "Slot 1 | Sanctuary Hub");

    continueGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
    for (int i = 0; i < 24; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto resumed = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(resumed, nullptr);
    EXPECT_EQ(resumed->GetName(), "SanctuaryHub");
    EXPECT_EQ(RunSessionManager::Get().SlotIndex, 0u);

    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, StartMenuOverlayPortraitSafeAreaAnchorsAndExitFlushesSettings) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu02_portrait_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    Engine::Scene scene("PortraitStartMenuTestScene");
    Sandbox::UI::TitleMenuOverlay title;
    title.Open(scene);

    auto* rootGo = title.GetRootPanel(scene);
    ASSERT_NE(rootGo, nullptr);
    auto* rootPanel = rootGo->GetComponent<Engine::UIPanel>();
    ASSERT_NE(rootPanel, nullptr);
    EXPECT_TRUE(rootPanel->rectTransform.UsePortraitOverride);
    EXPECT_EQ(rootPanel->rectTransform.PortraitAnchorOverride, Engine::UIAnchor::Center);

    // Verify 9:16 portrait (1080x1920) & 10:16 (1000x1600) stay strictly inside the 5% safe area
    const uint32_t widths[2]  = { 1080u, 1000u };
    const uint32_t heights[2] = { 1920u, 1600u };
    for (int i = 0; i < 2; ++i) {
        glm::vec2 bl{ 0.0f }, sz{ 0.0f };
        Engine::UICanvas::ResolveScreenRect(rootPanel->rectTransform, widths[i], heights[i], bl, sz);
        const float safeX = static_cast<float>(widths[i]) * Engine::UICanvas::SafeAreaMarginRatio;
        const float safeY = static_cast<float>(heights[i]) * Engine::UICanvas::SafeAreaMarginRatio;
        EXPECT_GE(bl.x, safeX - 0.5f);
        EXPECT_LE(bl.x + sz.x, static_cast<float>(widths[i]) - safeX + 0.5f);
        EXPECT_GE(bl.y, safeY - 0.5f);
        EXPECT_LE(bl.y + sz.y, static_cast<float>(heights[i]) - safeY + 0.5f);
    }

    // Exit button flushes UserSettingsData and invokes OnQuitRequested
    bool quitCalled = false;
    title.OnQuitRequested = [&]() { quitCalled = true; };
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Gamepad);
    title.GetQuitButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(quitCalled);

    Engine::UserSettingsData persisted;
    ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(persisted));
    EXPECT_EQ(persisted.ControlScheme, Engine::ControlSchemePreference::Gamepad);

    title.Close(&scene);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, SimulationPauseStackAcquireReleaseRestoresTimeInputAndAudio) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
    Engine::MusicDirector::SetMasterMusicVolume(1.0f);
    Sandbox::UI::SimulationPauseStack::Reset();

    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_FLOAT_EQ(Engine::MusicDirector::GetMasterMusicVolume(), 1.0f);

    Sandbox::UI::SimulationPauseStack::Acquire();
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 0.45f, 1e-4f);

    // Nested Acquire keeps pause state locked until depth unwinds to 0
    Sandbox::UI::SimulationPauseStack::Acquire();
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 2);
    Sandbox::UI::SimulationPauseStack::Release();
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));

    Sandbox::UI::SimulationPauseStack::Release();
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 1.0f, 1e-4f);

    // Reset while nested restores all state cleanly
    Sandbox::UI::SimulationPauseStack::Acquire();
    Sandbox::UI::SimulationPauseStack::Acquire();
    Sandbox::UI::SimulationPauseStack::Reset();
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 1.0f, 1e-4f);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, PauseControllerFreezesCombatSimulationAndResumesOnEscOrStart) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
    Engine::MusicDirector::SetMasterMusicVolume(1.0f);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    auto runScene = AlphaRunScene::Create(42ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    ASSERT_NE(runScene, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();

    Sandbox::PauseControllerComponent* pauseCtrl = nullptr;
    Engine::GameObject* player = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (!pauseCtrl) pauseCtrl = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (go->GetName() == "Player") player = go.get();
    }
    ASSERT_NE(pauseCtrl, nullptr);
    ASSERT_NE(player, nullptr);

    TorchComponent* torch = nullptr;
    for (Engine::Transform* child : player->GetTransform()->GetChildren()) {
        if (child && child->GetGameObject()) {
            if (auto* t = child->GetGameObject()->GetComponent<TorchComponent>()) {
                torch = t;
                break;
            }
        }
    }
    ASSERT_NE(torch, nullptr);

    // Step unpaused slightly so scripts initialize cleanly
    runScene->UpdateRuntime(1.0f / 60.0f);
    const float fuelBeforePause = torch->Fuel;
    const glm::vec3 posBeforePause = player->GetTransform()->position;

    // 1. Press Esc ("Pause") -> opens PauseMenuOverlay & freezes simulation/input/audio
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);

    EXPECT_TRUE(pauseCtrl->IsPaused());
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 0.0f);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 0.45f, 1e-4f);
    auto* resumeBtnGo = pauseCtrl->GetPauseOverlay().GetResumeButton(*runScene);
    ASSERT_NE(resumeBtnGo, nullptr);

    // Hold movement + attack while paused (TimeScale == 0 -> deltaTime = 0): zero motion, swing, or torch burn
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, true);
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, true);
    for (int i = 0; i < 6; ++i) {
        runScene->UpdateRuntime(Engine::Time::GetTimeScale() * (1.0f / 60.0f));
    }
    EXPECT_FLOAT_EQ(torch->Fuel, fuelBeforePause);
    EXPECT_EQ(player->GetTransform()->position, posBeforePause);
    EXPECT_EQ(player->GetComponent<WeaponController>()->GetSwingPhase(), WeaponController::SwingPhase::Idle);

    // 2. Press Gamepad Start -> closes PauseMenuOverlay & restores everything
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, false);
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, false);
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_START, true);
    runScene->UpdateRuntime(0.0f);

    EXPECT_FALSE(pauseCtrl->IsPaused());
    EXPECT_FLOAT_EQ(Engine::Time::GetTimeScale(), 1.0f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 1.0f, 1e-4f);

    // 3. Re-open with Gamepad Start and close via clicking Resume button
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_START, false);
    runScene->UpdateRuntime(1.0f / 60.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_START, true);
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(pauseCtrl->IsPaused());

    resumeBtnGo = pauseCtrl->GetPauseOverlay().GetResumeButton(*runScene);
    ASSERT_NE(resumeBtnGo, nullptr);
    resumeBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(pauseCtrl->IsPaused());
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());

    runScene->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetGamepadConnectedForTesting(false);
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, PauseControllerPrecedenceGuardsAndSubmenuPop) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_pau01_precedence_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    // Build SanctuaryHub and dismiss TitleOverlay first
    auto hub = AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(hub);
    hub->OnRuntimeStart();

    Sandbox::PauseControllerComponent* hubPause = nullptr;
    TitleOverlayComponent* titleStation = nullptr;
    for (const auto& go : hub->GetGameObjects()) {
        if (!go) continue;
        if (!hubPause) hubPause = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (auto* st = go->GetComponent<TitleOverlayComponent>(); st && st->Kind == SanctuaryStationKind::TitleOverlay) {
            titleStation = st;
        }
    }
    ASSERT_NE(hubPause, nullptr);
    ASSERT_NE(titleStation, nullptr);

    // While TitleOverlay is open in Hub, Esc does not open PauseMenuOverlay
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    hub->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(hubPause->IsPaused());

    // Dismiss TitleOverlay -> Pause opens cleanly & pops child Settings submenu before closing Pause
    titleStation->DismissTitle();
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    hub->UpdateRuntime(1.0f / 60.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    hub->UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(hubPause->IsPaused());

    Sandbox::UI::SettingsMenuOverlay settingsSub;
    settingsSub.OwnerStack = &hubPause->GetOverlayStack();
    ASSERT_TRUE(hubPause->GetOverlayStack().Push(&settingsSub, *hub));
    EXPECT_EQ(hubPause->GetOverlayStack().Top(), &settingsSub);

    // Pressing Esc pops Settings back to PauseMenuOverlay (still paused!)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    hub->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    hub->UpdateRuntime(0.0f);
    EXPECT_FALSE(settingsSub.IsOpen());
    EXPECT_EQ(hubPause->GetOverlayStack().Top(), &hubPause->GetPauseOverlay());
    EXPECT_TRUE(hubPause->IsPaused());

    // Next Esc closes PauseMenuOverlay and resumes
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    hub->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    hub->UpdateRuntime(0.0f);
    EXPECT_FALSE(hubPause->IsPaused());

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);

    // Transition guard + BranchDraft + RadialWheel Esc isolation in AlphaRunScene
    auto runScene = AlphaRunScene::Create(99ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();

    Sandbox::PauseControllerComponent* runPause = nullptr;
    Engine::UIRadialWheelComponent* wheel = nullptr;
    AlphaHUDController* hud = nullptr;
    RunProgressionComponent* prog = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (!runPause) runPause = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (!wheel) wheel = go->GetComponent<Engine::UIRadialWheelComponent>();
        if (!hud) hud = go->GetComponent<AlphaHUDController>();
        if (auto* p = go->GetComponent<RunProgressionComponent>()) prog = p;
    }
    ASSERT_NE(runPause, nullptr);
    ASSERT_NE(hud, nullptr);
    ASSERT_NE(prog, nullptr);
    runScene->UpdateRuntime(1.0f / 60.0f);
    ASSERT_FALSE(runPause->IsPaused());
    wheel = hud->GetRadialWheel();
    ASSERT_NE(wheel, nullptr);

    // Open Radial Wheel -> Esc closes ONLY the wheel, never opening Pause on the same frame
    wheel->Open();
    ASSERT_TRUE(wheel->IsOpen);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(wheel->IsOpen);
    EXPECT_FALSE(runPause->IsPaused());

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    runScene->UpdateRuntime(1.0f / 60.0f);

    // While BranchDraftOverlay is open, Esc cannot open PauseMenuOverlay
    runScene->FindFirstGameObjectWithTag(Engine::EntityTag::Player)->GetComponent<PlayerStatsComponent>()->AddXP(1000);
    runScene->UpdateRuntime(1.0f / 60.0f);
    ASSERT_TRUE(prog->IsDraftOpen());
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    runScene->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);
    EXPECT_FALSE(runPause->IsPaused());

    // While transitioning, Pause is ignored
    ASSERT_TRUE(prog->SelectCard(0));
    Engine::SceneManager::TransitionToScene([]() { return AlphaRunScene::CreateSanctuaryHubScene(); }, 0.2f);
    ASSERT_TRUE(Engine::SceneManager::IsTransitioning());
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(runPause->IsPaused());

    runScene->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, PauseMenuOverlayContextButtonsAndSaveLoadSettingsSubmenus) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_pau02_context_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.ResetRunTelemetry();

    // 1. AlphaRunScene PauseMenuOverlay: 7 buttons + Night Survival subtitle + toast Save Game
    auto runScene = AlphaRunScene::Create(42ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    ASSERT_NE(runScene, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();
    runScene->UpdateRuntime(1.0f / 60.0f);

    Sandbox::PauseControllerComponent* runPause = nullptr;
    WaveDirectorComponent* waveDir = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (!runPause) runPause = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (!waveDir) waveDir = go->GetComponent<WaveDirectorComponent>();
    }
    ASSERT_NE(runPause, nullptr);
    ASSERT_NE(waveDir, nullptr);
    waveDir->AdvanceClockForTest(85.0f); // DeepNight -> Wave 2, 01:25

    ASSERT_TRUE(runPause->OpenPause());
    auto& pause = runPause->GetPauseOverlay();
    ASSERT_TRUE(pause.IsOpen());

    auto* backdrop = pause.GetRootBackdrop(*runScene);
    ASSERT_NE(backdrop, nullptr);
    auto* backdropPanel = backdrop->GetComponent<Engine::UIPanel>();
    ASSERT_NE(backdropPanel, nullptr);
    EXPECT_TRUE(backdropPanel->rectTransform.IgnoreSafeArea);
    EXPECT_EQ(backdropPanel->rectTransform.ZOrder, 240);
    EXPECT_NEAR(backdropPanel->color.a, 0.72f, 1e-4f);

    ASSERT_NE(pause.GetCardPanel(*runScene), nullptr);
    EXPECT_EQ(pause.GetCardPanel(*runScene)->GetComponent<Engine::UIPanel>()->rectTransform.ZOrder, 241);
    EXPECT_EQ(pause.GetHeaderLabel(*runScene)->text, "PAUSED");
    EXPECT_EQ(pause.GetContextSubtitleLabel(*runScene)->text, "Night Survival | Wave 2 | 01:25");

    // Verify all 7 buttons exist & wrap vertically
    auto* resumeGo = pause.GetResumeButton(*runScene);
    auto* saveGo = pause.GetSaveButton(*runScene);
    auto* loadGo = pause.GetLoadButton(*runScene);
    auto* settingsGo = pause.GetSettingsButton(*runScene);
    auto* returnSanctuaryGo = pause.GetReturnSanctuaryButton(*runScene);
    auto* returnMainGo = pause.GetReturnMainMenuButton(*runScene);
    auto* exitGo = pause.GetExitButton(*runScene);
    ASSERT_NE(resumeGo, nullptr);
    ASSERT_NE(saveGo, nullptr);
    ASSERT_NE(loadGo, nullptr);
    ASSERT_NE(settingsGo, nullptr);
    ASSERT_NE(returnSanctuaryGo, nullptr);
    ASSERT_NE(returnMainGo, nullptr);
    ASSERT_NE(exitGo, nullptr);

    Engine::UIButtonComponent::SetFocusedButton(resumeGo->GetComponent<Engine::UIButtonComponent>());
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Up, *runScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), exitGo->GetComponent<Engine::UIButtonComponent>());
    ASSERT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, *runScene));
    EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(), resumeGo->GetComponent<Engine::UIButtonComponent>());

    // Direct Save Game in AlphaRunScene saves active snapshot & shows ToastNotificationOverlay
    saveGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(Engine::SaveManager::HasProfile(0));
    EXPECT_TRUE(Engine::SaveManager::ReadSlotMetadata(0).HasActiveRun);
    bool hasToast = false;
    for (const auto& go : runScene->GetGameObjects()) {
        if (go && go->GetName() == "ToastNotificationBanner") {
            hasToast = true;
            break;
        }
    }
    EXPECT_TRUE(hasToast);

    // Load Game pushes SaveLoadMenuOverlay(Load) with ConfirmLoad = true
    loadGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(pause.GetSaveLoadOverlay().IsOpen());
    EXPECT_EQ(pause.GetSaveLoadOverlay().Mode, Sandbox::UI::SaveLoadMode::Load);
    EXPECT_TRUE(pause.GetSaveLoadOverlay().ConfirmLoad);
    EXPECT_EQ(runPause->GetOverlayStack().Top(), &pause.GetSaveLoadOverlay());

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);
    EXPECT_FALSE(pause.GetSaveLoadOverlay().IsOpen());
    EXPECT_EQ(runPause->GetOverlayStack().Top(), &pause);

    // Settings pushes SettingsMenuOverlay & Esc returns to PauseMenuOverlay
    settingsGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(pause.GetSettingsOverlay().IsOpen());
    EXPECT_EQ(runPause->GetOverlayStack().Top(), &pause.GetSettingsOverlay());

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    runScene->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);
    EXPECT_FALSE(pause.GetSettingsOverlay().IsOpen());
    EXPECT_EQ(runPause->GetOverlayStack().Top(), &pause);

    // 2. SanctuaryHub PauseMenuOverlay: 6 buttons (no Return to Sanctuary) + Save Game opens Save browser
    runScene->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Sandbox::UI::SimulationPauseStack::Reset();
    auto hub = AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    Engine::SceneManager::LoadScene(hub);
    hub->OnRuntimeStart();

    Sandbox::PauseControllerComponent* hubPause = nullptr;
    TitleOverlayComponent* titleStation = nullptr;
    for (const auto& go : hub->GetGameObjects()) {
        if (!go) continue;
        if (!hubPause) hubPause = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (auto* st = go->GetComponent<TitleOverlayComponent>(); st && st->Kind == SanctuaryStationKind::TitleOverlay) {
            titleStation = st;
        }
    }
    ASSERT_NE(hubPause, nullptr);
    ASSERT_NE(titleStation, nullptr);
    titleStation->DismissTitle();

    ASSERT_TRUE(hubPause->OpenPause());
    auto& hubPauseOverlay = hubPause->GetPauseOverlay();
    EXPECT_EQ(hubPauseOverlay.GetContextSubtitleLabel(*hub)->text, "Sanctuary Hub | Slot 1");
    EXPECT_EQ(hubPauseOverlay.GetReturnSanctuaryButton(*hub), nullptr);

    hubPauseOverlay.GetSaveButton(*hub)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(hubPauseOverlay.GetSaveLoadOverlay().IsOpen());
    EXPECT_EQ(hubPauseOverlay.GetSaveLoadOverlay().Mode, Sandbox::UI::SaveLoadMode::Save);
    EXPECT_EQ(hubPause->GetOverlayStack().Top(), &hubPauseOverlay.GetSaveLoadOverlay());

    hub->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, PauseMenuOverlayReturnSanctuaryMainMenuAndExitModals) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
    Engine::MusicDirector::SetMasterMusicVolume(1.0f);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_pau02_modals_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.ResetRunTelemetry();

    // 1. Return to Sanctuary (3-button modal: Save & Return / Abandon Run / Cancel)
    {
        auto runScene = AlphaRunScene::Create(123ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(runScene);
        Engine::SceneManager::Shutdown();
        Engine::SceneManager::LoadScene(runScene);
        runScene->OnRuntimeStart();

        Sandbox::PauseControllerComponent* pauseCtrl = nullptr;
        for (const auto& go : runScene->GetGameObjects()) {
            if (go && !pauseCtrl) pauseCtrl = go->GetComponent<Sandbox::PauseControllerComponent>();
        }
        ASSERT_NE(pauseCtrl, nullptr);
        ASSERT_TRUE(pauseCtrl->OpenPause());
        auto& pause = pauseCtrl->GetPauseOverlay();

        pause.GetReturnSanctuaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
        auto& modal = pause.GetConfirmModal();
        ASSERT_TRUE(modal.IsOpen());
        EXPECT_EQ(modal.PrimaryLabel, "Save & Return");
        EXPECT_EQ(modal.SecondaryLabel, "Abandon Run");
        EXPECT_EQ(modal.TertiaryLabel, "Cancel");
        EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
                  modal.GetTertiaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>());

        // Click "Save & Return" -> saves active run snapshot & returns to SanctuaryHub cleanly
        modal.GetPrimaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_TRUE(Engine::SaveManager::ReadSlotMetadata(0).HasActiveRun);
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
        for (int i = 0; i < 64; ++i) {
            Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
        }
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");
    }

    // 2. Abandon Run clears HasActiveRun & transitions to SanctuaryHub; then Return to Main Menu transitions to StartMenu
    {
        auto runScene = AlphaRunScene::Create(456ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(runScene);
        Engine::SceneManager::Shutdown();
        Engine::SceneManager::LoadScene(runScene);
        runScene->OnRuntimeStart();

        Sandbox::PauseControllerComponent* pauseCtrl = nullptr;
        for (const auto& go : runScene->GetGameObjects()) {
            if (go && !pauseCtrl) pauseCtrl = go->GetComponent<Sandbox::PauseControllerComponent>();
        }
        ASSERT_NE(pauseCtrl, nullptr);
        ASSERT_TRUE(pauseCtrl->OpenPause());
        auto& pause = pauseCtrl->GetPauseOverlay();

        pause.GetReturnSanctuaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
        pause.GetConfirmModal().GetSecondaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_FALSE(Engine::SaveManager::ReadSlotMetadata(0).HasActiveRun);
        for (int i = 0; i < 64; ++i) {
            Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
        }
        auto hub = Engine::SceneManager::GetActiveScene();
        ASSERT_EQ(hub->GetName(), "SanctuaryHub");

        // Dismiss hub TitleOverlay -> open Pause -> Return to Main Menu -> Save & Exit -> transitions to StartMenu
        Sandbox::PauseControllerComponent* hubPause = nullptr;
        for (const auto& go : hub->GetGameObjects()) {
            if (!go) continue;
            if (!hubPause) hubPause = go->GetComponent<Sandbox::PauseControllerComponent>();
            if (auto* st = go->GetComponent<TitleOverlayComponent>(); st && st->Kind == SanctuaryStationKind::TitleOverlay) {
                st->DismissTitle();
            }
        }
        ASSERT_NE(hubPause, nullptr);
        ASSERT_TRUE(hubPause->OpenPause());
        hubPause->GetPauseOverlay().GetReturnMainMenuButton(*hub)->GetComponent<Engine::UIButtonComponent>()->Click();
        ASSERT_TRUE(hubPause->GetPauseOverlay().GetConfirmModal().IsOpen());
        hubPause->GetPauseOverlay().GetConfirmModal().GetPrimaryButton(*hub)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        for (int i = 0; i < 64; ++i) {
            Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
        }
        ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "StartMenu");
    }

    // 3. Exit to Desktop modal flushes UserSettings + save and invokes OnQuitRequested
    {
        auto hub = AlphaRunScene::CreateSanctuaryHubScene();
        Engine::SceneManager::Shutdown();
        Engine::SceneManager::LoadScene(hub);
        hub->OnRuntimeStart();

        Sandbox::PauseControllerComponent* hubPause = nullptr;
        for (const auto& go : hub->GetGameObjects()) {
            if (!go) continue;
            if (!hubPause) hubPause = go->GetComponent<Sandbox::PauseControllerComponent>();
            if (auto* st = go->GetComponent<TitleOverlayComponent>(); st && st->Kind == SanctuaryStationKind::TitleOverlay) {
                st->DismissTitle();
            }
        }
        ASSERT_NE(hubPause, nullptr);
        bool quitInvoked = false;
        hubPause->OnQuitRequested = [&]() { quitInvoked = true; };
        ASSERT_TRUE(hubPause->OpenPause());

        Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Gamepad);
        hubPause->GetPauseOverlay().GetExitButton(*hub)->GetComponent<Engine::UIButtonComponent>()->Click();
        ASSERT_TRUE(hubPause->GetPauseOverlay().GetConfirmModal().IsOpen());
        hubPause->GetPauseOverlay().GetConfirmModal().GetPrimaryButton(*hub)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_TRUE(quitInvoked);
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());

        Engine::UserSettingsData persisted;
        ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(persisted));
        EXPECT_EQ(persisted.ControlScheme, Engine::ControlSchemePreference::Gamepad);
    }

    Engine::SceneManager::Shutdown();
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, PauseMenuResumeNeverLeaksSwingOrDodgeViaMouseKeyboardOrGamepad) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    auto runScene = AlphaRunScene::Create(777ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();

    Sandbox::PauseControllerComponent* pauseCtrl = nullptr;
    Engine::GameObject* player = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (!pauseCtrl) pauseCtrl = go->GetComponent<Sandbox::PauseControllerComponent>();
        if (go->GetName() == "Player") player = go.get();
    }
    ASSERT_NE(pauseCtrl, nullptr);
    ASSERT_NE(player, nullptr);
    auto* pc = player->GetComponent<PlayerController>();
    auto* wc = player->GetComponent<WeaponController>();
    ASSERT_NE(pc, nullptr);
    ASSERT_NE(wc, nullptr);

    Engine::Time::SetMockDeltaTime(1.0f / 60.0f);
    auto stepRealFrame = [&]() {
        Engine::Time::Update();
        runScene->UpdateRuntime(Engine::Time::GetDeltaTime());
    };

    stepRealFrame();

    // Case 1: Resume via Space (Submit + Dodge) -> zero dodge triggered on resume
    ASSERT_TRUE(pauseCtrl->OpenPause());
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_SPACE, true);
    stepRealFrame();
    EXPECT_FALSE(pauseCtrl->IsPaused());
    // Step live unpaused simulation while Space is still held -> must never fire a dodge
    Engine::Input::BeginFrame();
    stepRealFrame();
    EXPECT_FALSE(pc->IsDodging());
    EXPECT_EQ(wc->GetSwingPhase(), WeaponController::SwingPhase::Idle);

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_SPACE, false);
    stepRealFrame();

    // Case 2: Resume via Gamepad South (A: Submit + Dodge) -> zero dodge triggered on resume
    ASSERT_TRUE(pauseCtrl->OpenPause());
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, true);
    stepRealFrame();
    EXPECT_FALSE(pauseCtrl->IsPaused());
    Engine::Input::BeginFrame();
    stepRealFrame();
    EXPECT_FALSE(pc->IsDodging());
    EXPECT_EQ(wc->GetSwingPhase(), WeaponController::SwingPhase::Idle);

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, false);
    Engine::Input::SetGamepadConnectedForTesting(false);
    stepRealFrame();

    // Case 3: Resume via Mouse LMB press+release click on Btn_PauseResume -> zero Attack swing triggered
    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 1920.0f, 1080.0f });
    ASSERT_TRUE(pauseCtrl->OpenPause());
    auto* resumeBtnGo = pauseCtrl->GetPauseOverlay().GetResumeButton(*runScene);
    ASSERT_NE(resumeBtnGo, nullptr);
    auto* resumePanel = resumeBtnGo->GetComponent<Engine::UIPanel>();
    ASSERT_NE(resumePanel, nullptr);
    glm::vec2 bl{ 0.0f }, sz{ 0.0f };
    Engine::UICanvas::ResolveScreenRect(resumePanel->rectTransform, 1920u, 1080u, bl, sz);
    const glm::vec2 centerScreenPx{ bl.x + sz.x * 0.5f, 1080.0f - (bl.y + sz.y * 0.5f) };

    Engine::Input::BeginFrame();
    Engine::Input::SetMousePositionForTesting(centerScreenPx);
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, true);
    stepRealFrame();
    EXPECT_TRUE(pauseCtrl->IsPaused());

    Engine::Input::BeginFrame();
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, false);
    stepRealFrame();
    EXPECT_FALSE(pauseCtrl->IsPaused());

    // Simulate next frame -> zero melee swing leaked
    Engine::Input::BeginFrame();
    stepRealFrame();
    EXPECT_EQ(wc->GetSwingPhase(), WeaponController::SwingPhase::Idle);
    EXPECT_FALSE(pc->IsDodging());

    runScene->OnRuntimeStop();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, AutosaveMilestonesPersistAndPulseToastOnStationsDraftWaveAndSanctuaryReturn) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_sav07_autosave_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.ResetRunTelemetry();
    (void)session.ConsumeReturningToSanctuaryFlag();

    auto findToastText = [](const Engine::Scene& scene) -> std::string {
        for (const auto& go : scene.GetGameObjects()) {
            if (go && go->GetName() == "ToastNotificationBanner" && !go->IsPendingDestroy()) {
                if (auto* lbl = go->GetComponent<Engine::UILabel>()) {
                    return lbl->text;
                }
            }
        }
        return {};
    };

    // 1. SanctuaryHub Weapon Rack & Rune Pedestal swaps autosave immediately & pulse "Saving..."
    auto hub = AlphaRunScene::CreateSanctuaryHubScene();
    ASSERT_NE(hub, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(hub);
    hub->OnRuntimeStart();

    SanctuaryStationComponent* weaponRack = nullptr;
    SanctuaryStationComponent* runePedestal = nullptr;
    for (const auto& go : hub->GetGameObjects()) {
        if (!go) continue;
        if (auto* st = go->GetComponent<SanctuaryStationComponent>()) {
            if (st->Kind == SanctuaryStationKind::WeaponRack) weaponRack = st;
            if (st->Kind == SanctuaryStationKind::RunePedestal) runePedestal = st;
            if (st->Kind == SanctuaryStationKind::TitleOverlay) st->DismissTitle();
        }
    }
    ASSERT_NE(weaponRack, nullptr);
    ASSERT_NE(runePedestal, nullptr);

    ASSERT_TRUE(weaponRack->Interact());
    EXPECT_EQ(findToastText(*hub), "Saving...");
    Engine::PlayerProfileData loadedHub;
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, loadedHub));
    EXPECT_EQ(loadedHub.SelectedWeaponId, "weapon_halberd_t1");

    ASSERT_TRUE(runePedestal->Interact());
    EXPECT_EQ(findToastText(*hub), "Saving...");
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, loadedHub));
    EXPECT_EQ(loadedHub.SelectedRuneId, "rune_chronos");

    // 2. BranchDraft selection & WaveDirector phase transition autosave in AlphaRunScene
    hub->OnRuntimeStop();
    auto runScene = AlphaRunScene::Create(2026ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();
    runScene->UpdateRuntime(1.0f / 60.0f);

    RunProgressionComponent* prog = nullptr;
    WaveDirectorComponent* waveDir = nullptr;
    AlphaHUDController* hud = nullptr;
    Engine::GameObject* player = runScene->FindFirstGameObjectWithTag(Engine::EntityTag::Player);
    ASSERT_NE(player, nullptr);
    prog = player->GetComponent<RunProgressionComponent>();
    for (const auto& go : runScene->GetGameObjects()) {
        if (!go) continue;
        if (!waveDir) waveDir = go->GetComponent<WaveDirectorComponent>();
        if (!hud) hud = go->GetComponent<AlphaHUDController>();
    }
    ASSERT_NE(prog, nullptr);
    ASSERT_NE(waveDir, nullptr);
    ASSERT_NE(hud, nullptr);

    player->GetComponent<PlayerStatsComponent>()->AddXP(1000);
    runScene->UpdateRuntime(1.0f / 60.0f);
    ASSERT_TRUE(prog->IsDraftOpen());
    ASSERT_TRUE(prog->SelectCard(0));
    EXPECT_EQ(findToastText(*runScene), "Saving...");
    Engine::PlayerProfileData loadedRun;
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, loadedRun));
    EXPECT_TRUE(loadedRun.ActiveRun.HasActiveRun);
    EXPECT_FALSE(loadedRun.ActiveRun.AcquiredBranchIds.empty());

    // Advance phase Dusk -> DeepNight: triggers phase autosave & "Saving..." pulse
    waveDir->AdvanceClockForTest(85.0f);
    EXPECT_EQ(waveDir->GetCurrentPhase(), NightPhase::DeepNight);
    EXPECT_EQ(findToastText(*runScene), "Saving...");
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, loadedRun));
    EXPECT_EQ(loadedRun.ActiveRun.WaveIndex, static_cast<uint32_t>(NightPhase::DeepNight));

    // Restoring clock does NOT spawn a toast banner on an isolated scene
    {
        Engine::Scene restoreScene("RestoreClockNoToastScene");
        auto* restoreGo = restoreScene.CreateGameObject("WaveDirector");
        auto* restoreDir = restoreGo->AddComponent<WaveDirectorComponent>();
        restoreDir->RestoreClockState(85.0f, static_cast<uint32_t>(NightPhase::DeepNight));
        EXPECT_EQ(findToastText(restoreScene), "");
    }

    // 3. Returning to SanctuaryHub after run completion pulses "Saving..." on Sanctuary entry cleanly
    session.BankRunSummary(85.0f, 12u, 2u, 55ULL, false);
    hud->TriggerReturnToSanctuary();
    for (int i = 0; i < 64; ++i) {
        Engine::SceneManager::UpdateTransition(1.0f / 60.0f);
    }
    auto returnedHub = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(returnedHub, nullptr);
    EXPECT_EQ(returnedHub->GetName(), "SanctuaryHub");
    EXPECT_EQ(findToastText(*returnedHub), "Saving...");
    ASSERT_TRUE(Engine::SaveManager::LoadProfile(0, loadedHub));
    EXPECT_FALSE(loadedHub.ActiveRun.HasActiveRun);
    EXPECT_EQ(loadedHub.BankedAshes, 55ULL);

    Engine::SceneManager::Shutdown();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, CleanExitAndPieQuitHandlerResetPauseAudioAndSpareEditorProcess) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
    Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
    Engine::MusicDirector::SetMasterMusicVolume(1.0f);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    RunTransitionService::ClearQuitHandler();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_sav07_exit_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto& session = RunSessionManager::Get();
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.ResetRunTelemetry();

    // Register a PIE-style quit handler (simulating EditorLayer stopping Play Mode without closing Editor)
    int pieStopCount = 0;
    RunTransitionService::RegisterQuitHandler([&]() { ++pieStopCount; });

    auto runScene = AlphaRunScene::Create(808ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();

    Sandbox::PauseControllerComponent* pauseCtrl = nullptr;
    for (const auto& go : runScene->GetGameObjects()) {
        if (go && !pauseCtrl) pauseCtrl = go->GetComponent<Sandbox::PauseControllerComponent>();
    }
    ASSERT_NE(pauseCtrl, nullptr);
    ASSERT_TRUE(pauseCtrl->OpenPause());
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));

    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::KeyboardOnly);
    pauseCtrl->GetPauseOverlay().GetExitButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    ASSERT_TRUE(pauseCtrl->GetPauseOverlay().GetConfirmModal().IsOpen());
    pauseCtrl->GetPauseOverlay().GetConfirmModal().GetPrimaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();

    EXPECT_EQ(pieStopCount, 1);
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 1.0f, 1e-4f);

    Engine::UserSettingsData persistedSettings;
    ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(persistedSettings));
    EXPECT_EQ(persistedSettings.ControlScheme, Engine::ControlSchemePreference::KeyboardOnly);
    EXPECT_TRUE(Engine::SaveManager::ReadSlotMetadata(0).HasActiveRun);

    // Also verify StartMenuScene Exit routes through RunTransitionService::RequestQuit()
    auto menuScene = Sandbox::StartMenuScene::Create();
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(menuScene);
    menuScene->OnRuntimeStart();
    menuScene->UpdateRuntime(1.0f / 60.0f);
    Sandbox::StartMenuControllerComponent* menuCtrl = nullptr;
    for (const auto& go : menuScene->GetGameObjects()) {
        if (go && go->GetName() == "StartMenuHost") {
            menuCtrl = go->GetComponent<Sandbox::StartMenuControllerComponent>();
            break;
        }
    }
    ASSERT_NE(menuCtrl, nullptr);
    auto* quitBtnGo = menuCtrl->GetTitleOverlay().GetQuitButton(*menuScene);
    ASSERT_NE(quitBtnGo, nullptr);
    quitBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_EQ(pieStopCount, 2);

    RunTransitionService::ClearQuitHandler();
    Engine::SceneManager::Shutdown();
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, StartMenuDioramaDriftVersionBadgeAndLiveDeviceFooter) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::KeyboardMouse);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    if (!Engine::GameplayData::IsInitialized()) {
        Engine::GameplayData::Init("Sandbox/assets/data");
    }

    std::error_code ec;
    const auto tempDir = std::filesystem::temp_directory_path() / "gameengine_mnu03_diorama_test";
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);
    Engine::SaveManager::SetSaveDirectoryOverride(tempDir);

    auto menuScene = Sandbox::StartMenuScene::Create();
    ASSERT_NE(menuScene, nullptr);
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(menuScene);
    menuScene->OnRuntimeStart();
    menuScene->UpdateRuntime(1.0f / 60.0f);

    auto findByName = [&](std::string_view name) -> Engine::GameObject* {
        for (const auto& go : menuScene->GetGameObjects()) {
            if (go && go->GetName() == name) {
                return go.get();
            }
        }
        return nullptr;
    };

    // 1. Version badge exists in bottom-right safe area with portrait override enabled
    auto* badgeGo = findByName("MenuVersionBadge");
    ASSERT_NE(badgeGo, nullptr);
    auto* badgeLbl = badgeGo->GetComponent<Engine::UILabel>();
    ASSERT_NE(badgeLbl, nullptr);
    EXPECT_EQ(badgeLbl->text, "v0.1 Alpha");
    EXPECT_EQ(badgeLbl->rectTransform.Anchor, Engine::UIAnchor::BottomRight);
    EXPECT_EQ(badgeLbl->rectTransform.PortraitAnchorOverride, Engine::UIAnchor::BottomRight);
    EXPECT_TRUE(badgeLbl->rectTransform.UsePortraitOverride);

    // 2. Sinusoidal diorama camera drift advances MenuCamera & active scene camera smoothly
    auto* menuCamGo = findByName("MenuCamera");
    ASSERT_NE(menuCamGo, nullptr);
    auto* menuCamComp = menuCamGo->GetComponent<Engine::CameraComponent>();
    ASSERT_NE(menuCamComp, nullptr);
    const float initialYaw = menuCamComp->Yaw;
    const glm::vec3 initialFocal = menuCamGo->GetTransform()->position;

    for (int i = 0; i < 6; ++i) {
        menuScene->UpdateRuntime(0.25f);
    }
    EXPECT_GT(std::abs(menuCamComp->Yaw - initialYaw), 0.10f);
    EXPECT_NEAR(menuScene->GetCamera().GetYawDegrees(), menuCamComp->Yaw, 1e-3f);
    EXPECT_GT(glm::length(glm::vec2(menuCamGo->GetTransform()->position.x - initialFocal.x,
                                    menuCamGo->GetTransform()->position.z - initialFocal.z)),
              0.02f);

    // 3. Bottom-bar Control Prompt Footer tracks ActiveDeviceMode live (including Auto mouse-idle fallback)
    Sandbox::StartMenuControllerComponent* menuCtrl = nullptr;
    for (const auto& go : menuScene->GetGameObjects()) {
        if (go && go->GetName() == "StartMenuHost") {
            menuCtrl = go->GetComponent<Sandbox::StartMenuControllerComponent>();
            break;
        }
    }
    ASSERT_NE(menuCtrl, nullptr);
    auto* footerLbl = menuCtrl->GetTitleOverlay().GetControlPromptFooterLabel(*menuScene);
    ASSERT_NE(footerLbl, nullptr);
    EXPECT_EQ(footerLbl->rectTransform.Anchor, Engine::UIAnchor::BottomCenter);
    EXPECT_TRUE(footerLbl->rectTransform.UsePortraitOverride);
    EXPECT_EQ(footerLbl->text, "Click Select | Esc Back");

    // Keyboard-only idle > 1.25s in Auto mode switches footer to KeyboardOnly hints
    for (int i = 0; i < 4; ++i) {
        Engine::Input::BeginFrame();
        Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_S, (i % 2 == 0));
        menuScene->UpdateRuntime(0.45f);
    }
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_S, false);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardOnly);
    EXPECT_EQ(footerLbl->text, "W/S or Arrows Navigate | Enter Select | Esc Back");

    // Gamepad mode switches footer to controller hints
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::Gamepad);
    menuScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(footerLbl->text, "D-Pad / LS Navigate | [A] Select | [B] Back");

    // Switching back to KeyboardMouse restores mouse prompts
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::KeyboardMouse);
    menuScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(footerLbl->text, "Click Select | Esc Back");

    Engine::SceneManager::Shutdown();
    Engine::Input::SetGamepadConnectedForTesting(false);
    Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::KeyboardMouse);
    Engine::Input::SetGameplayInputBlocked(false);
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Sandbox::UI::SimulationPauseStack::Reset();
    Engine::SaveManager::ClearSaveDirectoryOverride();
    std::filesystem::remove_all(tempDir, ec);
    Engine::Time::Reset();
}

TEST(PlayerAndHUDTests, UIFoleyPlaysPriority255OnFocusConfirmCancelAndBlocked) {
    Engine::Time::Reset();
    Engine::Input::Init();
    Sandbox::ClearAudioCueCache();
    Sandbox::ResetUIFoleyMetricsForTesting();
    Engine::AudioManager::Init(4); // Small 4-voice pool to verify priority-255 stealing
    Sandbox::RegisterUIButtonSounds();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();

    Engine::Scene scene("UIFoleyTest");
    auto* go1 = scene.CreateGameObject("FoleyBtn1");
    auto* btn1 = go1->AddComponent<Engine::UIButtonComponent>();
    auto* go2 = scene.CreateGameObject("FoleyBtn2");
    auto* btn2 = go2->AddComponent<Engine::UIButtonComponent>();
    auto* goDisabled = scene.CreateGameObject("FoleyBtnDisabled");
    auto* btnDisabled = goDisabled->AddComponent<Engine::UIButtonComponent>();
    btnDisabled->Interactable = false;

    Sandbox::UI::WidgetBuilder::WireVerticalFocus({ go1, go2 }, true);

    // Initial focus assignment does not fire focus shift foley; navigating to a distinct button does
    Engine::UIButtonComponent::SetFocusedButton(btn1);
    EXPECT_EQ(Sandbox::GetUIFoleyPlayCountForTesting(), 0u);

    Engine::Input::BeginFrame();
    EXPECT_TRUE(Engine::UIButtonComponent::NavigateFocus(Engine::UIFocusDirection::Down, scene));
    EXPECT_EQ(Sandbox::GetUIFoleyPlayCountForTesting(), 1u);
    EXPECT_EQ(Sandbox::GetLastUIFoleyCueForTesting(), Sandbox::UIFoleyCue::FocusChanged);
    EXPECT_GE(Engine::AudioManager::GetActiveVoiceCount(), 1u);

    // Confirm click on interactable button
    btn2->Click();
    EXPECT_EQ(Sandbox::GetUIFoleyPlayCountForTesting(), 2u);
    EXPECT_EQ(Sandbox::GetLastUIFoleyCueForTesting(), Sandbox::UIFoleyCue::Confirm);

    // Clicking disabled button emits Blocked cue
    btnDisabled->Click();
    EXPECT_EQ(Sandbox::GetUIFoleyPlayCountForTesting(), 3u);
    EXPECT_EQ(Sandbox::GetLastUIFoleyCueForTesting(), Sandbox::UIFoleyCue::Blocked);

    // MenuOverlayStack Esc / UICancel triggers Cancel on cancellable overlay and Blocked on root overlay
    Sandbox::UI::MenuOverlayStack stack;
    Sandbox::UI::TitleMenuOverlay titleRoot;
    Sandbox::UI::SettingsMenuOverlay settingsChild;
    ASSERT_TRUE(stack.Push(&titleRoot, scene, false));
    ASSERT_TRUE(stack.Push(&settingsChild, scene, true));

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(stack.Update(scene));
    EXPECT_EQ(Sandbox::GetLastUIFoleyCueForTesting(), Sandbox::UIFoleyCue::Cancel);

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_FALSE(stack.Update(scene));
    EXPECT_EQ(Sandbox::GetLastUIFoleyCueForTesting(), Sandbox::UIFoleyCue::Blocked);

    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    stack.Clear(&scene);

    // Priority 255 verification: saturate 4 voices with low-priority looping SFX, then play a UI cue
    Engine::AudioManager::StopBus(Engine::AudioBus::UI);
    std::vector<uint8_t> dummyWav(44u + 1024u * 2u, 0u);
    auto writeU16 = [&](size_t off, uint16_t v) {
        dummyWav[off + 0] = static_cast<uint8_t>(v & 0xFFu);
        dummyWav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    };
    auto writeU32 = [&](size_t off, uint32_t v) {
        dummyWav[off + 0] = static_cast<uint8_t>(v & 0xFFu);
        dummyWav[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        dummyWav[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
        dummyWav[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    };
    std::memcpy(dummyWav.data() + 0, "RIFF", 4);
    writeU32(4, 36u + 2048u);
    std::memcpy(dummyWav.data() + 8, "WAVE", 4);
    std::memcpy(dummyWav.data() + 12, "fmt ", 4);
    writeU32(16, 16u);
    writeU16(20, 1u);
    writeU16(22, 1u);
    writeU32(24, 44100u);
    writeU32(28, 88200u);
    writeU16(32, 2u);
    writeU16(34, 16u);
    std::memcpy(dummyWav.data() + 36, "data", 4);
    writeU32(40, 2048u);
    auto lowClip = Engine::AudioClip::CreateFromMemory(dummyWav, "low_prio_filler.wav");
    ASSERT_NE(lowClip, nullptr);

    Engine::SoundPlayParams fillerParams;
    fillerParams.Bus = Engine::AudioBus::SFX;
    fillerParams.Loop = true;
    fillerParams.Priority = 10;
    std::vector<Engine::VoiceHandle> fillerHandles;
    for (int i = 0; i < 4; ++i) {
        fillerHandles.push_back(Engine::AudioManager::PlayOneShot(lowClip, fillerParams));
    }
    ASSERT_EQ(Engine::AudioManager::GetActiveVoiceCount(), 4u);

    Sandbox::PlayUICue(Sandbox::UIFoleyCue::Confirm);
    EXPECT_EQ(Engine::AudioManager::GetActiveVoiceCount(), 4u);
    int aliveFillers = 0;
    for (auto h : fillerHandles) {
        if (Engine::AudioManager::IsVoicePlaying(h)) {
            ++aliveFillers;
        }
    }
    EXPECT_EQ(aliveFillers, 3);

    Engine::AudioManager::Shutdown();
    Sandbox::ClearAudioCueCache();
    Sandbox::ResetUIFoleyMetricsForTesting();
    Engine::UIButtonComponent::ClearFocus();
    Engine::UIButtonComponent::ResetNavigationStateForTesting();
    Engine::Time::Reset();
}

} // namespace
