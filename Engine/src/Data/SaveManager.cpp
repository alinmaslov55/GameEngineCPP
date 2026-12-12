#include "Engine/Data/SaveManager.h"

#include "Engine/Audio/AudioManager.h"
#include "Engine/Core/Application.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Data/Checksum.h"
#include "Engine/Data/GameplayDefinitions.h"
#include "Engine/Utils/Logger.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Engine {

namespace {

static std::filesystem::path s_DirectoryOverride;

static nlohmann::json ActiveRunToJson(const ActiveRunSnapshot& run) {
    nlohmann::json j;
    j["HasActiveRun"] = run.HasActiveRun;
    j["RunSeed"] = run.RunSeed;
    j["ElapsedSeconds"] = run.ElapsedSeconds;
    j["WaveIndex"] = run.WaveIndex;
    j["PlayerPositionXZ"] = { run.PlayerPositionXZ.x, run.PlayerPositionXZ.y };
    j["PlayerHP"] = run.PlayerHP;
    j["PlayerMaxHP"] = run.PlayerMaxHP;
    j["TorchFuel"] = run.TorchFuel;
    j["Wood"] = run.Wood;
    j["RunAshes"] = run.RunAshes;
    j["PlayerLevel"] = run.PlayerLevel;
    j["CurrentXP"] = run.CurrentXP;
    j["EnemiesSlain"] = run.EnemiesSlain;
    j["DominoKills"] = run.DominoKills;
    j["EquippedWeaponId"] = run.EquippedWeaponId;
    j["EquippedRuneId"] = run.EquippedRuneId;
    j["AcquiredBranchIds"] = run.AcquiredBranchIds;

    nlohmann::json deployArr = nlohmann::json::array();
    for (const auto& d : run.PlacedDeployables) {
        nlohmann::json dj;
        dj["Kind"] = d.Kind;
        dj["PositionXZ"] = { d.PositionXZ.x, d.PositionXZ.y };
        dj["Health"] = d.Health;
        deployArr.push_back(std::move(dj));
    }
    j["PlacedDeployables"] = std::move(deployArr);
    return j;
}

static void ActiveRunFromJson(const nlohmann::json& j, ActiveRunSnapshot& out) {
    out = ActiveRunSnapshot{};
    if (!j.is_object()) {
        ENGINE_CORE_WARN("SaveManager: ActiveRun JSON is not an object; using defaults");
        return;
    }
    out.HasActiveRun = JsonHelper::Get(j, "HasActiveRun", false);
    out.RunSeed = (j.contains("RunSeed") && j["RunSeed"].is_number_unsigned()) ? j["RunSeed"].get<uint64_t>() : 42ULL;
    out.ElapsedSeconds = std::max(0.0f, JsonHelper::Get(j, "ElapsedSeconds", 0.0f));
    out.WaveIndex = (j.contains("WaveIndex") && j["WaveIndex"].is_number_unsigned()) ? j["WaveIndex"].get<uint32_t>() : 0u;
    if (j.contains("PlayerPositionXZ") && j["PlayerPositionXZ"].is_array() && j["PlayerPositionXZ"].size() >= 2 &&
        j["PlayerPositionXZ"][0].is_number() && j["PlayerPositionXZ"][1].is_number()) {
        const float px = j["PlayerPositionXZ"][0].get<float>();
        const float pz = j["PlayerPositionXZ"][1].get<float>();
        if (std::isfinite(px) && std::isfinite(pz)) {
            out.PlayerPositionXZ = { px, pz };
        }
    }
    out.PlayerMaxHP = std::max(1.0f, JsonHelper::Get(j, "PlayerMaxHP", 100.0f));
    out.PlayerHP = std::clamp(JsonHelper::Get(j, "PlayerHP", 100.0f), 0.0f, out.PlayerMaxHP);
    out.TorchFuel = std::max(0.0f, JsonHelper::Get(j, "TorchFuel", 100.0f));
    out.Wood = (j.contains("Wood") && j["Wood"].is_number_integer()) ? std::max(0, j["Wood"].get<int32_t>()) : 0;
    out.RunAshes = (j.contains("RunAshes") && j["RunAshes"].is_number_unsigned()) ? j["RunAshes"].get<uint64_t>() : 0ULL;
    out.PlayerLevel = (j.contains("PlayerLevel") && j["PlayerLevel"].is_number_unsigned()) ? j["PlayerLevel"].get<uint32_t>() : 1u;
    out.CurrentXP = std::max(0.0f, JsonHelper::Get(j, "CurrentXP", 0.0f));
    out.EnemiesSlain = (j.contains("EnemiesSlain") && j["EnemiesSlain"].is_number_unsigned()) ? j["EnemiesSlain"].get<uint32_t>() : 0u;
    out.DominoKills = (j.contains("DominoKills") && j["DominoKills"].is_number_unsigned()) ? j["DominoKills"].get<uint32_t>() : 0u;

    if (j.contains("EquippedWeaponId") && j["EquippedWeaponId"].is_string() && !j["EquippedWeaponId"].get_ref<const std::string&>().empty()) {
        out.EquippedWeaponId = j["EquippedWeaponId"].get<std::string>();
    }
    if (j.contains("EquippedRuneId") && j["EquippedRuneId"].is_string() && !j["EquippedRuneId"].get_ref<const std::string&>().empty()) {
        out.EquippedRuneId = j["EquippedRuneId"].get<std::string>();
    }
    if (j.contains("AcquiredBranchIds") && j["AcquiredBranchIds"].is_array()) {
        for (const auto& item : j["AcquiredBranchIds"]) {
            if (item.is_string() && !item.get_ref<const std::string&>().empty()) {
                out.AcquiredBranchIds.push_back(item.get<std::string>());
            }
        }
    }
    if (j.contains("PlacedDeployables") && j["PlacedDeployables"].is_array()) {
        for (const auto& dj : j["PlacedDeployables"]) {
            if (!dj.is_object()) {
                continue;
            }
            DeployedStructureSnapshot snap;
            if (dj.contains("Kind") && dj["Kind"].is_number_unsigned()) {
                const uint64_t rawKind = dj["Kind"].get<uint64_t>();
                if (rawKind <= 255ULL) {
                    snap.Kind = static_cast<uint8_t>(rawKind);
                }
            }
            if (dj.contains("PositionXZ") && dj["PositionXZ"].is_array() && dj["PositionXZ"].size() >= 2 &&
                dj["PositionXZ"][0].is_number() && dj["PositionXZ"][1].is_number()) {
                const float x = dj["PositionXZ"][0].get<float>();
                const float z = dj["PositionXZ"][1].get<float>();
                if (std::isfinite(x) && std::isfinite(z)) {
                    snap.PositionXZ = { x, z };
                }
            }
            snap.Health = std::max(1.0f, JsonHelper::Get(dj, "Health", 100.0f));
            if (snap.Kind != 255u) {
                out.PlacedDeployables.push_back(snap);
            }
        }
    }
}

static nlohmann::json ProfileToJson(const PlayerProfileData& p) {
    nlohmann::json j;
    j["SchemaVersion"] = p.SchemaVersion;
    j["ProfileName"] = p.ProfileName;
    j["LastSavedUnixSec"] = p.LastSavedUnixSec;
    j["TotalPlaytimeSec"] = p.TotalPlaytimeSec;
    j["BankedAshes"] = p.BankedAshes;
    j["TotalRuns"] = p.TotalRuns;
    j["BestSurvivalSeconds"] = p.BestSurvivalSeconds;
    j["SelectedWeaponId"] = p.SelectedWeaponId;
    j["SelectedRuneId"] = p.SelectedRuneId;
    j["NextRunSeed"] = p.NextRunSeed;
    j["UnlockedRootRanks"] = p.UnlockedRootRanks;
    j["DiscoveredRunes"] = p.DiscoveredRunes;
    j["RescuedCompanions"] = p.RescuedCompanions;
    j["ActiveRun"] = ActiveRunToJson(p.ActiveRun);
    j["BusVolumes"] = p.BusVolumes;
    j["Fullscreen"] = p.Fullscreen;
    j["VSync"] = p.VSync;
    j["CustomActionBindings"] = p.CustomActionBindings.is_null() ? nlohmann::json::object() : p.CustomActionBindings;
    return j;
}

static bool ProfileFromJson(const nlohmann::json& j, PlayerProfileData& out) {
    if (!j.is_object()) {
        ENGINE_CORE_WARN("SaveManager: Profile JSON is not an object");
        return false;
    }
    out.SchemaVersion = JsonHelper::Get(j, "SchemaVersion", 1u);
    if (j.contains("SchemaVersion") && j["SchemaVersion"].is_number_integer() && !j["SchemaVersion"].is_number_unsigned() && j["SchemaVersion"].get<int64_t>() < 0) {
        ENGINE_CORE_WARN("SaveManager: Negative SchemaVersion clamped to 1");
        out.SchemaVersion = 1u;
    }
    if (j.contains("ProfileName") && j["ProfileName"].is_string() && !j["ProfileName"].get_ref<const std::string&>().empty()) {
        out.ProfileName = j["ProfileName"].get<std::string>();
    } else {
        out.ProfileName = "Slot 1";
    }
    out.LastSavedUnixSec = (j.contains("LastSavedUnixSec") && j["LastSavedUnixSec"].is_number_unsigned()) ? j["LastSavedUnixSec"].get<uint64_t>() : 0ULL;
    out.TotalPlaytimeSec = (j.contains("TotalPlaytimeSec") && j["TotalPlaytimeSec"].is_number_unsigned()) ? j["TotalPlaytimeSec"].get<uint64_t>() : 0ULL;
    out.BankedAshes = (j.contains("BankedAshes") && j["BankedAshes"].is_number_unsigned()) ? j["BankedAshes"].get<uint64_t>() : 0ULL;
    out.TotalRuns = (j.contains("TotalRuns") && j["TotalRuns"].is_number_unsigned()) ? j["TotalRuns"].get<uint32_t>() : 0u;
    out.BestSurvivalSeconds = (j.contains("BestSurvivalSeconds") && j["BestSurvivalSeconds"].is_number_unsigned()) ? j["BestSurvivalSeconds"].get<uint32_t>() : 0u;
    if (j.contains("SelectedWeaponId") && j["SelectedWeaponId"].is_string() && !j["SelectedWeaponId"].get_ref<const std::string&>().empty()) {
        out.SelectedWeaponId = j["SelectedWeaponId"].get<std::string>();
    } else {
        out.SelectedWeaponId = "weapon_maul_t1";
    }
    if (j.contains("SelectedRuneId") && j["SelectedRuneId"].is_string() && !j["SelectedRuneId"].get_ref<const std::string&>().empty()) {
        out.SelectedRuneId = j["SelectedRuneId"].get<std::string>();
    } else {
        out.SelectedRuneId = "rune_ignite";
    }
    out.NextRunSeed = (j.contains("NextRunSeed") && j["NextRunSeed"].is_number_unsigned()) ? j["NextRunSeed"].get<uint64_t>() : 42ULL;

    out.UnlockedRootRanks.clear();
    if (j.contains("UnlockedRootRanks") && j["UnlockedRootRanks"].is_object()) {
        for (auto it = j["UnlockedRootRanks"].begin(); it != j["UnlockedRootRanks"].end(); ++it) {
            if (it.value().is_number_unsigned()) {
                out.UnlockedRootRanks[it.key()] = it.value().get<uint32_t>();
            }
        }
    }

    out.DiscoveredRunes.clear();
    if (j.contains("DiscoveredRunes") && j["DiscoveredRunes"].is_array()) {
        for (const auto& item : j["DiscoveredRunes"]) {
            if (item.is_string()) {
                out.DiscoveredRunes.push_back(item.get<std::string>());
            }
        }
    }

    out.RescuedCompanions.clear();
    if (j.contains("RescuedCompanions") && j["RescuedCompanions"].is_array()) {
        for (const auto& item : j["RescuedCompanions"]) {
            if (item.is_string()) {
                out.RescuedCompanions.push_back(item.get<std::string>());
            }
        }
    }

    if (j.contains("BusVolumes") && j["BusVolumes"].is_array()) {
        for (size_t i = 0; i < out.BusVolumes.size() && i < j["BusVolumes"].size(); ++i) {
            if (j["BusVolumes"][i].is_number()) {
                out.BusVolumes[i] = j["BusVolumes"][i].get<float>();
            }
        }
    }

    out.Fullscreen = JsonHelper::Get(j, "Fullscreen", false);
    out.VSync = JsonHelper::Get(j, "VSync", true);

    if (j.contains("CustomActionBindings") && !j["CustomActionBindings"].is_null()) {
        out.CustomActionBindings = j["CustomActionBindings"];
    } else {
        out.CustomActionBindings = nlohmann::json::object();
    }

    if (j.contains("ActiveRun")) {
        ActiveRunFromJson(j["ActiveRun"], out.ActiveRun);
    } else {
        out.ActiveRun = ActiveRunSnapshot{};
    }

    return true;
}

static nlohmann::json UserSettingsToJson(const UserSettingsData& s) {
    nlohmann::json j;
    j["SchemaVersion"] = s.SchemaVersion;
    j["BusVolumes"] = s.BusVolumes;
    j["Fullscreen"] = s.Fullscreen;
    j["VSync"] = s.VSync;
    j["PauseOnFocusLoss"] = s.PauseOnFocusLoss;
    j["ControlScheme"] = static_cast<uint8_t>(s.ControlScheme);
    j["KeyboardPreset"] = static_cast<uint8_t>(s.KeyboardPreset);
    j["CustomActionBindings"] = s.CustomActionBindings.is_null() ? nlohmann::json::object() : s.CustomActionBindings;
    j["LastPlayedSlotIndex"] = s.LastPlayedSlotIndex;
    return j;
}

static bool UserSettingsFromJson(const nlohmann::json& j, UserSettingsData& out) {
    if (!j.is_object()) {
        ENGINE_CORE_WARN("SaveManager: UserSettings JSON is not an object");
        return false;
    }
    out.SchemaVersion = JsonHelper::Get(j, "SchemaVersion", 1u);
    if (j.contains("BusVolumes") && j["BusVolumes"].is_array()) {
        for (size_t i = 0; i < out.BusVolumes.size() && i < j["BusVolumes"].size(); ++i) {
            if (j["BusVolumes"][i].is_number()) {
                out.BusVolumes[i] = std::clamp(j["BusVolumes"][i].get<float>(), 0.0f, 1.0f);
            }
        }
    }
    out.Fullscreen = JsonHelper::Get(j, "Fullscreen", false);
    out.VSync = JsonHelper::Get(j, "VSync", true);
    out.PauseOnFocusLoss = JsonHelper::Get(j, "PauseOnFocusLoss", true);

    if (j.contains("ControlScheme") && j["ControlScheme"].is_number_integer()) {
        const int scheme = j["ControlScheme"].get<int>();
        if (scheme >= static_cast<int>(ControlSchemePreference::Auto) &&
            scheme <= static_cast<int>(ControlSchemePreference::Gamepad)) {
            out.ControlScheme = static_cast<ControlSchemePreference>(scheme);
        }
    }
    if (j.contains("KeyboardPreset") && j["KeyboardPreset"].is_number_integer()) {
        const int preset = j["KeyboardPreset"].get<int>();
        if (preset >= static_cast<int>(KeyboardLayoutPreset::TwinStick) &&
            preset <= static_cast<int>(KeyboardLayoutPreset::ClassicSingle)) {
            out.KeyboardPreset = static_cast<KeyboardLayoutPreset>(preset);
        }
    }
    if (j.contains("CustomActionBindings") && !j["CustomActionBindings"].is_null()) {
        out.CustomActionBindings = j["CustomActionBindings"];
    } else {
        out.CustomActionBindings = nlohmann::json::object();
    }
    if (j.contains("LastPlayedSlotIndex") && j["LastPlayedSlotIndex"].is_number_integer()) {
        out.LastPlayedSlotIndex = j["LastPlayedSlotIndex"].get<int32_t>();
    } else {
        out.LastPlayedSlotIndex = -1;
    }
    return true;
}

static bool TryLoadPayload(const std::filesystem::path& path, nlohmann::json& outPayload) {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::exists(path, ec) || !fs::is_regular_file(path, ec)) {
        ENGINE_CORE_DEBUG("SaveManager::TryLoadPayload: Save file not found '{}'", path.string());
        return false;
    }

    std::ifstream inFile(path, std::ios::in | std::ios::binary);
    if (!inFile.is_open()) {
        ENGINE_CORE_ERROR("SaveManager::TryLoadPayload: Failed to open '{}'", path.string());
        return false;
    }

    std::string content((std::istreambuf_iterator<char>(inFile)), std::istreambuf_iterator<char>());
    if (content.empty()) {
        ENGINE_CORE_WARN("SaveManager::TryLoadPayload: Empty save file '{}'", path.string());
        return false;
    }

    nlohmann::json envelope = nlohmann::json::parse(content, nullptr, false);
    if (envelope.is_discarded() || !envelope.is_object()) {
        ENGINE_CORE_WARN("SaveManager::TryLoadPayload: Corrupt JSON in '{}'", path.string());
        return false;
    }

    if (!envelope.contains("CRC32") || !envelope["CRC32"].is_number_unsigned()) {
        ENGINE_CORE_WARN("SaveManager::TryLoadPayload: Missing unsigned 'CRC32' in '{}'", path.string());
        return false;
    }
    if (!envelope.contains("Payload") || !envelope["Payload"].is_object()) {
        ENGINE_CORE_WARN("SaveManager::TryLoadPayload: Missing object 'Payload' in '{}'", path.string());
        return false;
    }

    const uint32_t expectedCrc = envelope["CRC32"].get<uint32_t>();
    const std::string compactPayload = envelope["Payload"].dump();
    const uint32_t actualCrc = Checksum::CRC32(compactPayload);

    if (actualCrc != expectedCrc) {
        ENGINE_CORE_WARN("SaveManager: Checksum mismatch in '{}' (expected: 0x{:08X}, actual: 0x{:08X})",
                         path.string(), expectedCrc, actualCrc);
        return false;
    }

    ENGINE_CORE_DEBUG("SaveManager::TryLoadPayload: Verified '{}' (CRC32: 0x{:08X})", path.string(), actualCrc);
    outPayload = std::move(envelope["Payload"]);
    return true;
}

static bool WritePayloadAtomicWithBackup(const std::string& baseName,
                                         const nlohmann::json& payloadJson,
                                         bool backupCurrentPrimary) {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = SaveManager::GetSaveDirectory();
    if (!fs::exists(saveDir, ec)) {
        fs::create_directories(saveDir, ec);
        if (ec) {
            ENGINE_CORE_ERROR("SaveManager: Failed to create save directory '{}': {}", saveDir.string(), ec.message());
            return false;
        }
    }

    const fs::path primaryPath = saveDir / (baseName + ".json");
    const fs::path tempPath = saveDir / (baseName + ".json.tmp");
    const fs::path backupPath = saveDir / (baseName + ".json.bak");

    const std::string compactPayload = payloadJson.dump();
    const uint32_t crc = Checksum::CRC32(compactPayload);

    nlohmann::json envelope;
    envelope["CRC32"] = crc;
    envelope["Payload"] = payloadJson;

    const std::string envelopeStr = envelope.dump(2);

    {
        std::ofstream outFile(tempPath, std::ios::out | std::ios::trunc | std::ios::binary);
        if (!outFile.is_open()) {
            ENGINE_CORE_ERROR("SaveManager: Failed to open temporary file '{}' for writing", tempPath.string());
            return false;
        }
        outFile.write(envelopeStr.data(), static_cast<std::streamsize>(envelopeStr.size()));
        outFile.flush();
        if (!outFile.good()) {
            ENGINE_CORE_ERROR("SaveManager: Stream write error on '{}'", tempPath.string());
            return false;
        }
    }

    if (backupCurrentPrimary && fs::exists(primaryPath, ec)) {
        const fs::path bakTempPath = saveDir / (baseName + ".json.bak.tmp");
        std::ifstream src(primaryPath, std::ios::in | std::ios::binary);
        std::ofstream dst(bakTempPath, std::ios::out | std::ios::trunc | std::ios::binary);
        bool bakOk = false;
        if (src.is_open() && dst.is_open()) {
            dst << src.rdbuf();
            dst.flush();
            bakOk = dst.good();
        }
        src.close();
        dst.close();
        if (bakOk) {
#ifdef _WIN32
            if (!MoveFileExW(bakTempPath.wstring().c_str(), backupPath.wstring().c_str(),
                             MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                ENGINE_CORE_WARN("SaveManager: MoveFileExW failed for backup '{}' (error: {})",
                                 backupPath.string(), GetLastError());
            }
#else
            fs::rename(bakTempPath, backupPath, ec);
            if (ec) {
                ENGINE_CORE_WARN("SaveManager: Failed to rename backup '{}': {}", backupPath.string(), ec.message());
                ec.clear();
            }
#endif
        } else {
            ENGINE_CORE_WARN("SaveManager: Failed to stage atomic backup file '{}'", bakTempPath.string());
            fs::remove(bakTempPath, ec);
        }
    }

#ifdef _WIN32
    if (!MoveFileExW(tempPath.wstring().c_str(), primaryPath.wstring().c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        ENGINE_CORE_ERROR("SaveManager: MoveFileExW failed to atomically replace '{}' with '{}' (error: {})",
                          primaryPath.string(), tempPath.string(), err);
        return false;
    }
#else
    fs::rename(tempPath, primaryPath, ec);
    if (ec) {
        ENGINE_CORE_ERROR("SaveManager: Failed to rename '{}' to '{}': {}",
                          tempPath.string(), primaryPath.string(), ec.message());
        return false;
    }
#endif

    ENGINE_CORE_INFO("SaveManager: Atomically wrote '{}' (CRC32: 0x{:08X})", primaryPath.string(), crc);
    return true;
}

template <typename DataT, typename FromJsonFn>
static bool LoadWithBackupRecovery(const std::string& baseName,
                                   DataT& outData,
                                   FromJsonFn&& fromJson) {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    const fs::path saveDir = SaveManager::GetSaveDirectory();
    const fs::path primaryPath = saveDir / (baseName + ".json");
    const fs::path backupPath = saveDir / (baseName + ".json.bak");

    nlohmann::json payload;
    if (TryLoadPayload(primaryPath, payload) && fromJson(payload, outData)) {
        return true;
    }

    ENGINE_CORE_WARN("SaveManager: Primary '{}' missing or failed integrity check, trying backup '{}'...",
                     primaryPath.string(), backupPath.string());
    if (TryLoadPayload(backupPath, payload) && fromJson(payload, outData)) {
        ENGINE_CORE_INFO("SaveManager: Recovered '{}' from backup!", baseName);
        WritePayloadAtomicWithBackup(baseName, payload, /*backupCurrentPrimary=*/false);
        return true;
    }
    ENGINE_CORE_ERROR("SaveManager: Failed to load '{}' from both primary and backup", baseName);
    return false;
}

} // namespace

std::filesystem::path SaveManager::GetSaveDirectory(std::string_view appName) {
    if (!s_DirectoryOverride.empty()) {
        return s_DirectoryOverride;
    }

    char* prefPath = SDL_GetPrefPath("UmbralDevs", std::string(appName).c_str());
    if (prefPath) {
        std::filesystem::path p(prefPath);
        SDL_free(prefPath);
        return p;
    }

    ENGINE_CORE_WARN("SaveManager::GetSaveDirectory: SDL_GetPrefPath returned null; falling back to CWD/saves");
    return std::filesystem::current_path() / "saves";
}

void SaveManager::SetSaveDirectoryOverride(const std::filesystem::path& dir) {
    ENGINE_CORE_TRACE_FUNC();
    s_DirectoryOverride = dir;
    ENGINE_CORE_DEBUG("SaveManager: Directory override set to '{}'", dir.string());
}

void SaveManager::ClearSaveDirectoryOverride() {
    ENGINE_CORE_TRACE_FUNC();
    s_DirectoryOverride.clear();
    ENGINE_CORE_DEBUG("SaveManager: Directory override cleared");
}

bool SaveManager::SaveProfileAtomic(uint32_t slotIndex, const PlayerProfileData& data) {
    ENGINE_CORE_TRACE_FUNC();
    return WritePayloadAtomicWithBackup("profile_" + std::to_string(slotIndex), ProfileToJson(data), /*backupCurrentPrimary=*/true);
}

bool SaveManager::LoadProfile(uint32_t slotIndex, PlayerProfileData& outData) {
    ENGINE_CORE_TRACE_FUNC();
    return LoadWithBackupRecovery("profile_" + std::to_string(slotIndex), outData, ProfileFromJson);
}

bool SaveManager::HasProfile(uint32_t slotIndex) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = GetSaveDirectory();
    const std::string baseName = "profile_" + std::to_string(slotIndex);
    return fs::exists(saveDir / (baseName + ".json"), ec) || fs::exists(saveDir / (baseName + ".json.bak"), ec);
}

bool SaveManager::DeleteProfile(uint32_t slotIndex) {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = GetSaveDirectory();
    const std::string baseName = "profile_" + std::to_string(slotIndex);
    bool removedAny = false;
    removedAny |= fs::remove(saveDir / (baseName + ".json"), ec);
    removedAny |= fs::remove(saveDir / (baseName + ".json.bak"), ec);
    removedAny |= fs::remove(saveDir / (baseName + ".json.tmp"), ec);
    ENGINE_CORE_INFO("SaveManager: DeleteProfile slot {} (removedAny={})", slotIndex, removedAny);
    return removedAny;
}

SaveSlotMetadata SaveManager::ReadSlotMetadata(uint32_t slotIndex) {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = GetSaveDirectory();
    const std::string baseName = "profile_" + std::to_string(slotIndex);
    const fs::path primaryPath = saveDir / (baseName + ".json");
    const fs::path backupPath = saveDir / (baseName + ".json.bak");

    SaveSlotMetadata meta;
    meta.SlotIndex = slotIndex;
    meta.ProfileName = "Slot " + std::to_string(slotIndex + 1);

    const bool hasPrimary = fs::exists(primaryPath, ec) && fs::is_regular_file(primaryPath, ec);
    ec.clear();
    const bool hasBackup = fs::exists(backupPath, ec) && fs::is_regular_file(backupPath, ec);
    if (!hasPrimary && !hasBackup) {
        return meta;
    }

    auto populateFromPayload = [&](const nlohmann::json& payload, bool recoveredFromBak) -> bool {
        PlayerProfileData parsed;
        if (!ProfileFromJson(payload, parsed)) {
            return false;
        }
        meta.Exists = true;
        meta.RecoveredFromBackup = recoveredFromBak;
        meta.Corrupt = false;
        if (payload.contains("ProfileName") && payload["ProfileName"].is_string() &&
            !payload["ProfileName"].get_ref<const std::string&>().empty()) {
            meta.ProfileName = parsed.ProfileName;
        }
        meta.LastSavedUnixSec = parsed.LastSavedUnixSec;
        meta.TotalPlaytimeSec = parsed.TotalPlaytimeSec;
        meta.BankedAshes = parsed.BankedAshes;
        meta.TotalRuns = parsed.TotalRuns;
        meta.BestSurvivalSeconds = parsed.BestSurvivalSeconds;
        if (payload.contains("ActiveRun") && payload["ActiveRun"].is_object()) {
            const auto& ar = payload["ActiveRun"];
            meta.HasActiveRun = JsonHelper::Get(ar, "HasActiveRun", false);
            meta.ActiveRunElapsedSec = JsonHelper::Get(ar, "ElapsedSeconds", 0.0f);
            meta.ActiveRunWave = (ar.contains("WaveIndex") && ar["WaveIndex"].is_number_unsigned())
                ? ar["WaveIndex"].get<uint32_t>()
                : 0u;
        }
        return true;
    };

    nlohmann::json payload;
    if (hasPrimary && TryLoadPayload(primaryPath, payload) && populateFromPayload(payload, false)) {
        return meta;
    }
    payload.clear();
    if (hasBackup && TryLoadPayload(backupPath, payload) && populateFromPayload(payload, true)) {
        ENGINE_CORE_WARN("SaveManager::ReadSlotMetadata: Loaded slot {} metadata from backup", slotIndex);
        return meta;
    }

    meta.Exists = true;
    meta.Corrupt = true;
    meta.RecoveredFromBackup = false;
    ENGINE_CORE_ERROR("SaveManager::ReadSlotMetadata: Slot {} primary and backup are both corrupt", slotIndex);
    return meta;
}

std::vector<SaveSlotMetadata> SaveManager::ListSlots(uint32_t maxSlots) {
    ENGINE_CORE_TRACE_FUNC();
    std::vector<SaveSlotMetadata> result;
    result.reserve(maxSlots);
    for (uint32_t i = 0; i < maxSlots; ++i) {
        result.push_back(ReadSlotMetadata(i));
    }
    return result;
}

bool SaveManager::SaveUserSettingsAtomic(const UserSettingsData& data) {
    ENGINE_CORE_TRACE_FUNC();
    return WritePayloadAtomicWithBackup("user_settings", UserSettingsToJson(data), /*backupCurrentPrimary=*/true);
}

bool SaveManager::LoadUserSettings(UserSettingsData& outData) {
    ENGINE_CORE_TRACE_FUNC();
    return LoadWithBackupRecovery("user_settings", outData, UserSettingsFromJson);
}

bool SaveManager::HasUserSettings() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = GetSaveDirectory();
    return fs::exists(saveDir / "user_settings.json", ec) || fs::exists(saveDir / "user_settings.json.bak", ec);
}

bool SaveManager::DeleteUserSettings() {
    ENGINE_CORE_TRACE_FUNC();
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path saveDir = GetSaveDirectory();
    bool removedAny = false;
    removedAny |= fs::remove(saveDir / "user_settings.json", ec);
    removedAny |= fs::remove(saveDir / "user_settings.json.bak", ec);
    removedAny |= fs::remove(saveDir / "user_settings.json.tmp", ec);
    ENGINE_CORE_INFO("SaveManager: DeleteUserSettings (removedAny={})", removedAny);
    return removedAny;
}

void SaveManager::ApplyAudioAndVideoSettings(const PlayerProfileData& data) {
    ENGINE_CORE_TRACE_FUNC();
    for (size_t i = 0; i < data.BusVolumes.size() && i < static_cast<size_t>(AudioBus::Count); ++i) {
        AudioManager::SetBusVolume(static_cast<AudioBus>(i), data.BusVolumes[i]);
    }

    if (Application* app = Application::TryGet(); app && app->IsInitialized()) {
        app->GetWindow().SetFullscreen(data.Fullscreen);
        app->GetWindow().SetVSync(data.VSync);
    }

    if (!data.CustomActionBindings.is_null() && !data.CustomActionBindings.empty()) {
        Input::DeserializeBindingsFromString(data.CustomActionBindings.dump());
    }
    ENGINE_CORE_DEBUG("SaveManager: Applied profile audio/video settings (fullscreen={}, vsync={})",
                      data.Fullscreen, data.VSync);
}

void SaveManager::CaptureAudioAndVideoSettings(PlayerProfileData& outData) {
    ENGINE_CORE_TRACE_FUNC();
    for (size_t i = 0; i < outData.BusVolumes.size() && i < static_cast<size_t>(AudioBus::Count); ++i) {
        outData.BusVolumes[i] = AudioManager::GetBusVolume(static_cast<AudioBus>(i));
    }

    if (Application* app = Application::TryGet(); app && app->IsInitialized()) {
        outData.Fullscreen = app->GetWindow().IsFullscreen();
        outData.VSync = app->GetWindow().IsVSync();
    }

    const std::string bindingsStr = Input::SerializeBindingsToString();
    if (!bindingsStr.empty()) {
        try {
            outData.CustomActionBindings = nlohmann::json::parse(bindingsStr);
        } catch (const nlohmann::json::exception& e) {
            ENGINE_CORE_WARN("SaveManager: Failed to parse serialized action bindings: {}", e.what());
        }
    }
    ENGINE_CORE_DEBUG("SaveManager: Captured profile audio/video settings");
}

void SaveManager::ApplyUserSettings(const UserSettingsData& data) {
    ENGINE_CORE_TRACE_FUNC();
    for (size_t i = 0; i < data.BusVolumes.size() && i < static_cast<size_t>(AudioBus::Count); ++i) {
        AudioManager::SetBusVolume(static_cast<AudioBus>(i), std::clamp(data.BusVolumes[i], 0.0f, 1.0f));
    }

    if (Application* app = Application::TryGet(); app && app->IsInitialized()) {
        app->GetWindow().SetFullscreen(data.Fullscreen);
        app->GetWindow().SetVSync(data.VSync);
    }

    Input::SetPauseOnFocusLossEnabled(data.PauseOnFocusLoss);
    Input::SetControlSchemePreference(data.ControlScheme);
    Input::ApplyKeyboardLayoutPreset(data.KeyboardPreset);

    if (!data.CustomActionBindings.is_null() && !data.CustomActionBindings.empty()) {
        Input::DeserializeBindingsFromString(data.CustomActionBindings.dump());
        Input::BindActionIfUnbound("Pause", {
            .PrimaryKey = SDL_SCANCODE_ESCAPE,
            .PadButton = SDL_GAMEPAD_BUTTON_START
        });
        Input::BindActionIfUnbound("UICancel", {
            .PrimaryKey = SDL_SCANCODE_ESCAPE,
            .PadButton = SDL_GAMEPAD_BUTTON_EAST
        });
    }
    ENGINE_CORE_DEBUG("SaveManager: Applied user settings (scheme={}, preset={}, fullscreen={}, vsync={})",
                      static_cast<int>(data.ControlScheme), static_cast<int>(data.KeyboardPreset),
                      data.Fullscreen, data.VSync);
}

void SaveManager::CaptureUserSettings(UserSettingsData& outData) {
    ENGINE_CORE_TRACE_FUNC();
    for (size_t i = 0; i < outData.BusVolumes.size() && i < static_cast<size_t>(AudioBus::Count); ++i) {
        outData.BusVolumes[i] = AudioManager::GetBusVolume(static_cast<AudioBus>(i));
    }

    if (Application* app = Application::TryGet(); app && app->IsInitialized()) {
        outData.Fullscreen = app->GetWindow().IsFullscreen();
        outData.VSync = app->GetWindow().IsVSync();
    }

    outData.PauseOnFocusLoss = Input::IsPauseOnFocusLossEnabled();
    outData.ControlScheme = Input::GetControlSchemePreference();

    const std::string bindingsStr = Input::SerializeBindingsToString();
    if (!bindingsStr.empty()) {
        try {
            outData.CustomActionBindings = nlohmann::json::parse(bindingsStr);
        } catch (const nlohmann::json::exception& e) {
            ENGINE_CORE_WARN("SaveManager: Failed to parse serialized action bindings: {}", e.what());
        }
    }
    ENGINE_CORE_DEBUG("SaveManager: Captured user settings (scheme={}, fullscreen={}, vsync={})",
                      static_cast<int>(outData.ControlScheme), outData.Fullscreen, outData.VSync);
}

} // namespace Engine
