#ifndef SCENE_ENTITYPOOLMANAGER_H
#define SCENE_ENTITYPOOLMANAGER_H

#include "Engine/Scene/ECS/GameObject.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <glm/vec3.hpp>

namespace Engine {

class Scene;
class Prefab;
class Transform;

/// @brief Dedicated handle-based object pool manager for high-frequency GameObject prewarming,
/// acquisition, and release with separate inactive storage and O(1) tracking.
class EntityPoolManager {
public:
    using PoolHandle = uint32_t;
    static constexpr PoolHandle kInvalidPoolHandle = UINT32_MAX;

    explicit EntityPoolManager(Scene* scene);
    ~EntityPoolManager() = default;

    EntityPoolManager(const EntityPoolManager&) = delete;
    EntityPoolManager& operator=(const EntityPoolManager&) = delete;
    EntityPoolManager(EntityPoolManager&&) noexcept = default;
    EntityPoolManager& operator=(EntityPoolManager&&) noexcept = default;

    [[nodiscard]] PoolHandle GetOrCreateHandle(std::string_view poolKey);
    [[nodiscard]] PoolHandle FindHandle(std::string_view poolKey) const noexcept;
    [[nodiscard]] std::string_view GetPoolKey(PoolHandle handle) const noexcept;

    void PrewarmPool(PoolHandle handle, const Prefab& prefab, uint32_t count);
    void PrewarmPool(std::string_view poolKey, const Prefab& prefab, uint32_t count);

    GameObject* AcquirePooled(PoolHandle handle, const Prefab& prefab, const glm::vec3& worldPos = glm::vec3(0.0f));
    GameObject* AcquirePooled(std::string_view poolKey, const Prefab& prefab, const glm::vec3& worldPos = glm::vec3(0.0f));

    void ReleaseToPool(PoolHandle handle, GameObject* instance);
    void ReleaseToPool(std::string_view poolKey, GameObject* instance);
    void ReleaseToPool(GameObject* instance);

    void PropagatePoolAcquire(GameObject* root);
    void PropagatePoolRelease(GameObject* root);

    [[nodiscard]] size_t GetPoolFreeCount(PoolHandle handle) const noexcept;
    [[nodiscard]] size_t GetPoolFreeCount(std::string_view poolKey) const noexcept;
    [[nodiscard]] size_t GetPoolTotalCount(PoolHandle handle) const noexcept;
    [[nodiscard]] size_t GetPoolTotalCount(std::string_view poolKey) const noexcept;
    [[nodiscard]] size_t GetTempChildrenScratchCapacity() const noexcept;

    void ClearPool(PoolHandle handle);
    void ClearPool(std::string_view poolKey);
    void ClearAllPools();
    void OnGameObjectDestroyed(GameObject* instance);
    void ForEachInactiveEntity(const std::function<void(GameObject*)>& callback) const;

private:
    struct TransparentStringHash {
        using is_transparent = void;
        size_t operator()(std::string_view sv) const noexcept;
        size_t operator()(const std::string& s) const noexcept;
    };

    void PropagatePoolTree(GameObject* root, bool isAcquire);

    struct EntityPool {
        std::string key;
        std::vector<GameObject*> freeList;
        std::vector<GameObject*> allInstances;
        std::vector<std::unique_ptr<GameObject>> inactiveStorage;
    };

    static void PushRawPoolIndex(std::vector<GameObject*>& vec,
                                 GameObject* instance,
                                 uint32_t GameObject::* indexMember);
    static void EraseRawPoolSwapPop(std::vector<GameObject*>& vec,
                                    GameObject* instance,
                                    uint32_t GameObject::* indexMember) noexcept;
    static void PushInactiveUniqueIndex(std::vector<std::unique_ptr<GameObject>>& storage,
                                        std::unique_ptr<GameObject> owned);
    static std::unique_ptr<GameObject> ExtractInactiveUniqueByIndex(std::vector<std::unique_ptr<GameObject>>& storage,
                                                                    GameObject* target) noexcept;

    Scene* m_Scene{ nullptr };
    std::vector<EntityPool> m_Pools;
    std::unordered_map<std::string, PoolHandle, TransparentStringHash, std::equal_to<>> m_PoolNameToHandle;
    std::vector<Transform*> m_TempChildrenScratch;
};

} // namespace Engine

#endif // SCENE_ENTITYPOOLMANAGER_H
