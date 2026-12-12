#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

void EntityPoolManager::PushRawPoolIndex(std::vector<GameObject*>& vec,
                                         GameObject* instance,
                                         uint32_t GameObject::* indexMember) {
    instance->*indexMember = static_cast<uint32_t>(vec.size());
    vec.push_back(instance);
}

void EntityPoolManager::EraseRawPoolSwapPop(std::vector<GameObject*>& vec,
                                            GameObject* instance,
                                            uint32_t GameObject::* indexMember) noexcept {
    uint32_t idx = instance->*indexMember;
    if (idx == GameObject::kInvalidRegistryIndex || idx >= vec.size() || vec[idx] != instance) {
        idx = GameObject::kInvalidRegistryIndex;
        for (uint32_t i = 0; i < static_cast<uint32_t>(vec.size()); ++i) {
            if (vec[i] == instance) {
                idx = i;
                break;
            }
        }
    }
    if (idx != GameObject::kInvalidRegistryIndex) {
        GameObject* back = vec.back();
        if (idx + 1u != static_cast<uint32_t>(vec.size())) {
            vec[idx] = back;
            if (back) {
                back->*indexMember = idx;
            }
        }
        vec.pop_back();
    }
    instance->*indexMember = GameObject::kInvalidRegistryIndex;
}

void EntityPoolManager::PushInactiveUniqueIndex(std::vector<std::unique_ptr<GameObject>>& storage,
                                                std::unique_ptr<GameObject> owned) {
    if (!owned) {
        return;
    }
    owned->m_PoolInactiveIndex = static_cast<uint32_t>(storage.size());
    storage.push_back(std::move(owned));
}

std::unique_ptr<GameObject> EntityPoolManager::ExtractInactiveUniqueByIndex(
    std::vector<std::unique_ptr<GameObject>>& storage,
    GameObject* target) noexcept {
    if (!target) {
        return nullptr;
    }
    uint32_t idx = target->m_PoolInactiveIndex;
    if (idx == GameObject::kInvalidRegistryIndex || idx >= storage.size() || storage[idx].get() != target) {
        idx = GameObject::kInvalidRegistryIndex;
        for (size_t i = storage.size(); i > 0; --i) {
            if (storage[i - 1].get() == target) {
                idx = static_cast<uint32_t>(i - 1);
                break;
            }
        }
    }
    std::unique_ptr<GameObject> owned;
    if (idx != GameObject::kInvalidRegistryIndex) {
        owned = std::move(storage[idx]);
        if (idx + 1u != static_cast<uint32_t>(storage.size())) {
            storage[idx] = std::move(storage.back());
            if (storage[idx]) {
                storage[idx]->m_PoolInactiveIndex = idx;
            }
        }
        storage.pop_back();
    }
    target->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
    return owned;
}

size_t EntityPoolManager::TransparentStringHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

size_t EntityPoolManager::TransparentStringHash::operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
}

EntityPoolManager::EntityPoolManager(Scene* scene)
    : m_Scene(scene) {
    ENGINE_CORE_TRACE_FUNC();
    m_TempChildrenScratch.reserve(64);
}

EntityPoolManager::PoolHandle EntityPoolManager::GetOrCreateHandle(std::string_view poolKey) {
    if (poolKey.empty()) {
        ENGINE_CORE_WARN("EntityPoolManager::GetOrCreateHandle: Empty pool key");
        return kInvalidPoolHandle;
    }
    if (auto it = m_PoolNameToHandle.find(poolKey); it != m_PoolNameToHandle.end()) {
        return it->second;
    }
    const PoolHandle handle = static_cast<PoolHandle>(m_Pools.size());
    EntityPool pool;
    pool.key = std::string(poolKey);
    m_PoolNameToHandle.emplace(pool.key, handle);
    m_Pools.push_back(std::move(pool));
    ENGINE_CORE_DEBUG("EntityPoolManager: Created pool '{}' (handle={})", m_Pools[handle].key, handle);
    return handle;
}

EntityPoolManager::PoolHandle EntityPoolManager::FindHandle(std::string_view poolKey) const noexcept {
    if (poolKey.empty()) {
        return kInvalidPoolHandle;
    }
    if (auto it = m_PoolNameToHandle.find(poolKey); it != m_PoolNameToHandle.end()) {
        return it->second;
    }
    return kInvalidPoolHandle;
}

std::string_view EntityPoolManager::GetPoolKey(PoolHandle handle) const noexcept {
    if (handle < m_Pools.size()) {
        return m_Pools[handle].key;
    }
    return {};
}

void EntityPoolManager::PropagatePoolTree(GameObject* root, bool isAcquire) {
    if (!root) return;
    if (isAcquire) {
        root->OnPoolAcquire();
    } else {
        root->OnPoolRelease();
    }
    if (auto* transform = root->GetTransform()) {
        if (isAcquire) {
            transform->SnapshotPrevious();
        }
        transform->ForEachChildBuffered(m_TempChildrenScratch, [this, isAcquire](Transform* child) {
            if (auto* childGo = child->GetGameObject()) {
                PropagatePoolTree(childGo, isAcquire);
            }
        });
    }
}

void EntityPoolManager::PropagatePoolAcquire(GameObject* root) {
    PropagatePoolTree(root, true);
}

void EntityPoolManager::PropagatePoolRelease(GameObject* root) {
    PropagatePoolTree(root, false);
}

void EntityPoolManager::PrewarmPool(std::string_view poolKey, const Prefab& prefab, uint32_t count) {
    PrewarmPool(GetOrCreateHandle(poolKey), prefab, count);
}

void EntityPoolManager::PrewarmPool(PoolHandle handle, const Prefab& prefab, uint32_t count) {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_Scene || handle >= m_Pools.size()) {
        ENGINE_CORE_WARN("EntityPoolManager::PrewarmPool: Invalid scene or pool handle {} (pools={})", handle, m_Pools.size());
        return;
    }
    m_Scene->AssertMainThreadAffinity("EntityPoolManager::PrewarmPool");
    {
        auto& pool = m_Pools[handle];
        pool.freeList.reserve(pool.freeList.size() + count);
        pool.allInstances.reserve(pool.allInstances.size() + count);
        pool.inactiveStorage.reserve(pool.inactiveStorage.size() + count);
    }

    uint32_t spawned = 0;
    for (uint32_t i = 0; i < count; ++i) {
        GameObject* instance = m_Scene->InstantiatePrefab(prefab, glm::vec3(0.0f));
        if (instance) {
            instance->SetPoolId(handle);
            instance->SetInFreeList(true);
            instance->SetActive(false);
            PropagatePoolRelease(instance);
            if (!instance->IsPendingDestroy() && !instance->IsDestroyed()) {
                auto owned = m_Scene->ExtractEntityForPool(instance);
                auto& pool = m_Pools[handle];
                PushInactiveUniqueIndex(pool.inactiveStorage, std::move(owned));
                PushRawPoolIndex(pool.freeList, instance, &GameObject::m_PoolFreeIndex);
                PushRawPoolIndex(pool.allInstances, instance, &GameObject::m_PoolAllIndex);
                ++spawned;
            } else {
                instance->SetInFreeList(false);
                ENGINE_CORE_WARN("EntityPoolManager::PrewarmPool('{}'): Instance destroyed during prewarm release at index {}",
                                 m_Pools[handle].key, i);
            }
        } else {
            ENGINE_CORE_WARN("EntityPoolManager::PrewarmPool('{}'): Failed to instantiate prefab at index {}",
                             m_Pools[handle].key, i);
        }
    }
    const size_t totalCount = m_Pools[handle].allInstances.size();
    ENGINE_CORE_INFO("EntityPoolManager::PrewarmPool('{}'): Prewarmed {}/{} instance(s) (total={})",
                     m_Pools[handle].key, spawned, count, totalCount);
}

GameObject* EntityPoolManager::AcquirePooled(std::string_view poolKey, const Prefab& prefab, const glm::vec3& worldPos) {
    return AcquirePooled(GetOrCreateHandle(poolKey), prefab, worldPos);
}

GameObject* EntityPoolManager::AcquirePooled(PoolHandle handle, const Prefab& prefab, const glm::vec3& worldPos) {
    if (!m_Scene || handle >= m_Pools.size()) {
        ENGINE_CORE_ERROR("EntityPoolManager::AcquirePooled: Invalid scene or pool handle {} (pools={})", handle, m_Pools.size());
        return nullptr;
    }
    m_Scene->AssertMainThreadAffinity("EntityPoolManager::AcquirePooled");
    GameObject* instance = nullptr;

    {
        auto& pool = m_Pools[handle];
        while (!pool.freeList.empty()) {
            GameObject* candidate = pool.freeList.back();
            pool.freeList.pop_back();
            if (candidate) {
                candidate->m_PoolFreeIndex = GameObject::kInvalidRegistryIndex;
                candidate->SetInFreeList(false);
                if (!candidate->IsPendingDestroy()) {
                    instance = candidate;
                    if (auto owned = ExtractInactiveUniqueByIndex(pool.inactiveStorage, candidate)) {
                        m_Scene->ReattachEntityFromPool(std::move(owned));
                    }
                    break;
                }
            }
        }
    }

    if (!instance) {
        instance = m_Scene->InstantiatePrefab(prefab, worldPos);
        if (instance) {
            if (instance->IsPendingDestroy() || instance->IsDestroyed()) {
                ENGINE_CORE_ERROR("EntityPoolManager::AcquirePooled('{}'): Fallback instance destroyed immediately",
                                  m_Pools[handle].key);
                return nullptr;
            }
            instance->SetPoolId(handle);
            PushRawPoolIndex(m_Pools[handle].allInstances, instance, &GameObject::m_PoolAllIndex);
            ENGINE_CORE_DEBUG("EntityPoolManager::AcquirePooled('{}'): Pool empty; spawned new instance UUID {}",
                              m_Pools[handle].key, instance->GetUUID());
        } else {
            ENGINE_CORE_ERROR("EntityPoolManager::AcquirePooled('{}'): Failed to instantiate fallback prefab",
                              m_Pools[handle].key);
            return nullptr;
        }
    } else {
        if (auto* transform = instance->GetTransform()) {
            transform->position = worldPos;
            transform->SnapshotPrevious();
            transform->SetDirty();
        }
    }

    PropagatePoolAcquire(instance);
    if (!instance->IsActive() && !instance->IsInFreeList() && !instance->IsPendingDestroy()) {
        instance->SetActive(true);
    }

    return instance;
}

void EntityPoolManager::ReleaseToPool(std::string_view poolKey, GameObject* instance) {
    ReleaseToPool(FindHandle(poolKey), instance);
}

void EntityPoolManager::ReleaseToPool(PoolHandle handle, GameObject* instance) {
    if (m_Scene) {
        m_Scene->AssertMainThreadAffinity("EntityPoolManager::ReleaseToPool");
    }
    if (!instance) {
        ENGINE_CORE_WARN("EntityPoolManager::ReleaseToPool: Attempted to release null instance");
        return;
    }
    if (instance->IsInFreeList() || instance->IsPendingDestroy()) {
        return;
    }
    if (!instance->IsPooled()) {
        ENGINE_CORE_WARN("EntityPoolManager::ReleaseToPool: Instance '{}' (UUID={}) is not pooled",
                         instance->GetName(), instance->GetUUID());
        return;
    }

    const PoolHandle actualHandle = instance->GetPoolId();
    if (handle != kInvalidPoolHandle && actualHandle != handle) {
        ENGINE_CORE_WARN("EntityPoolManager::ReleaseToPool: Handle mismatch ({} vs {}); releasing to assigned pool", handle, actualHandle);
    }
    if (actualHandle >= m_Pools.size()) {
        ENGINE_CORE_ERROR("EntityPoolManager::ReleaseToPool: Out-of-range pool handle {} (pools={})", actualHandle, m_Pools.size());
        return;
    }

    // Detach from runtime parent so parent destruction does not destroy/disable pooled instance
    if (auto* transform = instance->GetTransform()) {
        if (transform->GetParent() != nullptr) {
            transform->SetParent(nullptr, /*keepWorldTransform=*/false);
        }
    }

    instance->SetInFreeList(true);
    instance->SetActive(false);
    PropagatePoolRelease(instance);

    if (instance->IsPendingDestroy() || instance->IsDestroyed()) {
        instance->SetInFreeList(false);
        ENGINE_CORE_DEBUG("EntityPoolManager::ReleaseToPool: Instance '{}' (UUID={}) destroyed during release",
                          instance->GetName(), instance->GetUUID());
        return;
    }

    auto& pool = m_Pools[actualHandle];
    if (instance->m_PoolAllIndex == GameObject::kInvalidRegistryIndex) {
        PushRawPoolIndex(pool.allInstances, instance, &GameObject::m_PoolAllIndex);
    }
    if (m_Scene) {
        if (auto owned = m_Scene->ExtractEntityForPool(instance)) {
            PushInactiveUniqueIndex(pool.inactiveStorage, std::move(owned));
        }
    }
    PushRawPoolIndex(pool.freeList, instance, &GameObject::m_PoolFreeIndex);
    ENGINE_CORE_TRACE("EntityPoolManager::ReleaseToPool('{}'): Released UUID {} (free={}, total={})",
                      pool.key, instance->GetUUID(), pool.freeList.size(), pool.allInstances.size());
}

void EntityPoolManager::ReleaseToPool(GameObject* instance) {
    if (instance && instance->IsPooled()) {
        ReleaseToPool(instance->GetPoolId(), instance);
    }
}

size_t EntityPoolManager::GetPoolFreeCount(std::string_view poolKey) const noexcept {
    return GetPoolFreeCount(FindHandle(poolKey));
}

size_t EntityPoolManager::GetPoolFreeCount(PoolHandle handle) const noexcept {
    if (handle >= m_Pools.size()) return 0;
    return m_Pools[handle].freeList.size();
}

size_t EntityPoolManager::GetPoolTotalCount(std::string_view poolKey) const noexcept {
    return GetPoolTotalCount(FindHandle(poolKey));
}

size_t EntityPoolManager::GetPoolTotalCount(PoolHandle handle) const noexcept {
    if (handle >= m_Pools.size()) return 0;
    return m_Pools[handle].allInstances.size();
}

size_t EntityPoolManager::GetTempChildrenScratchCapacity() const noexcept {
    return m_TempChildrenScratch.capacity();
}

void EntityPoolManager::ClearPool(std::string_view poolKey) {
    ClearPool(FindHandle(poolKey));
}

void EntityPoolManager::ClearPool(PoolHandle handle) {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_Scene || handle >= m_Pools.size()) {
        ENGINE_CORE_DEBUG("EntityPoolManager::ClearPool: Pool handle {} not found or scene null", handle);
        return;
    }
    m_Scene->AssertMainThreadAffinity("EntityPoolManager::ClearPool");

    auto& pool = m_Pools[handle];
    if (pool.allInstances.empty() && pool.inactiveStorage.empty()) return;

    ENGINE_CORE_INFO("EntityPoolManager::ClearPool('{}'): Destroying {} pooled instance(s)",
                     pool.key, pool.allInstances.size());
    auto instances = std::move(pool.allInstances);
    auto storage = std::move(pool.inactiveStorage);
    pool.freeList.clear();
    pool.allInstances.clear();
    pool.inactiveStorage.clear();

    for (auto& owned : storage) {
        if (owned) {
            owned->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
            m_Scene->ReattachEntityFromPool(std::move(owned));
        }
    }
    Scene::ScopedIterationGuard guard(*m_Scene);
    for (auto* instance : instances) {
        if (instance) {
            instance->m_PoolFreeIndex = GameObject::kInvalidRegistryIndex;
            instance->m_PoolAllIndex = GameObject::kInvalidRegistryIndex;
            instance->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
            if (!instance->IsPendingDestroy()) {
                instance->SetPoolId(GameObject::kInvalidPoolId);
                instance->SetInFreeList(false);
                m_Scene->DestroyGameObject(instance);
            }
        }
    }
}

void EntityPoolManager::ClearAllPools() {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_Scene) return;
    m_Scene->AssertMainThreadAffinity("EntityPoolManager::ClearAllPools");
    if (!m_Pools.empty()) {
        ENGINE_CORE_INFO("EntityPoolManager::ClearAllPools: Clearing {} pool(s)", m_Pools.size());
    }
    auto pools = std::move(m_Pools);
    m_Pools.clear();
    m_PoolNameToHandle.clear();

    Scene::ScopedIterationGuard guard(*m_Scene);
    for (auto& pool : pools) {
        for (auto& owned : pool.inactiveStorage) {
            if (owned) {
                owned->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
                m_Scene->ReattachEntityFromPool(std::move(owned));
            }
        }
        for (auto* instance : pool.allInstances) {
            if (instance) {
                instance->m_PoolFreeIndex = GameObject::kInvalidRegistryIndex;
                instance->m_PoolAllIndex = GameObject::kInvalidRegistryIndex;
                instance->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
                if (!instance->IsPendingDestroy()) {
                    instance->SetPoolId(GameObject::kInvalidPoolId);
                    instance->SetInFreeList(false);
                    m_Scene->DestroyGameObject(instance);
                }
            }
        }
    }
}

void EntityPoolManager::OnGameObjectDestroyed(GameObject* instance) {
    if (!instance || !instance->IsPooled()) return;
    const PoolHandle handle = instance->GetPoolId();
    ENGINE_CORE_DEBUG("EntityPoolManager::OnGameObjectDestroyed: Detaching pooled '{}' (UUID={}) from pool handle {}",
                      instance->GetName(), instance->GetUUID(), handle);
    std::unique_ptr<GameObject> owned;
    if (handle < m_Pools.size()) {
        auto& pool = m_Pools[handle];
        EraseRawPoolSwapPop(pool.freeList, instance, &GameObject::m_PoolFreeIndex);
        EraseRawPoolSwapPop(pool.allInstances, instance, &GameObject::m_PoolAllIndex);
        owned = ExtractInactiveUniqueByIndex(pool.inactiveStorage, instance);
    }
    instance->m_PoolFreeIndex = GameObject::kInvalidRegistryIndex;
    instance->m_PoolAllIndex = GameObject::kInvalidRegistryIndex;
    instance->m_PoolInactiveIndex = GameObject::kInvalidRegistryIndex;
    instance->SetPoolId(GameObject::kInvalidPoolId);
    instance->SetInFreeList(false);
    if (owned && m_Scene) {
        m_Scene->TransferPooledEntityOwnershipForDestroy(std::move(owned));
    }
}

void EntityPoolManager::ForEachInactiveEntity(const std::function<void(GameObject*)>& callback) const {
    if (!callback) return;
    for (const auto& pool : m_Pools) {
        for (const auto& owned : pool.inactiveStorage) {
            if (owned) {
                callback(owned.get());
            }
        }
    }
}

} // namespace Engine
