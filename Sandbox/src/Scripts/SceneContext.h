#ifndef SANDBOX_SCENE_CONTEXT_H
#define SANDBOX_SCENE_CONTEXT_H

#include <Engine/Scene/EntityTag.h>
#include <Engine/Scene/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Scene/Transform.h>

#include <cstdint>
#include <unordered_map>

namespace Sandbox {

/// @brief Per-scene UUID-backed entity/component cache eliminating per-frame O(N) scene scans.
/// All cached UUIDs are validated via Scene::FindGameObjectByUUID() so destroyed or reloaded
/// scenes automatically trigger a fresh lookup without stale pointer risks.
class SceneContext {
public:
    struct CacheEntry {
        uint64_t PlayerUUID = 0;
        uint64_t TorchUUID = 0;
        uint64_t WaveDirectorUUID = 0;
        uint64_t PostProcessUUID = 0;
        uint64_t TerrainUUID = 0;
        uint64_t RadialWheelUUID = 0;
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

    template <typename TTorch>
    [[nodiscard]] static TTorch* GetTorch(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TTorch>(scene, entry.TorchUUID)) {
            return cached;
        }
        if (auto* player = GetPlayer(scene)) {
            if (auto* t = player->GetComponent<TTorch>()) {
                entry.TorchUUID = player->GetUUID();
                return t;
            }
            for (Engine::Transform* child : player->GetTransform()->GetChildren()) {
                if (child && child->GetGameObject() && !child->GetGameObject()->IsPendingDestroy()) {
                    if (auto* t = child->GetGameObject()->GetComponent<TTorch>()) {
                        entry.TorchUUID = child->GetGameObject()->GetUUID();
                        return t;
                    }
                }
            }
        }
        return ResolveComponentScan<TTorch>(scene, entry.TorchUUID);
    }

    template <typename TWaveDirector>
    [[nodiscard]] static TWaveDirector* GetWaveDirector(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TWaveDirector>(scene, entry.WaveDirectorUUID)) {
            return cached;
        }
        return ResolveComponentScan<TWaveDirector>(scene, entry.WaveDirectorUUID);
    }

    template <typename TPostProcess>
    [[nodiscard]] static TPostProcess* GetPostProcess(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TPostProcess>(scene, entry.PostProcessUUID)) {
            return cached;
        }
        return ResolveComponentScan<TPostProcess>(scene, entry.PostProcessUUID);
    }

    template <typename TTerrainChunkMgr>
    [[nodiscard]] static TTerrainChunkMgr* GetTerrainChunkManager(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TTerrainChunkMgr>(scene, entry.TerrainUUID)) {
            return cached;
        }
        return ResolveComponentScan<TTerrainChunkMgr>(scene, entry.TerrainUUID);
    }

    template <typename TRadialWheel>
    [[nodiscard]] static TRadialWheel* GetRadialWheel(Engine::Scene& scene) noexcept {
        auto& entry = GetEntry(scene);
        if (auto* cached = ValidateComponent<TRadialWheel>(scene, entry.RadialWheelUUID)) {
            return cached;
        }
        return ResolveComponentScan<TRadialWheel>(scene, entry.RadialWheelUUID);
    }

    static void Invalidate(const Engine::Scene& scene) noexcept {
        GetRegistry().erase(&scene);
    }

    static void ClearAll() noexcept {
        GetRegistry().clear();
    }

private:
    static std::unordered_map<const Engine::Scene*, CacheEntry>& GetRegistry() {
        static std::unordered_map<const Engine::Scene*, CacheEntry> registry;
        return registry;
    }

    static CacheEntry& GetEntry(const Engine::Scene& scene) {
        return GetRegistry()[&scene];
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
    static TComp* ResolveComponentScan(Engine::Scene& scene, uint64_t& cachedUUID) noexcept {
        for (const auto& goPtr : scene.GetGameObjects()) {
            if (goPtr && !goPtr->IsPendingDestroy()) {
                if (auto* comp = goPtr->GetComponent<TComp>()) {
                    cachedUUID = goPtr->GetUUID();
                    return comp;
                }
            }
        }
        return nullptr;
    }
};

} // namespace Sandbox

#endif // SANDBOX_SCENE_CONTEXT_H
