#ifndef SANDBOX_SCENE_CONTEXT_H
#define SANDBOX_SCENE_CONTEXT_H

#include <Engine/Core/Time.h>
#include <Engine/Scene/EntityTag.h>
#include <Engine/Scene/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/Transform.h>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Sandbox {

class SanctuaryStationComponent;

/// @brief Per-scene UUID-backed entity/component cache eliminating per-frame O(N) scene scans.
/// All cached UUIDs are validated via Scene::FindGameObjectByUUID() so destroyed or reloaded
/// scenes automatically trigger a fresh lookup without stale pointer risks.
class SceneContext {
public:
    struct CacheEntry {
        uint64_t SceneInstanceId = 0;
        uint64_t PlayerUUID = 0;
        uint64_t TorchUUID = 0;
        uint64_t WaveDirectorUUID = 0;
        uint64_t PostProcessUUID = 0;
        uint64_t TerrainUUID = 0;
        uint64_t RadialWheelUUID = 0;

        size_t TorchMissEntityCount = ~size_t(0);
        size_t WaveDirectorMissEntityCount = ~size_t(0);
        size_t PostProcessMissEntityCount = ~size_t(0);
        size_t TerrainMissEntityCount = ~size_t(0);
        size_t RadialWheelMissEntityCount = ~size_t(0);

        uint64_t PlayerPosFrameTick = ~0ULL;
        uint64_t PlayerPosTimeFrame = ~0ULL;
        glm::vec2 CachedPlayerPosXZ{ 0.0f };
        bool HasCachedPlayerPos = false;

        std::vector<SanctuaryStationComponent*> Stations;
    };

    [[nodiscard]] static Engine::GameObject* GetPlayer(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (entry.PlayerUUID != 0) {
            if (auto* go = scene.FindGameObjectByUUID(entry.PlayerUUID)) {
                if (!go->IsPendingDestroy() && go->GetTag() == Engine::EntityTag::Player) {
                    return go;
                }
            }
            entry.PlayerUUID = 0;
        }
        if (auto* player = scene.FindFirstGameObjectWithTag(Engine::EntityTag::Player)) {
            entry.PlayerUUID = player->GetUUID();
            return player;
        }
        return nullptr;
    }

    [[nodiscard]] static bool TryGetPlayerPosXZ(Engine::Scene& scene, glm::vec2& outPosXZ) noexcept {
        auto& entry = GetEntry(scene);
        const uint64_t tick = scene.GetFrameTick();
        const uint64_t timeFrame = Engine::Time::GetFrameCount();
        if (tick > 0 && entry.HasCachedPlayerPos &&
            entry.PlayerPosFrameTick == tick && entry.PlayerPosTimeFrame == timeFrame) {
            outPosXZ = entry.CachedPlayerPosXZ;
            return true;
        }
        if (auto* player = GetPlayer(scene); player && player->GetTransform()) {
            const glm::vec3 p = player->GetTransform()->GetWorldPosition();
            outPosXZ = { p.x, p.z };
            entry.CachedPlayerPosXZ = outPosXZ;
            entry.PlayerPosFrameTick = tick;
            entry.PlayerPosTimeFrame = timeFrame;
            entry.HasCachedPlayerPos = true;
            return true;
        }
        entry.HasCachedPlayerPos = false;
        return false;
    }

    template <typename TTorch>
    [[nodiscard]] static TTorch* GetTorch(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TTorch>(scene, entry.TorchUUID)) {
            return cached;
        }
        if (auto* player = GetPlayer(scene)) {
            if (auto* t = player->GetComponent<TTorch>()) {
                entry.TorchUUID = player->GetUUID();
                entry.TorchMissEntityCount = ~size_t(0);
                return t;
            }
            for (Engine::Transform* child = player->GetTransform()->GetFirstChild();
                 child != nullptr;
                 child = child->GetNextSibling()) {
                if (child->GetGameObject() && !child->GetGameObject()->IsPendingDestroy()) {
                    if (auto* t = child->GetGameObject()->GetComponent<TTorch>()) {
                        entry.TorchUUID = child->GetGameObject()->GetUUID();
                        entry.TorchMissEntityCount = ~size_t(0);
                        return t;
                    }
                }
            }
        }
        return ResolveComponentScan<TTorch>(scene, entry.TorchUUID, entry.TorchMissEntityCount);
    }

    template <typename TWaveDirector>
    [[nodiscard]] static TWaveDirector* GetWaveDirector(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TWaveDirector>(scene, entry.WaveDirectorUUID)) {
            return cached;
        }
        return ResolveComponentScan<TWaveDirector>(scene, entry.WaveDirectorUUID, entry.WaveDirectorMissEntityCount);
    }

    template <typename TPostProcess>
    [[nodiscard]] static TPostProcess* GetPostProcess(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TPostProcess>(scene, entry.PostProcessUUID)) {
            return cached;
        }
        return ResolveComponentScan<TPostProcess>(scene, entry.PostProcessUUID, entry.PostProcessMissEntityCount);
    }

    template <typename TTerrainChunkMgr>
    [[nodiscard]] static TTerrainChunkMgr* GetTerrainChunkManager(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TTerrainChunkMgr>(scene, entry.TerrainUUID)) {
            return cached;
        }
        return ResolveComponentScan<TTerrainChunkMgr>(scene, entry.TerrainUUID, entry.TerrainMissEntityCount);
    }

    template <typename TRadialWheel>
    [[nodiscard]] static TRadialWheel* GetRadialWheel(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TRadialWheel>(scene, entry.RadialWheelUUID)) {
            return cached;
        }
        return ResolveComponentScan<TRadialWheel>(scene, entry.RadialWheelUUID, entry.RadialWheelMissEntityCount);
    }

    static void RegisterStation(const Engine::Scene& scene, SanctuaryStationComponent* station) {
        if (!station) return;
        auto& stations = GetEntry(scene).Stations;
        if (std::find(stations.begin(), stations.end(), station) == stations.end()) {
            stations.push_back(station);
        }
    }

    static void UnregisterStation(const Engine::Scene& scene, SanctuaryStationComponent* station) noexcept {
        if (!station) return;
        auto& reg = GetRegistry();
        const auto it = reg.find(&scene);
        if (it == reg.end()) return;
        auto& stations = it->second.Stations;
        stations.erase(std::remove(stations.begin(), stations.end(), station), stations.end());
    }

    [[nodiscard]] static const std::vector<SanctuaryStationComponent*>& GetStations(const Engine::Scene& scene) noexcept {
        return GetEntry(scene).Stations;
    }

    static void Invalidate(const Engine::Scene& scene) noexcept {
        if (GetLastScenePtr() == &scene) {
            GetLastScenePtr() = nullptr;
            GetLastEntryPtr() = nullptr;
        }
        GetRegistry().erase(&scene);
    }

    static void ClearAll() noexcept {
        GetLastScenePtr() = nullptr;
        GetLastEntryPtr() = nullptr;
        GetRegistry().clear();
    }

private:
    static std::unordered_map<const Engine::Scene*, CacheEntry>& GetRegistry() {
        static std::unordered_map<const Engine::Scene*, CacheEntry> registry;
        return registry;
    }

    static const Engine::Scene*& GetLastScenePtr() noexcept {
        static const Engine::Scene* s_LastScene = nullptr;
        return s_LastScene;
    }

    static CacheEntry*& GetLastEntryPtr() noexcept {
        static CacheEntry* s_LastEntry = nullptr;
        return s_LastEntry;
    }

    static CacheEntry& GetEntry(const Engine::Scene& scene) {
        const uint64_t instanceId = scene.GetInstanceId();
        if (GetLastScenePtr() == &scene && GetLastEntryPtr() != nullptr &&
            GetLastEntryPtr()->SceneInstanceId == instanceId) {
            return *GetLastEntryPtr();
        }
        CacheEntry& entry = GetRegistry()[&scene];
        if (entry.SceneInstanceId != instanceId) {
            entry = CacheEntry{};
            entry.SceneInstanceId = instanceId;
        }
        GetLastScenePtr() = &scene;
        GetLastEntryPtr() = &entry;
        return entry;
    }

    template <typename TComp>
    static TComp* ValidateComponent(Engine::Scene& scene, uint64_t& cachedUUID) noexcept {
        if (cachedUUID == 0) {
            return nullptr;
        }
        if (auto* go = scene.FindGameObjectByUUID(cachedUUID)) {
            if (!go->IsPendingDestroy()) {
                if (auto* comp = go->GetComponent<TComp>()) {
                    return comp;
                }
            }
        }
        cachedUUID = 0;
        return nullptr;
    }

    template <typename TComp>
    static TComp* ResolveComponentScan(Engine::Scene& scene,
                                       uint64_t& cachedUUID,
                                       size_t& missEntityCount) noexcept {
        const size_t entityCount = scene.GetGameObjects().size();
        if (missEntityCount == entityCount) {
            return nullptr;
        }
        for (const auto& goPtr : scene.GetGameObjects()) {
            if (goPtr && !goPtr->IsPendingDestroy()) {
                if (auto* comp = goPtr->GetComponent<TComp>()) {
                    cachedUUID = goPtr->GetUUID();
                    missEntityCount = ~size_t(0);
                    return comp;
                }
            }
        }
        missEntityCount = entityCount;
        return nullptr;
    }
};

} // namespace Sandbox

#endif // SANDBOX_SCENE_CONTEXT_H
