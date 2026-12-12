#include <gtest/gtest.h>

#include "Engine/Audio/AudioManager.h"
#include "Engine/Audio/MusicDirector.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Core/Time.h"
#include "Engine/Data/GameplayData.h"
#include "Engine/Data/SaveManager.h"
#include "Engine/Scene/ECS/EntityTag.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/UI/Widgets/UIButtonComponent.h"
#include "Engine/UI/Widgets/UILabel.h"
#include "Engine/UI/Widgets/UIRadialWheelComponent.h"
#include "Scene/AlphaRunScene.h"
#include "Scene/StartMenuScene.h"
#include "Scripts/Combat/HealthComponent.h"
#include "Scripts/Deployables/DeployableStructureComponent.h"
#include "Scripts/Deployables/StructurePlacerComponent.h"
#include "Scripts/Enemies/WaveDirectorComponent.h"
#include "Scripts/Player/PlayerStatsComponent.h"
#include "Scripts/Progression/RunProgressionComponent.h"
#include "Scripts/Progression/RunSessionManager.h"
#include "Scripts/Progression/RunTransitionService.h"
#include "Scripts/Runes/RuneCasterComponent.h"
#include "Scripts/Sanctuary/SanctuaryStationComponent.h"
#include "Scripts/UI/AlphaHUDController.h"
#include "Scripts/UI/Overlays/ConfirmModalOverlay.h"
#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/PauseMenuOverlay.h"
#include "Scripts/UI/Overlays/SaveLoadMenuOverlay.h"
#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"
#include "Scripts/UI/Overlays/SimulationPauseStack.h"
#include "Scripts/UI/Overlays/TitleMenuOverlay.h"
#include "Scripts/UI/PauseControllerComponent.h"
#include "Scripts/Utils/SceneContext.h"
#include "Scripts/Weapons/WeaponController.h"
#include "Scripts/World/TorchComponent.h"

#include <SDL3/SDL.h>

#include <cmath>
#include <filesystem>

namespace {

using namespace Sandbox;

struct ScopedLifecycleTestEnv {
    std::filesystem::path TempDir;
    bool PrevAutoPauseAllowed = false;

    explicit ScopedLifecycleTestEnv(const char* dirName)
        : TempDir(std::filesystem::temp_directory_path() / dirName),
          PrevAutoPauseAllowed(PauseControllerComponent::IsAutoPauseOnFocusLossAllowed()) {
        std::error_code ec;
        std::filesystem::remove_all(TempDir, ec);
        std::filesystem::create_directories(TempDir, ec);

        Engine::Time::Reset();
        Engine::Input::Init();
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::SetPauseOnFocusLossEnabled(true);
        Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(1.0f);
        Engine::UIButtonComponent::ClearFocus();
        Engine::UIButtonComponent::ResetNavigationStateForTesting();
        Sandbox::UI::SimulationPauseStack::Reset();
        RunTransitionService::ClearQuitHandler();
        Engine::SaveManager::SetSaveDirectoryOverride(TempDir);

        if (!Engine::GameplayData::IsInitialized()) {
            Engine::GameplayData::Init("Sandbox/assets/data");
        }

        auto& session = RunSessionManager::Get();
        session.SlotIndex = 0;
        session.Profile = Engine::PlayerProfileData{};
        session.SelectedWeaponId = "weapon_maul_t1";
        session.SelectedRuneId = "rune_ignite";
        session.NextRunSeed = 42ULL;
        session.ActiveRunSeed = 42ULL;
        session.ResetRunTelemetry();
    }

    ~ScopedLifecycleTestEnv() {
        PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(PrevAutoPauseAllowed);
        Engine::SceneManager::Shutdown();
        Sandbox::UI::SimulationPauseStack::Reset();
        Engine::Input::SetGameplayInputBlocked(false);
        Engine::Input::SetPauseOnFocusLossEnabled(true);
        Engine::Input::SetControlSchemePreference(Engine::ControlSchemePreference::Auto);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::SFX);
        Engine::AudioManager::ResumeBus(Engine::AudioBus::Ambience);
        Engine::MusicDirector::SetMasterMusicVolume(1.0f);
        Engine::UIButtonComponent::ClearFocus();
        Engine::UIButtonComponent::ResetNavigationStateForTesting();
        RunTransitionService::ClearQuitHandler();
        Engine::SaveManager::ClearSaveDirectoryOverride();
        std::error_code ec;
        std::filesystem::remove_all(TempDir, ec);
        Engine::Time::Reset();
    }
};

template <typename TComponent>
TComponent* FindFirstComponent(Engine::Scene& scene) {
    for (const auto& go : scene.GetGameObjects()) {
        if (!go || go->IsPendingDestroy()) continue;
        if (auto* comp = go->GetComponent<TComponent>()) {
            return comp;
        }
    }
    return nullptr;
}

TEST(MenuAndSaveLifecycleTests, FocusLossAndMinimizeAutoPausePolicyAndSettings) {
    ScopedLifecycleTestEnv env("gameengine_pau03_focus_loss");

    auto runScene = AlphaRunScene::Create(321ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    ASSERT_NE(runScene, nullptr);
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();
    runScene->UpdateRuntime(1.0f / 60.0f);

    auto* pauseCtrl = FindFirstComponent<PauseControllerComponent>(*runScene);
    ASSERT_NE(pauseCtrl, nullptr);
    ASSERT_FALSE(pauseCtrl->IsPaused());

    // 1. When focus-loss auto-pause policy is disabled (editor default), focus loss does NOT pause
    PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(false);
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    EXPECT_TRUE(Engine::Input::WasWindowFocusLostThisFrame());
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(pauseCtrl->IsPaused());

    // BeginFrame clears edge trigger
    Engine::Input::BeginFrame();
    EXPECT_FALSE(Engine::Input::WasWindowFocusLostThisFrame());

    // 2. When non-editor runtime policy + PauseOnFocusLoss user setting are ON, focus loss pauses gameplay
    PauseControllerComponent::SetAutoPauseOnFocusLossAllowed(true);
    Engine::Input::SetPauseOnFocusLossEnabled(true);
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_TRUE(pauseCtrl->IsPaused());
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_NEAR(Engine::Time::GetTimeScale(), 0.0f, 1e-5f);
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));

    // 3. Toggle SettingsMenuOverlay's PauseOnFocusLoss OFF -> live updates, Cancel reverts, Apply persists
    auto* settingsBtnGo = pauseCtrl->GetPauseOverlay().GetSettingsButton(*runScene);
    ASSERT_NE(settingsBtnGo, nullptr);
    settingsBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    auto& settings = pauseCtrl->GetPauseOverlay().GetSettingsOverlay();
    ASSERT_TRUE(settings.IsOpen());

    auto* focusToggleGo = settings.GetPauseOnFocusLossButton(*runScene);
    ASSERT_NE(focusToggleGo, nullptr);
    focusToggleGo->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(settings.GetWorkingSettings().PauseOnFocusLoss);
    EXPECT_FALSE(Engine::Input::IsPauseOnFocusLossEnabled());

    // Cancel reverts back to true
    settings.GetCancelButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_TRUE(Engine::Input::IsPauseOnFocusLossEnabled());

    // Open again, toggle OFF, Apply -> persists to user_settings.json
    settingsBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
    settings.GetPauseOnFocusLossButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    settings.GetApplyButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    EXPECT_FALSE(Engine::Input::IsPauseOnFocusLossEnabled());

    Engine::UserSettingsData persisted;
    ASSERT_TRUE(Engine::SaveManager::LoadUserSettings(persisted));
    EXPECT_FALSE(persisted.PauseOnFocusLoss);

    // Resume and verify focus loss no longer auto-pauses while PauseOnFocusLoss == false
    pauseCtrl->ClosePause();
    ASSERT_FALSE(pauseCtrl->IsPaused());
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(pauseCtrl->IsPaused());

    // 4. Re-enable setting, but verify blocking overlays/wheels/transitions suppress focus-loss pause
    Engine::Input::SetPauseOnFocusLossEnabled(true);
    auto* hud = FindFirstComponent<AlphaHUDController>(*runScene);
    auto* prog = FindFirstComponent<RunProgressionComponent>(*runScene);
    ASSERT_NE(hud, nullptr);
    ASSERT_NE(prog, nullptr);
    auto* wheel = hud->GetRadialWheel();
    ASSERT_NE(wheel, nullptr);

    wheel->Open();
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(pauseCtrl->IsPaused());
    wheel->Close();

    Engine::Input::BeginFrame();
    runScene->FindFirstGameObjectWithTag(Engine::EntityTag::Player)
        ->GetComponent<PlayerStatsComponent>()->AddXP(1000);
    runScene->UpdateRuntime(1.0f / 60.0f);
    ASSERT_TRUE(prog->IsDraftOpen());
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    runScene->UpdateRuntime(0.0f);
    EXPECT_FALSE(pauseCtrl->IsPaused());
    ASSERT_TRUE(prog->SelectCard(0));

    // StartMenuScene has no PauseControllerComponent, so focus loss does not spawn PauseMenuOverlay there
    auto startMenu = StartMenuScene::Create();
    Engine::SceneManager::Shutdown();
    Engine::SceneManager::LoadScene(startMenu);
    startMenu->OnRuntimeStart();
    startMenu->UpdateRuntime(1.0f / 60.0f);
    Engine::Input::BeginFrame();
    Engine::Input::NotifyWindowFocusLost();
    startMenu->UpdateRuntime(1.0f / 60.0f);
    EXPECT_EQ(FindFirstComponent<PauseControllerComponent>(*startMenu), nullptr);
    EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
}

TEST(MenuAndSaveLifecycleTests, SceneTransitionAndUnloadGuaranteeZeroStuckPauseOrInputBlock) {
    ScopedLifecycleTestEnv env("gameengine_pau03_transition_safety");

    // 1. ReturnToStartMenu while paused resets pause stack, overlay stack, time scale, input, & audio
    {
        auto runScene = AlphaRunScene::Create(404ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(runScene);
        Engine::SceneManager::LoadScene(runScene);
        runScene->OnRuntimeStart();
        runScene->UpdateRuntime(1.0f / 60.0f);

        auto* pauseCtrl = FindFirstComponent<PauseControllerComponent>(*runScene);
        ASSERT_NE(pauseCtrl, nullptr);
        ASSERT_TRUE(pauseCtrl->OpenPause());
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);
        EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
        EXPECT_NEAR(Engine::Time::GetTimeScale(), 0.0f, 1e-5f);

        // Even while external shared_ptr `runScene` stays alive, TransitionToScene swaps cleanly on blackout
        ASSERT_TRUE(RunTransitionService::ReturnToStartMenu(0.10f));
        Engine::SceneManager::UpdateRuntime(0.06f);

        EXPECT_TRUE(pauseCtrl->GetOverlayStack().IsEmpty());
        EXPECT_FALSE(pauseCtrl->IsPaused());
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
        EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
        EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));

        // Transitioning back into a new AlphaRun leaves gameplay input unblocked & unpaused
        ASSERT_TRUE(RunTransitionService::StartRunWithSeed(505ULL, 0.10f));
        Engine::SceneManager::UpdateRuntime(0.06f);
        Engine::SceneManager::UpdateRuntime(0.06f);

        ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "AlphaRun");
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
        EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    }

    // 2. Direct LoadScene replacement while paused must still clear previous stack & pause depth
    {
        auto pausedScene = AlphaRunScene::Create(606ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(pausedScene);
        Engine::SceneManager::LoadScene(pausedScene);
        pausedScene->OnRuntimeStart();
        pausedScene->UpdateRuntime(1.0f / 60.0f);

        auto* pauseCtrl = FindFirstComponent<PauseControllerComponent>(*pausedScene);
        ASSERT_NE(pauseCtrl, nullptr);
        ASSERT_TRUE(pauseCtrl->OpenPause());
        ASSERT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);

        auto hubScene = AlphaRunScene::CreateSanctuaryHubScene();
        Engine::SceneManager::LoadScene(hubScene);
        EXPECT_TRUE(pauseCtrl->GetOverlayStack().IsEmpty());
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
        EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    }

    // 3. Shutdown while paused resets pause depth and unblocks input
    {
        auto shutdownScene = AlphaRunScene::Create(707ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(shutdownScene);
        Engine::SceneManager::LoadScene(shutdownScene);
        shutdownScene->OnRuntimeStart();
        shutdownScene->UpdateRuntime(1.0f / 60.0f);

        auto* pauseCtrl = FindFirstComponent<PauseControllerComponent>(*shutdownScene);
        ASSERT_NE(pauseCtrl, nullptr);
        ASSERT_TRUE(pauseCtrl->OpenPause());
        ASSERT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 1);

        Engine::SceneManager::Shutdown();
        EXPECT_EQ(Sandbox::UI::SimulationPauseStack::GetDepth(), 0);
        EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
        EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    }
}

TEST(MenuAndSaveLifecycleTests, StartMenuButtonMatrixContinueRoutingOverwriteAndDelete) {
    ScopedLifecycleTestEnv env("gameengine_pau03_start_menu_matrix");

    auto openTitle = [](Engine::Scene& scene, Sandbox::UI::MenuOverlayStack& stack, Sandbox::UI::TitleMenuOverlay& title) {
        Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::KeyboardOnly);
        title.OwnerStack = &stack;
        ASSERT_TRUE(stack.Push(&title, scene, /*cancellable=*/false));
    };

    // 1. Fresh install (0 saves): Continue hidden, Load disabled, New Game focused
    {
        Engine::Scene scene("FreshStartMenu");
        Sandbox::UI::MenuOverlayStack stack;
        Sandbox::UI::TitleMenuOverlay title;
        openTitle(scene, stack, title);

        EXPECT_FALSE(RunSessionManager::Get().CanContinue());
        EXPECT_FALSE(title.GetContinueButton(scene)->IsActiveInHierarchy());
        EXPECT_FALSE(title.GetLoadGameButton(scene)->GetComponent<Engine::UIButtonComponent>()->Interactable);
        EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
                  title.GetNewGameButton(scene)->GetComponent<Engine::UIButtonComponent>());

        // New Game -> Select Slot 0 (empty -> starts immediately into SanctuaryHub)
        title.GetNewGameButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();
        ASSERT_TRUE(title.IsSaveLoadOpen());
        title.GetSaveLoadOverlay().GetSlotCardButton(scene, 0)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
        Engine::SceneManager::UpdateTransition(0.25f);
        Engine::SceneManager::UpdateTransition(0.25f);
        ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");

        stack.Clear(&scene);
    }

    // 2. With Hub save in Slot 0: Continue enabled with Sanctuary Hub subtitle & routes to Hub
    {
        Engine::Scene scene("HubContinueMenu");
        Sandbox::UI::MenuOverlayStack stack;
        Sandbox::UI::TitleMenuOverlay title;
        openTitle(scene, stack, title);

        EXPECT_TRUE(RunSessionManager::Get().CanContinue());
        EXPECT_TRUE(title.GetContinueButton(scene)->IsActiveInHierarchy());
        EXPECT_TRUE(title.GetLoadGameButton(scene)->GetComponent<Engine::UIButtonComponent>()->Interactable);
        EXPECT_NE(title.GetContinueSubtitleLabel(scene)->text.find("Sanctuary Hub"), std::string::npos);
        EXPECT_EQ(Engine::UIButtonComponent::GetFocusedButton(),
                  title.GetContinueButton(scene)->GetComponent<Engine::UIButtonComponent>());

        title.GetContinueButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_TRUE(Engine::SceneManager::IsTransitioning());
        Engine::SceneManager::UpdateTransition(0.25f);
        Engine::SceneManager::UpdateTransition(0.25f);
        ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");

        stack.Clear(&scene);
    }

    // 3. Save mid-run on Slot 0 -> Continue subtitle shows Active Run & routes directly into AlphaRunScene
    {
        Engine::PlayerProfileData p;
        p.BankedAshes = 120;
        p.ActiveRun.HasActiveRun = true;
        p.ActiveRun.RunSeed = 888ULL;
        p.ActiveRun.WaveIndex = 2u;
        p.ActiveRun.ElapsedSeconds = 125.0f;
        p.ActiveRun.PlayerHP = 80.0f;
        ASSERT_TRUE(Engine::SaveManager::SaveProfileAtomic(0, p));

        Engine::Scene scene("RunContinueMenu");
        Sandbox::UI::MenuOverlayStack stack;
        Sandbox::UI::TitleMenuOverlay title;
        openTitle(scene, stack, title);

        EXPECT_NE(title.GetContinueSubtitleLabel(scene)->text.find("Active Run"), std::string::npos);
        title.GetContinueButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();
        Engine::SceneManager::UpdateTransition(0.25f);
        Engine::SceneManager::UpdateTransition(0.25f);
        ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
        EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "AlphaRun");

        stack.Clear(&scene);
    }

    // 4. Occupied New Game triggers overwrite modal; Delete slot removes save & reverts Continue visibility
    {
        Engine::Scene scene("OverwriteDeleteMenu");
        Sandbox::UI::MenuOverlayStack stack;
        Sandbox::UI::TitleMenuOverlay title;
        openTitle(scene, stack, title);

        title.OpenNewGame();
        ASSERT_TRUE(title.IsSaveLoadOpen());
        auto& browser = title.GetSaveLoadOverlay();
        browser.GetSlotCardButton(scene, 0)->GetComponent<Engine::UIButtonComponent>()->Click();
        ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
        browser.GetConfirmModal().GetSecondaryButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click(); // Cancel overwrite
        EXPECT_TRUE(Engine::SaveManager::HasProfile(0));

        // Now delete Slot 0 via Delete button -> confirm
        auto* delBtnGo = browser.GetDeleteButton(scene, 0);
        ASSERT_NE(delBtnGo, nullptr);
        delBtnGo->GetComponent<Engine::UIButtonComponent>()->Click();
        ASSERT_TRUE(browser.GetConfirmModal().IsOpen());
        browser.GetConfirmModal().GetPrimaryButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();

        EXPECT_FALSE(Engine::SaveManager::HasProfile(0));
        EXPECT_FALSE(RunSessionManager::Get().CanContinue());

        browser.GetBackButton(scene)->GetComponent<Engine::UIButtonComponent>()->Click();
        EXPECT_FALSE(title.GetContinueButton(scene)->IsActiveInHierarchy());
        EXPECT_FALSE(title.GetLoadGameButton(scene)->GetComponent<Engine::UIButtonComponent>()->Interactable);

        stack.Clear(&scene);
    }
}

TEST(MenuAndSaveLifecycleTests, MidRunSnapshotCaptureSaveReloadAndRestoreParity) {
    ScopedLifecycleTestEnv env("gameengine_pau03_snapshot_parity");

    auto& session = RunSessionManager::Get();
    ASSERT_TRUE(session.StartNewGame(1, "ParitySlot"));

    {
        auto runScene = AlphaRunScene::Create(2026ULL);
        AlphaRunScene::BindRuntimeGameplayScripts(runScene);
        runScene->OnRuntimeStart();

        auto* player = SceneContext::GetPlayer(*runScene);
        ASSERT_NE(player, nullptr);
        player->GetTransform()->position = { -5.5f, 0.0f, 7.25f };

        auto* health = player->GetComponent<HealthComponent>();
        auto* stats = player->GetComponent<PlayerStatsComponent>();
        auto* torch = TorchComponent::FindOnEntityOrChildren(player);
        auto* weapon = player->GetComponent<WeaponController>();
        auto* rune = player->GetComponent<RuneCasterComponent>();
        auto* prog = player->GetComponent<RunProgressionComponent>();
        auto* placer = player->GetComponent<StructurePlacerComponent>();
        auto* director = FindFirstComponent<WaveDirectorComponent>(*runScene);
        ASSERT_NE(health, nullptr);
        ASSERT_NE(stats, nullptr);
        ASSERT_NE(torch, nullptr);
        ASSERT_NE(weapon, nullptr);
        ASSERT_NE(rune, nullptr);
        ASSERT_NE(prog, nullptr);
        ASSERT_NE(placer, nullptr);
        ASSERT_NE(director, nullptr);

        session.SelectedWeaponId = "weapon_sickle_t1";
        session.SelectedRuneId = "rune_shockwave";
        weapon->EquipWeapon(session.SelectedWeaponId);
        rune->EquipRune(session.SelectedRuneId);
        prog->RestoreProgress(3u, { "branch_thick_bark", "branch_cleaving_momentum" });
        director->AdvanceClockForTest(140.0f);

        health->MaxHP = 150.0f;
        health->CurrentHP = 63.5f;
        torch->Fuel = 48.0f;
        stats->Wood = 19;
        stats->XP = 55;
        stats->RunAshes = 112;
        session.EnemiesSlain = 31u;
        session.DominoKills = 7u;

        ASSERT_NE(placer->RestoreStructureAt(Engine::RadialWheelItem::SplinterBarricade, { -4.0f, 0.0f, 6.0f }, 92.0f), nullptr);
        ASSERT_NE(placer->RestoreStructureAt(Engine::RadialWheelItem::Thumper, { -7.0f, 0.0f, 8.0f }, 74.0f), nullptr);

        ASSERT_TRUE(session.SaveCurrentGame(runScene.get()));
        runScene->OnRuntimeStop();
        SceneContext::Invalidate(*runScene);
    }

    // Wipe runtime session & load through SlotLifecycle + RunTransitionService::ResumeActiveRun
    session.SlotIndex = 0;
    session.Profile = Engine::PlayerProfileData{};
    session.SelectedWeaponId = "weapon_maul_t1";
    session.SelectedRuneId = "rune_ignite";
    session.ResetRunTelemetry();

    ASSERT_TRUE(session.LoadSlotAndEnter(1, 0.08f));
    Engine::SceneManager::UpdateTransition(0.05f);
    Engine::SceneManager::UpdateTransition(0.05f);

    auto restoredScene = Engine::SceneManager::GetActiveScene();
    ASSERT_NE(restoredScene, nullptr);
    EXPECT_EQ(restoredScene->GetName(), "AlphaRun");
    EXPECT_EQ(session.ActiveRunSeed, 2026ULL);

    auto* player = SceneContext::GetPlayer(*restoredScene);
    ASSERT_NE(player, nullptr);
    EXPECT_NEAR(player->GetTransform()->position.x, -5.5f, 1e-3f);
    EXPECT_NEAR(player->GetTransform()->position.z, 7.25f, 1e-3f);
    EXPECT_NEAR(player->GetComponent<HealthComponent>()->CurrentHP, 63.5f, 1e-3f);
    EXPECT_NEAR(player->GetComponent<HealthComponent>()->MaxHP, 150.0f, 1e-3f);
    EXPECT_NEAR(TorchComponent::FindOnEntityOrChildren(player)->Fuel, 48.0f, 1e-3f);
    EXPECT_EQ(player->GetComponent<PlayerStatsComponent>()->Wood, 19);
    EXPECT_EQ(player->GetComponent<PlayerStatsComponent>()->XP, 55);
    EXPECT_EQ(player->GetComponent<PlayerStatsComponent>()->RunAshes, 112);
    EXPECT_EQ(player->GetComponent<WeaponController>()->GetEquippedWeapon().Id, "weapon_sickle_t1");
    EXPECT_EQ(player->GetComponent<RuneCasterComponent>()->GetEquippedRune().Id, "rune_shockwave");
    EXPECT_EQ(player->GetComponent<RunProgressionComponent>()->GetLevel(), 3);
    EXPECT_EQ(player->GetComponent<RunProgressionComponent>()->GetAcquiredBranchIds().size(), 2u);
    EXPECT_NEAR(FindFirstComponent<WaveDirectorComponent>(*restoredScene)->GetElapsedSeconds(), 140.0f, 1e-3f);

    size_t deployableCount = 0;
    for (const auto& go : restoredScene->GetGameObjects()) {
        if (go && !go->IsPendingDestroy() && go->GetComponent<DeployableStructureComponent>()) {
            ++deployableCount;
        }
    }
    EXPECT_EQ(deployableCount, 2u);
}

TEST(MenuAndSaveLifecycleTests, PausePrecedenceRefCountAndAudioInputSymmetry) {
    ScopedLifecycleTestEnv env("gameengine_pau03_pause_symmetry");

    Engine::MusicDirector::SetMasterMusicVolume(0.80f);
    Engine::AudioManager::SetBusVolume(Engine::AudioBus::SFX, 0.90f);

    // 1. Overlapping SimulationPauseStack acquires keep freeze/ducking until final release
    UI::SimulationPauseStack::Acquire();
    UI::SimulationPauseStack::Acquire();
    EXPECT_EQ(UI::SimulationPauseStack::GetDepth(), 2);
    EXPECT_NEAR(Engine::Time::GetTimeScale(), 0.0f, 1e-5f);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 0.80f * UI::SimulationPauseStack::kPauseMusicDuckMultiplier, 1e-4f);

    UI::SimulationPauseStack::Release();
    EXPECT_EQ(UI::SimulationPauseStack::GetDepth(), 1);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_TRUE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));

    UI::SimulationPauseStack::Release();
    EXPECT_EQ(UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    EXPECT_NEAR(Engine::MusicDirector::GetMasterMusicVolume(), 0.80f, 1e-4f);

    // 2. Active run precedence + ReturnToStartMenu cleanly exits paused state
    auto runScene = AlphaRunScene::Create(515ULL);
    AlphaRunScene::BindRuntimeGameplayScripts(runScene);
    Engine::SceneManager::LoadScene(runScene);
    runScene->OnRuntimeStart();
    runScene->UpdateRuntime(1.0f / 60.0f);

    auto* pauseCtrl = FindFirstComponent<PauseControllerComponent>(*runScene);
    auto* hud = FindFirstComponent<AlphaHUDController>(*runScene);
    ASSERT_NE(pauseCtrl, nullptr);
    ASSERT_NE(hud, nullptr);

    // RadialWheel Esc closes wheel first without opening Pause
    auto* wheel = hud->GetRadialWheel();
    ASSERT_NE(wheel, nullptr);
    wheel->Open();
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(1.0f / 60.0f);
    EXPECT_FALSE(wheel->IsOpen);
    EXPECT_FALSE(pauseCtrl->IsPaused());

    // Open Pause -> push ReturnMainMenu ConfirmModal -> Esc cancels modal -> ReturnMainMenu Discard -> zero stuck pause
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    runScene->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);
    ASSERT_TRUE(pauseCtrl->IsPaused());
    EXPECT_EQ(UI::SimulationPauseStack::GetDepth(), 1);

    pauseCtrl->GetPauseOverlay().GetReturnMainMenuButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    ASSERT_TRUE(pauseCtrl->GetPauseOverlay().GetConfirmModal().IsOpen());

    // Esc pops modal back to PauseMenuOverlay (still paused)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    runScene->UpdateRuntime(0.0f);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    runScene->UpdateRuntime(0.0f);
    EXPECT_FALSE(pauseCtrl->GetPauseOverlay().GetConfirmModal().IsOpen());
    EXPECT_TRUE(pauseCtrl->IsPaused());

    // Open modal again -> Discard returns to StartMenu with clean unpaused state
    pauseCtrl->GetPauseOverlay().GetReturnMainMenuButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    pauseCtrl->GetPauseOverlay().GetConfirmModal().GetSecondaryButton(*runScene)->GetComponent<Engine::UIButtonComponent>()->Click();
    Engine::SceneManager::UpdateTransition(0.25f);
    Engine::SceneManager::UpdateTransition(0.25f);

    EXPECT_EQ(UI::SimulationPauseStack::GetDepth(), 0);
    EXPECT_NEAR(Engine::Time::GetTimeScale(), 1.0f, 1e-5f);
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::SFX));
    EXPECT_FALSE(Engine::AudioManager::IsBusPaused(Engine::AudioBus::Ambience));
    ASSERT_NE(Engine::SceneManager::GetActiveScene(), nullptr);
    EXPECT_EQ(Engine::SceneManager::GetActiveScene()->GetName(), "StartMenu");
}

} // namespace
