#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

size_t EntityPoolManager::TransparentStringHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

size_t EntityPoolManager::TransparentStringHash::operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
}

EntityPoolManager::EntityPoolManager(Scene* scene)
    : m_Scene(scene) {
    m_TempChildrenScratch.reserve(64);
}

EntityPoolManager::PoolHandle EntityPoolManager::GetOrCreateHandle(std::string_view poolKey) {
    if (poolKey.empty()) {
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
    if (!m_Scene || handle >= m_Pools.size()) {
        ENGINE_CORE_WARN("EntityPoolManager::PrewarmPool: Invalid scene or pool handle");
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
                if (owned) {
                    pool.inactiveStorage.push_back(std::move(owned));
                }
                pool.freeList.push_back(instance);
                pool.allInstances.push_back(instance);
                ++spawned;
            } else {
                instance->SetInFreeList(false);
            }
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
        ENGINE_CORE_ERROR("EntityPoolManager::AcquirePooled: Invalid scene or pool handle");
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
                candidate->SetInFreeList(false);
                if (!candidate->IsPendingDestroy()) {
                    instance = candidate;
                    for (size_t i = pool.inactiveStorage.size(); i > 0; --i) {
                        if (pool.inactiveStorage[i - 1].get() == candidate) {
                            auto owned = std::move(pool.inactiveStorage[i - 1]);
                            if (i - 1 != pool.inactiveStorage.size() - 1) {
                                pool.inactiveStorage[i - 1] = std::move(pool.inactiveStorage.back());
                            }
                            pool.inactiveStorage.pop_back();
                            m_Scene->ReattachEntityFromPool(std::move(owned));
                            break;
                        }
                    }
                    break;
                }
            }
        }
    }

    if (!instance) {
        instance = m_Scene->InstantiatePrefab(prefab, worldPos);
        if (instance) {
            instance->SetPoolId(handle);
            m_Pools[handle].allInstances.push_back(instance);
            ENGINE_CORE_DEBUG("EntityPoolManager::AcquirePooled('{}'): Pool empty; spawned new instance UUID {}",
                              m_Pools[handle].key, instance->GetUUID());
        } else {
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
    if (!instance->IsActive()) {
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
        ENGINE_CORE_WARN("EntityPoolManager::ReleaseToPool: Instance is not pooled");
        return;
    }

    const PoolHandle actualHandle = instance->GetPoolId();
    if (handle != kInvalidPoolHandle && actualHandle != handle) {
        ENGINE_CORE_WARN("EntityPoolManager::ReleaseToPool: Handle mismatch ({} vs {}); releasing to assigned pool", handle, actualHandle);
    }
    if (actualHandle >= m_Pools.size()) {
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
        return;
    }

    auto& pool = m_Pools[actualHandle];
    if (m_Scene) {
        if (auto owned = m_Scene->ExtractEntityForPool(instance)) {
            pool.inactiveStorage.push_back(std::move(owned));
        }
    }
    pool.freeList.push_back(instance);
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
    if (!m_Scene || handle >= m_Pools.size()) return;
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
            m_Scene->ReattachEntityFromPool(std::move(owned));
        }
    }
    Scene::ScopedIterationGuard guard(*m_Scene);
    for (auto* instance : instances) {
        if (instance && !instance->IsPendingDestroy()) {
            instance->SetPoolId(GameObject::kInvalidPoolId);
            instance->SetInFreeList(false);
            m_Scene->DestroyGameObject(instance);
        }
    }
}

void EntityPoolManager::ClearAllPools() {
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
                m_Scene->ReattachEntityFromPool(std::move(owned));
            }
        }
        for (auto* instance : pool.allInstances) {
            if (instance && !instance->IsPendingDestroy()) {
                instance->SetPoolId(GameObject::kInvalidPoolId);
                instance->SetInFreeList(false);
                m_Scene->DestroyGameObject(instance);
            }
        }
    }
}

void EntityPoolManager::OnGameObjectDestroyed(GameObject* instance) {
    if (!instance || !instance->IsPooled()) return;
    const PoolHandle handle = instance->GetPoolId();
    std::unique_ptr<GameObject> owned;
    if (handle < m_Pools.size()) {
        auto& pool = m_Pools[handle];
        std::erase(pool.freeList, instance);
        std::erase(pool.allInstances, instance);
        for (size_t i = pool.inactiveStorage.size(); i > 0; --i) {
            if (pool.inactiveStorage[i - 1].get() == instance) {
                owned = std::move(pool.inactiveStorage[i - 1]);
                if (i - 1 != pool.inactiveStorage.size() - 1) {
                    pool.inactiveStorage[i - 1] = std::move(pool.inactiveStorage.back());
                }
                pool.inactiveStorage.pop_back();
                break;
            }
        }
    }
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
