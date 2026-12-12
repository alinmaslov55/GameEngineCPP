#ifndef DATA_SAVEMANAGER_H
#define DATA_SAVEMANAGER_H

#include "Engine/Core/Input/Input.h"

#include <glm/vec2.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Engine {

struct UserSettingsData {
    uint32_t SchemaVersion = 1;
    std::array<float, 5> BusVolumes{ 1.0f, 0.8f, 1.0f, 0.85f, 1.0f }; // Master, Music, SFX, Ambience, UI
    bool Fullscreen = false;
    bool VSync = true;
    bool PauseOnFocusLoss = true;
    ControlSchemePreference ControlScheme = ControlSchemePreference::Auto;
    KeyboardLayoutPreset KeyboardPreset = KeyboardLayoutPreset::TwinStick;
    nlohmann::json CustomActionBindings;
    int32_t LastPlayedSlotIndex = -1;
};

struct DeployedStructureSnapshot {
    uint8_t Kind = 255; // Matches Engine::RadialWheelItem (0..3 valid, 255 = None)
    glm::vec2 PositionXZ{ 0.0f, 0.0f };
    float Health = 100.0f;
};

struct ActiveRunSnapshot {
    bool HasActiveRun = false;
    uint64_t RunSeed = 42ULL;
    float ElapsedSeconds = 0.0f;
    uint32_t WaveIndex = 0;
    glm::vec2 PlayerPositionXZ{ 0.0f, 0.0f };
    float PlayerHP = 100.0f;
    float PlayerMaxHP = 100.0f;
    float TorchFuel = 100.0f;
    int32_t Wood = 0;
    uint64_t RunAshes = 0;
    uint32_t PlayerLevel = 1;
    float CurrentXP = 0.0f;
    uint32_t EnemiesSlain = 0;
    uint32_t DominoKills = 0;
    std::string EquippedWeaponId = "weapon_maul_t1";
    std::string EquippedRuneId = "rune_ignite";
    std::vector<std::string> AcquiredBranchIds;
    std::vector<DeployedStructureSnapshot> PlacedDeployables;
};

struct PlayerProfileData {
    uint32_t SchemaVersion = 2;
    std::string ProfileName = "Slot 1";
    uint64_t LastSavedUnixSec = 0;
    uint64_t TotalPlaytimeSec = 0;
    uint64_t BankedAshes = 0;
    uint32_t TotalRuns = 0;
    uint32_t BestSurvivalSeconds = 0;
    std::string SelectedWeaponId = "weapon_maul_t1";
    std::string SelectedRuneId = "rune_ignite";
    uint64_t NextRunSeed = 42ULL;
    std::unordered_map<std::string, uint32_t> UnlockedRootRanks; // 16 Physical/Spiritual Roots
    std::vector<std::string> DiscoveredRunes;
    std::vector<std::string> RescuedCompanions;
    ActiveRunSnapshot ActiveRun;
    // User Settings (legacy slot copy retained for backwards compatibility; global store is UserSettingsData):
    std::array<float, 5> BusVolumes{ 1.0f, 0.8f, 1.0f, 0.85f, 1.0f }; // Master, Music, SFX, Ambience, UI
    bool Fullscreen = false;
    bool VSync = true;
    nlohmann::json CustomActionBindings;
};

struct SaveSlotMetadata {
    uint32_t SlotIndex = 0;
    bool Exists = false;
    bool RecoveredFromBackup = false;
    bool Corrupt = false;
    std::string ProfileName = "Slot 1";
    uint64_t LastSavedUnixSec = 0;
    uint64_t TotalPlaytimeSec = 0;
    uint64_t BankedAshes = 0;
    uint32_t TotalRuns = 0;
    uint32_t BestSurvivalSeconds = 0;
    bool HasActiveRun = false;
    float ActiveRunElapsedSec = 0.0f;
    uint32_t ActiveRunWave = 0;
};

class SaveManager {
public:
    [[nodiscard]] static std::filesystem::path GetSaveDirectory(std::string_view appName = "UmbralPhysicsBrawler");
    static void SetSaveDirectoryOverride(const std::filesystem::path& dir);
    static void ClearSaveDirectoryOverride();

    static bool SaveProfileAtomic(uint32_t slotIndex, const PlayerProfileData& data);
    static bool LoadProfile(uint32_t slotIndex, PlayerProfileData& outData);
    [[nodiscard]] static bool HasProfile(uint32_t slotIndex);
    static bool DeleteProfile(uint32_t slotIndex);
    [[nodiscard]] static SaveSlotMetadata ReadSlotMetadata(uint32_t slotIndex);
    [[nodiscard]] static std::vector<SaveSlotMetadata> ListSlots(uint32_t maxSlots = 3);

    static bool SaveUserSettingsAtomic(const UserSettingsData& data);
    static bool LoadUserSettings(UserSettingsData& outData);
    [[nodiscard]] static bool HasUserSettings();
    static bool DeleteUserSettings();

    static void ApplyAudioAndVideoSettings(const PlayerProfileData& data);
    static void CaptureAudioAndVideoSettings(PlayerProfileData& outData);
    static void ApplyUserSettings(const UserSettingsData& data);
    static void CaptureUserSettings(UserSettingsData& outData);
};

} // namespace Engine

#endif // DATA_SAVEMANAGER_H
