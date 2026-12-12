#include <gtest/gtest.h>

#include "Engine/Audio/AudioManager.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Data/Checksum.h"
#include "Engine/Data/SaveManager.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneManager.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace Engine;

// Test 1: Full round-trip profile save and load with complete field verification
TEST(SaveManagerTests, SaveAndLoadProfileRoundTrip) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_RoundTrip";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    SaveManager::SetSaveDirectoryOverride(tempDir);

    PlayerProfileData original;
    original.SchemaVersion = 1;
    original.BankedAshes = 1500;
    original.TotalRuns = 4;
    original.BestSurvivalSeconds = 340;
    original.UnlockedRootRanks = { {"root_iron_sinew", 3}, {"root_anvil", 2} };
    original.DiscoveredRunes = { "rune_ignite", "rune_chronos" };
    original.RescuedCompanions = { "companion_owl" };
    original.BusVolumes = { 0.9f, 0.7f, 0.85f, 0.6f, 1.0f };
    original.Fullscreen = true;
    original.VSync = false;
    original.CustomActionBindings = { {"Attack", "Mouse0"}, {"Dodge", "Space"} };

    EXPECT_FALSE(SaveManager::HasProfile(0));
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, original));
    EXPECT_TRUE(SaveManager::HasProfile(0));
    EXPECT_TRUE(fs::exists(tempDir / "profile_0.json"));

    PlayerProfileData loaded;
    EXPECT_TRUE(SaveManager::LoadProfile(0, loaded));

    EXPECT_EQ(loaded.SchemaVersion, original.SchemaVersion);
    EXPECT_EQ(loaded.BankedAshes, original.BankedAshes);
    EXPECT_EQ(loaded.TotalRuns, original.TotalRuns);
    EXPECT_EQ(loaded.BestSurvivalSeconds, original.BestSurvivalSeconds);
    EXPECT_EQ(loaded.UnlockedRootRanks, original.UnlockedRootRanks);
    EXPECT_EQ(loaded.DiscoveredRunes, original.DiscoveredRunes);
    EXPECT_EQ(loaded.RescuedCompanions, original.RescuedCompanions);
    EXPECT_EQ(loaded.BusVolumes, original.BusVolumes);
    EXPECT_EQ(loaded.Fullscreen, original.Fullscreen);
    EXPECT_EQ(loaded.VSync, original.VSync);
    EXPECT_EQ(loaded.CustomActionBindings["Attack"], "Mouse0");
    EXPECT_EQ(loaded.CustomActionBindings["Dodge"], "Space");

    // Test DeleteProfile
    EXPECT_TRUE(SaveManager::DeleteProfile(0));
    EXPECT_FALSE(SaveManager::HasProfile(0));

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

// Test 2: Primary file corruption recovers automatically from backup file
TEST(SaveManagerTests, AutomaticBackupRecoveryOnCorruption) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_Recovery";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    SaveManager::SetSaveDirectoryOverride(tempDir);

    // Save Version 1 (will become backup)
    PlayerProfileData v1;
    v1.BankedAshes = 1000;
    v1.TotalRuns = 1;
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, v1));

    // Save Version 2 (primary)
    PlayerProfileData v2;
    v2.BankedAshes = 2000;
    v2.TotalRuns = 2;
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, v2));

    EXPECT_TRUE(fs::exists(tempDir / "profile_0.json"));
    EXPECT_TRUE(fs::exists(tempDir / "profile_0.json.bak"));

    // Corrupt primary file mid-bytes (simulating sudden power loss or process kill)
    {
        std::ofstream corruptFile(tempDir / "profile_0.json", std::ios::trunc | std::ios::binary);
        corruptFile << "{\"CRC32\": 999999, \"Payload\": { \"BankedAshes\": 2000, \"Total";
    }

    // Load should detect corrupted JSON, log warning, and automatically recover from v1 (.bak)
    PlayerProfileData recovered;
    EXPECT_TRUE(SaveManager::LoadProfile(0, recovered));
    EXPECT_EQ(recovered.BankedAshes, 1000ULL);
    EXPECT_EQ(recovered.TotalRuns, 1u);

    // Verify primary file was re-saved and is now valid again
    PlayerProfileData reloaded;
    EXPECT_TRUE(SaveManager::LoadProfile(0, reloaded));
    EXPECT_EQ(reloaded.BankedAshes, 1000ULL);

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

// Test 3: Checksum mismatch detects manual file tampering and falls back to backup
TEST(SaveManagerTests, ChecksumMismatchTamperDetection) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_Tamper";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    SaveManager::SetSaveDirectoryOverride(tempDir);

    PlayerProfileData v1;
    v1.BankedAshes = 500;
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, v1));

    PlayerProfileData v2;
    v2.BankedAshes = 600;
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, v2));

    // Tamper with primary file: modify payload value without recalculating CRC32
    {
        std::ifstream inFile(tempDir / "profile_0.json");
        nlohmann::json envelope;
        inFile >> envelope;
        inFile.close();

        // Illegitimately boost ashes to 999,999
        envelope["Payload"]["BankedAshes"] = 999999;

        std::ofstream outFile(tempDir / "profile_0.json", std::ios::trunc);
        outFile << envelope.dump(2);
    }

    // Load should fail CRC32 on primary and fall back to valid backup v1
    PlayerProfileData loaded;
    EXPECT_TRUE(SaveManager::LoadProfile(0, loaded));
    EXPECT_EQ(loaded.BankedAshes, 500ULL); // Restored from untouched .bak

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

// Test 4: Audio and video settings application to AudioManager
TEST(SaveManagerTests, AudioAndVideoSettingsApplication) {
    AudioManager::Init();

    PlayerProfileData profile;
    profile.BusVolumes = { 0.75f, 0.60f, 0.80f, 0.50f, 0.90f };

    SaveManager::ApplyAudioAndVideoSettings(profile);

    EXPECT_FLOAT_EQ(AudioManager::GetBusVolume(AudioBus::Master), 0.75f);
    EXPECT_FLOAT_EQ(AudioManager::GetBusVolume(AudioBus::Music), 0.60f);
    EXPECT_FLOAT_EQ(AudioManager::GetBusVolume(AudioBus::SFX), 0.80f);
    EXPECT_FLOAT_EQ(AudioManager::GetBusVolume(AudioBus::Ambience), 0.50f);
    EXPECT_FLOAT_EQ(AudioManager::GetBusVolume(AudioBus::UI), 0.90f);

    PlayerProfileData captured;
    SaveManager::CaptureAudioAndVideoSettings(captured);
    EXPECT_FLOAT_EQ(captured.BusVolumes[0], 0.75f);
    EXPECT_FLOAT_EQ(captured.BusVolumes[1], 0.60f);
    EXPECT_FLOAT_EQ(captured.BusVolumes[2], 0.80f);
    EXPECT_FLOAT_EQ(captured.BusVolumes[3], 0.50f);
    EXPECT_FLOAT_EQ(captured.BusVolumes[4], 0.90f);

    AudioManager::Shutdown();
}

// Test 5: SceneManager async fade transition state machine and scene swap
TEST(SaveManagerTests, SceneManagerAsyncFadeTransition) {
    auto sceneA = std::make_shared<Scene>("SanctuaryHub");
    SceneManager::LoadScene(sceneA);

    EXPECT_EQ(SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");
    EXPECT_FALSE(SceneManager::IsTransitioning());
    EXPECT_FLOAT_EQ(SceneManager::GetFadeAlpha(), 0.0f);
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::None);

    bool sceneBInstantiated = false;
    SceneManager::TransitionToScene([&]() {
        sceneBInstantiated = true;
        return std::make_shared<Scene>("ProceduralRun");
    }, 0.4f);

    EXPECT_TRUE(SceneManager::IsTransitioning());
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::FadeOut);

    // Step 0.1s (half duration is 0.2s): should be mid-fade out
    SceneManager::UpdateTransition(0.1f);
    EXPECT_TRUE(SceneManager::IsTransitioning());
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::FadeOut);
    EXPECT_NEAR(SceneManager::GetFadeAlpha(), 0.5f, 0.05f);
    EXPECT_FALSE(sceneBInstantiated);
    EXPECT_EQ(SceneManager::GetActiveScene()->GetName(), "SanctuaryHub");

    // Step 0.12s (total 0.22s >= 0.2s): peak blackout reached, swap happens!
    SceneManager::UpdateTransition(0.12f);
    EXPECT_TRUE(sceneBInstantiated);
    ASSERT_NE(SceneManager::GetActiveScene(), nullptr);
    EXPECT_EQ(SceneManager::GetActiveScene()->GetName(), "ProceduralRun");
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::FadeIn);
    EXPECT_NEAR(SceneManager::GetFadeAlpha(), 0.9f, 0.15f);

    // Step 0.1s: fading back in
    SceneManager::UpdateTransition(0.1f);
    EXPECT_TRUE(SceneManager::IsTransitioning());
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::FadeIn);

    // Step 0.15s: transition fully finishes
    SceneManager::UpdateTransition(0.15f);
    EXPECT_FALSE(SceneManager::IsTransitioning());
    EXPECT_EQ(SceneManager::GetTransitionState(), SceneTransitionState::None);
    EXPECT_FLOAT_EQ(SceneManager::GetFadeAlpha(), 0.0f);
    EXPECT_EQ(SceneManager::GetActiveScene()->GetName(), "ProceduralRun");

    SceneManager::Shutdown();
}

// Test 6: Backup recovery heals primary file without overwriting or destroying valid .bak
TEST(SaveManagerTests, BackupRecoveryHealsPrimaryWithoutOverwritingBackup) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_NonDestructiveBackup";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    SaveManager::SetSaveDirectoryOverride(tempDir);

    // Save initial healthy profile v1 (BankedAshes = 4242)
    PlayerProfileData v1;
    v1.BankedAshes = 4242;
    v1.TotalRuns = 12;
    v1.BestSurvivalSeconds = 999;
    EXPECT_TRUE(SaveManager::SaveProfileAtomic(0, v1));

    const fs::path primaryPath = tempDir / "profile_0.json";
    const fs::path backupPath = tempDir / "profile_0.json.bak";

    // Copy primary to backup manually so backup is guaranteed valid v1
    fs::copy_file(primaryPath, backupPath, fs::copy_options::overwrite_existing, ec);
    ASSERT_FALSE(ec);

    // Read initial backup content and size
    const auto backupSizeInitial = fs::file_size(backupPath, ec);
    ASSERT_GT(backupSizeInitial, 0u);

    // Corrupt primary file with truncated / invalid payload
    {
        std::ofstream corruptOut(primaryPath, std::ios::trunc | std::ios::binary);
        corruptOut << "{\"CRC32\": 12345678, \"Payload\": { \"BankedAshes\": 999999, \"TotalRuns\": ";
    }

    // Call LoadProfile: must detect corrupt primary, fall back to .bak, and heal primary WITHOUT corrupting .bak
    PlayerProfileData recovered;
    EXPECT_TRUE(SaveManager::LoadProfile(0, recovered));
    EXPECT_EQ(recovered.BankedAshes, 4242ULL);
    EXPECT_EQ(recovered.TotalRuns, 12u);
    EXPECT_EQ(recovered.BestSurvivalSeconds, 999u);

    // Assert BOTH primary and backup files exist
    EXPECT_TRUE(fs::exists(primaryPath, ec));
    EXPECT_TRUE(fs::exists(backupPath, ec));

    // Assert backup file was NOT overwritten with corrupt data
    const auto backupSizeAfter = fs::file_size(backupPath, ec);
    EXPECT_EQ(backupSizeAfter, backupSizeInitial);

    // Verify backup file can still be parsed directly
    PlayerProfileData backupLoaded;
    EXPECT_TRUE(SaveManager::LoadProfile(0, backupLoaded));
    EXPECT_EQ(backupLoaded.BankedAshes, 4242ULL);

    // Overwrite backup with garbage and verify healed primary still loads fine
    {
        std::ofstream corruptBak(backupPath, std::ios::trunc | std::ios::binary);
        corruptBak << "GARBAGE";
    }
    PlayerProfileData primaryLoaded;
    EXPECT_TRUE(SaveManager::LoadProfile(0, primaryLoaded));
    EXPECT_EQ(primaryLoaded.BankedAshes, 4242ULL);

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

// Test 7: Atomic replace never leaves primary missing at any point
TEST(SaveManagerTests, AtomicReplaceNeverLeavesMissingPrimary) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_AtomicReplace";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);

    SaveManager::SetSaveDirectoryOverride(tempDir);

    const fs::path primaryPath = tempDir / "profile_1.json";

    for (uint32_t i = 1; i <= 20; ++i) {
        PlayerProfileData data;
        data.BankedAshes = i * 100;
        data.TotalRuns = i;

        EXPECT_TRUE(SaveManager::SaveProfileAtomic(1, data));
        EXPECT_TRUE(fs::exists(primaryPath, ec));
        EXPECT_TRUE(fs::is_regular_file(primaryPath, ec));

        PlayerProfileData verifyLoad;
        EXPECT_TRUE(SaveManager::LoadProfile(1, verifyLoad));
        EXPECT_EQ(verifyLoad.BankedAshes, static_cast<uint64_t>(i * 100));
        EXPECT_EQ(verifyLoad.TotalRuns, i);
    }

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

// Test 8: Custom action bindings and window settings synchronization
TEST(SaveManagerTests, ApplyAndCaptureSettingsBindsWindowAndInput) {
    Input::Init();

    // Set custom action bindings
    ActionBinding dodgeBinding;
    dodgeBinding.PrimaryKey = SDL_SCANCODE_SPACE;
    dodgeBinding.PadButton = SDL_GAMEPAD_BUTTON_SOUTH;
    Input::BindAction("DodgeRoll", dodgeBinding);

    ActionBinding attackBinding;
    attackBinding.MouseButton = SDL_BUTTON_LEFT;
    attackBinding.PadTriggerAxis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    Input::BindAction("SlashAttack", attackBinding);

    PlayerProfileData profile;
    SaveManager::CaptureAudioAndVideoSettings(profile);

    // Action bindings should be serialized into CustomActionBindings JSON
    EXPECT_FALSE(profile.CustomActionBindings.is_null());
    EXPECT_FALSE(profile.CustomActionBindings.empty());
    EXPECT_TRUE(profile.CustomActionBindings.contains("bindings"));
    EXPECT_TRUE(profile.CustomActionBindings["bindings"].contains("DodgeRoll"));
    EXPECT_TRUE(profile.CustomActionBindings["bindings"].contains("SlashAttack"));

    // Clear bindings in Input
    Input::ClearActions();
    EXPECT_EQ(Input::GetActionBinding("DodgeRoll"), nullptr);
    EXPECT_EQ(Input::GetActionBinding("SlashAttack"), nullptr);

    // Apply settings back
    SaveManager::ApplyAudioAndVideoSettings(profile);

    const ActionBinding* restoredDodge = Input::GetActionBinding("DodgeRoll");
    ASSERT_NE(restoredDodge, nullptr);
    EXPECT_EQ(restoredDodge->PrimaryKey, SDL_SCANCODE_SPACE);
    EXPECT_EQ(restoredDodge->PadButton, SDL_GAMEPAD_BUTTON_SOUTH);

    const ActionBinding* restoredAttack = Input::GetActionBinding("SlashAttack");
    ASSERT_NE(restoredAttack, nullptr);
    EXPECT_EQ(restoredAttack->MouseButton, SDL_BUTTON_LEFT);
    EXPECT_EQ(restoredAttack->PadTriggerAxis, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);

    Input::Shutdown();
}

TEST(SaveManagerTests, SaveAndLoadUserSettingsRoundTripAndIndependentOfSlots) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_UserSettings";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);
    SaveManager::SetSaveDirectoryOverride(tempDir);

    UserSettingsData original;
    original.BusVolumes = { 0.4f, 0.5f, 0.6f, 0.7f, 0.9f };
    original.Fullscreen = true;
    original.VSync = false;
    original.ControlScheme = ControlSchemePreference::Gamepad;
    original.KeyboardPreset = KeyboardLayoutPreset::ClassicSingle;
    original.LastPlayedSlotIndex = 2;

    // Also create and then delete save slot 0..2: user_settings.json must survive independently
    PlayerProfileData slot0;
    slot0.BankedAshes = 777;
    ASSERT_TRUE(SaveManager::SaveProfileAtomic(0, slot0));
    ASSERT_TRUE(SaveManager::SaveUserSettingsAtomic(original));
    EXPECT_TRUE(SaveManager::HasUserSettings());

    // Write second version to create .bak, then corrupt primary to test recovery
    UserSettingsData updated = original;
    updated.BusVolumes[0] = 0.8f;
    ASSERT_TRUE(SaveManager::SaveUserSettingsAtomic(updated));
    ASSERT_TRUE(fs::exists(tempDir / "user_settings.json"));
    ASSERT_TRUE(fs::exists(tempDir / "user_settings.json.bak"));

    EXPECT_TRUE(SaveManager::DeleteProfile(0));
    EXPECT_FALSE(SaveManager::HasProfile(0));
    EXPECT_TRUE(SaveManager::HasUserSettings());

    UserSettingsData loaded;
    ASSERT_TRUE(SaveManager::LoadUserSettings(loaded));
    EXPECT_FLOAT_EQ(loaded.BusVolumes[0], 0.8f);
    EXPECT_FLOAT_EQ(loaded.BusVolumes[1], 0.5f);
    EXPECT_FLOAT_EQ(loaded.BusVolumes[4], 0.9f);
    EXPECT_TRUE(loaded.Fullscreen);
    EXPECT_FALSE(loaded.VSync);
    EXPECT_EQ(loaded.ControlScheme, ControlSchemePreference::Gamepad);
    EXPECT_EQ(loaded.KeyboardPreset, KeyboardLayoutPreset::ClassicSingle);
    EXPECT_EQ(loaded.LastPlayedSlotIndex, 2);

    // Corrupt primary and ensure recovery from .bak (which has 0.4f)
    {
        std::ofstream corrupt(tempDir / "user_settings.json", std::ios::trunc | std::ios::binary);
        corrupt << "{ corrupt json";
    }
    UserSettingsData recovered;
    ASSERT_TRUE(SaveManager::LoadUserSettings(recovered));
    EXPECT_FLOAT_EQ(recovered.BusVolumes[0], 0.4f);

    EXPECT_TRUE(SaveManager::DeleteUserSettings());
    EXPECT_FALSE(SaveManager::HasUserSettings());
    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

TEST(SaveManagerTests, ProfileMetadataRoundTripAndLegacyV1Compatibility) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_Metadata";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);
    SaveManager::SetSaveDirectoryOverride(tempDir);

    PlayerProfileData profile;
    profile.ProfileName = "Torchbearer";
    profile.LastSavedUnixSec = 1765380000ULL;
    profile.TotalPlaytimeSec = 3675ULL;
    profile.BankedAshes = 420ULL;
    profile.TotalRuns = 7u;
    profile.BestSurvivalSeconds = 510u;
    profile.SelectedWeaponId = "weapon_halberd_t1";
    profile.SelectedRuneId = "rune_chronos";
    profile.NextRunSeed = 98765ULL;

    ASSERT_TRUE(SaveManager::SaveProfileAtomic(1, profile));
    PlayerProfileData loaded;
    ASSERT_TRUE(SaveManager::LoadProfile(1, loaded));
    EXPECT_EQ(loaded.ProfileName, "Torchbearer");
    EXPECT_EQ(loaded.LastSavedUnixSec, 1765380000ULL);
    EXPECT_EQ(loaded.TotalPlaytimeSec, 3675ULL);
    EXPECT_EQ(loaded.SelectedWeaponId, "weapon_halberd_t1");
    EXPECT_EQ(loaded.SelectedRuneId, "rune_chronos");
    EXPECT_EQ(loaded.NextRunSeed, 98765ULL);

    // Craft a legacy SchemaVersion=1 payload omitting all 6 new metadata/loadout keys
    nlohmann::json legacyPayload;
    legacyPayload["SchemaVersion"] = 1u;
    legacyPayload["BankedAshes"] = 99ULL;
    legacyPayload["TotalRuns"] = 3u;
    legacyPayload["BestSurvivalSeconds"] = 120u;
    nlohmann::json env;
    env["CRC32"] = Checksum::CRC32(legacyPayload.dump());
    env["Payload"] = legacyPayload;
    {
        std::ofstream out(tempDir / "profile_2.json", std::ios::trunc | std::ios::binary);
        out << env.dump(2);
    }

    PlayerProfileData legacyLoaded;
    ASSERT_TRUE(SaveManager::LoadProfile(2, legacyLoaded));
    EXPECT_EQ(legacyLoaded.BankedAshes, 99ULL);
    EXPECT_EQ(legacyLoaded.ProfileName, "Slot 1");
    EXPECT_EQ(legacyLoaded.SelectedWeaponId, "weapon_maul_t1");
    EXPECT_EQ(legacyLoaded.SelectedRuneId, "rune_ignite");
    EXPECT_EQ(legacyLoaded.NextRunSeed, 42ULL);

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

TEST(SaveManagerTests, ListSlotsReportsEmptyPopulatedRecoverableAndCorruptWithoutMutation) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_ListSlots";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);
    SaveManager::SetSaveDirectoryOverride(tempDir);

    // Slot 0: Populated healthy save
    PlayerProfileData slot0;
    slot0.ProfileName = "AshenOne";
    slot0.LastSavedUnixSec = 1700000100ULL;
    slot0.TotalPlaytimeSec = 900ULL;
    slot0.BankedAshes = 250ULL;
    slot0.TotalRuns = 2u;
    slot0.BestSurvivalSeconds = 240u;
    ASSERT_TRUE(SaveManager::SaveProfileAtomic(0, slot0));

    // Slot 1: .bak-recoverable (v1 valid in .bak, v2 primary corrupted on disk)
    PlayerProfileData slot1v1;
    slot1v1.ProfileName = "BackupHero";
    slot1v1.BankedAshes = 150ULL;
    slot1v1.TotalRuns = 5u;
    ASSERT_TRUE(SaveManager::SaveProfileAtomic(1, slot1v1));
    PlayerProfileData slot1v2 = slot1v1;
    slot1v2.BankedAshes = 999ULL;
    ASSERT_TRUE(SaveManager::SaveProfileAtomic(1, slot1v2));
    {
        std::ofstream corruptPrimary(tempDir / "profile_1.json", std::ios::trunc | std::ios::binary);
        corruptPrimary << "{ corrupted primary bytes ";
    }

    // Slot 2: Corrupt primary with no backup
    {
        std::ofstream corruptOnly(tempDir / "profile_2.json", std::ios::trunc | std::ios::binary);
        corruptOnly << "{ unrecoverable garbage ";
    }

    // Slot 3: Empty (not created)

    const auto slots = SaveManager::ListSlots(4);
    ASSERT_EQ(slots.size(), 4u);

    EXPECT_EQ(slots[0].SlotIndex, 0u);
    EXPECT_TRUE(slots[0].Exists);
    EXPECT_FALSE(slots[0].RecoveredFromBackup);
    EXPECT_FALSE(slots[0].Corrupt);
    EXPECT_EQ(slots[0].ProfileName, "AshenOne");
    EXPECT_EQ(slots[0].LastSavedUnixSec, 1700000100ULL);
    EXPECT_EQ(slots[0].TotalPlaytimeSec, 900ULL);
    EXPECT_EQ(slots[0].BankedAshes, 250ULL);
    EXPECT_EQ(slots[0].TotalRuns, 2u);
    EXPECT_EQ(slots[0].BestSurvivalSeconds, 240u);

    EXPECT_EQ(slots[1].SlotIndex, 1u);
    EXPECT_TRUE(slots[1].Exists);
    EXPECT_TRUE(slots[1].RecoveredFromBackup);
    EXPECT_FALSE(slots[1].Corrupt);
    EXPECT_EQ(slots[1].ProfileName, "BackupHero");
    EXPECT_EQ(slots[1].BankedAshes, 150ULL);
    EXPECT_EQ(slots[1].TotalRuns, 5u);

    // Ensure ReadSlotMetadata did NOT mutate the corrupted primary file on disk
    {
        std::ifstream verifyUnmutated(tempDir / "profile_1.json", std::ios::binary);
        std::string raw((std::istreambuf_iterator<char>(verifyUnmutated)), std::istreambuf_iterator<char>());
        EXPECT_EQ(raw, "{ corrupted primary bytes ");
    }

    EXPECT_EQ(slots[2].SlotIndex, 2u);
    EXPECT_TRUE(slots[2].Exists);
    EXPECT_FALSE(slots[2].RecoveredFromBackup);
    EXPECT_TRUE(slots[2].Corrupt);

    EXPECT_EQ(slots[3].SlotIndex, 3u);
    EXPECT_FALSE(slots[3].Exists);
    EXPECT_FALSE(slots[3].RecoveredFromBackup);
    EXPECT_FALSE(slots[3].Corrupt);
    EXPECT_EQ(slots[3].ProfileName, "Slot 4");

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

TEST(SaveManagerTests, ActiveRunSnapshotSchemaV2RoundTripAndV1BackCompat) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_ActiveRunV2";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);
    SaveManager::SetSaveDirectoryOverride(tempDir);

    PlayerProfileData profile;
    EXPECT_EQ(profile.SchemaVersion, 2u);
    profile.ProfileName = "MidRunTester";
    profile.ActiveRun.HasActiveRun = true;
    profile.ActiveRun.RunSeed = 1337ULL;
    profile.ActiveRun.ElapsedSeconds = 105.0f;
    profile.ActiveRun.WaveIndex = 1u;
    profile.ActiveRun.PlayerPositionXZ = { 6.5f, -4.25f };
    profile.ActiveRun.PlayerHP = 72.0f;
    profile.ActiveRun.PlayerMaxHP = 115.0f;
    profile.ActiveRun.TorchFuel = 65.0f;
    profile.ActiveRun.Wood = 14;
    profile.ActiveRun.RunAshes = 88ULL;
    profile.ActiveRun.PlayerLevel = 3u;
    profile.ActiveRun.CurrentXP = 40.0f;
    profile.ActiveRun.EnemiesSlain = 23u;
    profile.ActiveRun.DominoKills = 4u;
    profile.ActiveRun.EquippedWeaponId = "weapon_halberd_t1";
    profile.ActiveRun.EquippedRuneId = "rune_chronos";
    profile.ActiveRun.AcquiredBranchIds = { "branch_thick_bark", "branch_cleaving_momentum" };
    profile.ActiveRun.PlacedDeployables = {
        { 1u, { 8.0f, -3.5f }, 85.0f },
        { 2u, { 4.5f, -5.0f }, 40.0f }
    };

    ASSERT_TRUE(SaveManager::SaveProfileAtomic(0, profile));

    PlayerProfileData loaded;
    ASSERT_TRUE(SaveManager::LoadProfile(0, loaded));
    EXPECT_EQ(loaded.SchemaVersion, 2u);
    EXPECT_TRUE(loaded.ActiveRun.HasActiveRun);
    EXPECT_EQ(loaded.ActiveRun.RunSeed, 1337ULL);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.ElapsedSeconds, 105.0f);
    EXPECT_EQ(loaded.ActiveRun.WaveIndex, 1u);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.PlayerPositionXZ.x, 6.5f);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.PlayerPositionXZ.y, -4.25f);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.PlayerHP, 72.0f);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.PlayerMaxHP, 115.0f);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.TorchFuel, 65.0f);
    EXPECT_EQ(loaded.ActiveRun.Wood, 14);
    EXPECT_EQ(loaded.ActiveRun.RunAshes, 88ULL);
    EXPECT_EQ(loaded.ActiveRun.PlayerLevel, 3u);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.CurrentXP, 40.0f);
    EXPECT_EQ(loaded.ActiveRun.EnemiesSlain, 23u);
    EXPECT_EQ(loaded.ActiveRun.DominoKills, 4u);
    EXPECT_EQ(loaded.ActiveRun.EquippedWeaponId, "weapon_halberd_t1");
    EXPECT_EQ(loaded.ActiveRun.EquippedRuneId, "rune_chronos");
    ASSERT_EQ(loaded.ActiveRun.AcquiredBranchIds.size(), 2u);
    EXPECT_EQ(loaded.ActiveRun.AcquiredBranchIds[0], "branch_thick_bark");
    EXPECT_EQ(loaded.ActiveRun.AcquiredBranchIds[1], "branch_cleaving_momentum");
    ASSERT_EQ(loaded.ActiveRun.PlacedDeployables.size(), 2u);
    EXPECT_EQ(loaded.ActiveRun.PlacedDeployables[0].Kind, 1u);
    EXPECT_FLOAT_EQ(loaded.ActiveRun.PlacedDeployables[0].Health, 85.0f);

    const SaveSlotMetadata meta = SaveManager::ReadSlotMetadata(0);
    EXPECT_TRUE(meta.HasActiveRun);
    EXPECT_FLOAT_EQ(meta.ActiveRunElapsedSec, 105.0f);
    EXPECT_EQ(meta.ActiveRunWave, 1u);

    // Schema v1 JSON without "ActiveRun" must load cleanly with HasActiveRun = false
    nlohmann::json v1Payload;
    v1Payload["SchemaVersion"] = 1u;
    v1Payload["BankedAshes"] = 500ULL;
    nlohmann::json env;
    env["CRC32"] = Checksum::CRC32(v1Payload.dump());
    env["Payload"] = v1Payload;
    {
        std::ofstream out(tempDir / "profile_1.json", std::ios::trunc | std::ios::binary);
        out << env.dump(2);
    }
    PlayerProfileData v1Loaded;
    ASSERT_TRUE(SaveManager::LoadProfile(1, v1Loaded));
    EXPECT_EQ(v1Loaded.BankedAshes, 500ULL);
    EXPECT_FALSE(v1Loaded.ActiveRun.HasActiveRun);

    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

TEST(SaveManagerTests, UserSettingsPauseOnFocusLossRoundTripAndLegacyDefaultTrue) {
    namespace fs = std::filesystem;
    const fs::path tempDir = fs::temp_directory_path() / "SaveManagerTest_PauseFocusLoss";
    std::error_code ec;
    fs::remove_all(tempDir, ec);
    fs::create_directories(tempDir, ec);
    SaveManager::SetSaveDirectoryOverride(tempDir);
    Input::Init();

    UserSettingsData s;
    s.PauseOnFocusLoss = false;
    s.LastPlayedSlotIndex = 2;
    ASSERT_TRUE(SaveManager::SaveUserSettingsAtomic(s));

    UserSettingsData loaded;
    ASSERT_TRUE(SaveManager::LoadUserSettings(loaded));
    EXPECT_FALSE(loaded.PauseOnFocusLoss);
    EXPECT_EQ(loaded.LastPlayedSlotIndex, 2);

    SaveManager::ApplyUserSettings(loaded);
    EXPECT_FALSE(Input::IsPauseOnFocusLossEnabled());

    // CaptureUserSettings captures current live Input pause-on-focus-loss flag
    Input::SetPauseOnFocusLossEnabled(true);
    UserSettingsData captured;
    SaveManager::CaptureUserSettings(captured);
    EXPECT_TRUE(captured.PauseOnFocusLoss);

    // Legacy user_settings.json omitting "PauseOnFocusLoss" defaults cleanly to true
    nlohmann::json legacyPayload;
    legacyPayload["SchemaVersion"] = 1u;
    legacyPayload["Fullscreen"] = false;
    legacyPayload["VSync"] = true;
    nlohmann::json env;
    env["CRC32"] = Checksum::CRC32(legacyPayload.dump());
    env["Payload"] = legacyPayload;
    {
        std::ofstream out(tempDir / "user_settings.json", std::ios::trunc | std::ios::binary);
        out << env.dump(2);
    }

    UserSettingsData legacyLoaded;
    ASSERT_TRUE(SaveManager::LoadUserSettings(legacyLoaded));
    EXPECT_TRUE(legacyLoaded.PauseOnFocusLoss);

    Input::SetPauseOnFocusLossEnabled(true);
    SaveManager::ClearSaveDirectoryOverride();
    fs::remove_all(tempDir, ec);
}

TEST(SaveManagerTests, SceneManagerUnloadHooksInvokeAcrossLoadTransitionAndShutdown) {
    SceneManager::Shutdown();
    std::vector<Scene*> unloadedScenes;
    const uint64_t hookId = SceneManager::RegisterSceneUnloadHook([&](Scene* s) {
        unloadedScenes.push_back(s);
    });
    ASSERT_NE(hookId, 0u);

    auto sceneA = std::make_shared<Scene>("SceneA");
    auto sceneB = std::make_shared<Scene>("SceneB");
    auto sceneC = std::make_shared<Scene>("SceneC");

    SceneManager::LoadScene(sceneA);
    EXPECT_TRUE(unloadedScenes.empty());

    // Replacing A with B notifies A's unload
    SceneManager::LoadScene(sceneB);
    ASSERT_EQ(unloadedScenes.size(), 1u);
    EXPECT_EQ(unloadedScenes[0], sceneA.get());

    // Transitioning B -> C notifies B's unload at peak blackout
    SceneManager::TransitionToScene([sceneC]() { return sceneC; }, 0.1f);
    SceneManager::UpdateTransition(0.06f);
    ASSERT_EQ(unloadedScenes.size(), 2u);
    EXPECT_EQ(unloadedScenes[1], sceneB.get());
    SceneManager::UpdateTransition(0.06f);
    EXPECT_FALSE(SceneManager::IsTransitioning());

    // Shutdown notifies C's unload
    SceneManager::Shutdown();
    ASSERT_EQ(unloadedScenes.size(), 3u);
    EXPECT_EQ(unloadedScenes[2], sceneC.get());

    SceneManager::UnregisterSceneUnloadHook(hookId);
}
