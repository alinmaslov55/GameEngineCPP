#include "Scripts/Utils/SceneContext.h"

#include <Engine/Core/Time.h>
#include <Engine/Scene/ECS/EntityTag.h>

#include <algorithm>

namespace Sandbox {

Engine::GameObject* SceneContext::GetPlayer(Engine::Scene& scene) noexcept {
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

bool SceneContext::TryGetPlayerPosXZ(Engine::Scene& scene, glm::vec2& outPosXZ) noexcept {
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

void SceneContext::RegisterStation(const Engine::Scene& scene, SanctuaryStationComponent* station) {
    if (!station) return;
    auto& stations = GetEntry(scene).Stations;
    if (std::find(stations.begin(), stations.end(), station) == stations.end()) {
        stations.push_back(station);
    }
}

void SceneContext::UnregisterStation(const Engine::Scene& scene, SanctuaryStationComponent* station) noexcept {
    if (!station) return;
    auto& reg = GetRegistry();
    const auto it = reg.find(&scene);
    if (it == reg.end()) return;
    auto& stations = it->second.Stations;
    stations.erase(std::remove(stations.begin(), stations.end(), station), stations.end());
}

const std::vector<SanctuaryStationComponent*>& SceneContext::GetStations(const Engine::Scene& scene) noexcept {
    return GetEntry(scene).Stations;
}

void SceneContext::Invalidate(const Engine::Scene& scene) noexcept {
    if (GetLastScenePtr() == &scene) {
        GetLastScenePtr() = nullptr;
        GetLastEntryPtr() = nullptr;
    }
    GetRegistry().erase(&scene);
}

void SceneContext::ClearAll() noexcept {
    GetLastScenePtr() = nullptr;
    GetLastEntryPtr() = nullptr;
    GetRegistry().clear();
}

std::unordered_map<const Engine::Scene*, SceneContext::CacheEntry>& SceneContext::GetRegistry() {
    static std::unordered_map<const Engine::Scene*, CacheEntry> registry;
    return registry;
}

const Engine::Scene*& SceneContext::GetLastScenePtr() noexcept {
    static const Engine::Scene* s_LastScene = nullptr;
    return s_LastScene;
}

SceneContext::CacheEntry*& SceneContext::GetLastEntryPtr() noexcept {
    static CacheEntry* s_LastEntry = nullptr;
    return s_LastEntry;
}

SceneContext::CacheEntry& SceneContext::GetEntry(const Engine::Scene& scene) {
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

} // namespace Sandbox
