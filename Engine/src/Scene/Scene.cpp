#include "Engine/Scene/Scene.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Core/Time.h"
#include "Engine/Core/Profiling/FrameProfiler.h"
#include "Engine/Core/Profiling/ScopedProfileTimer.h"
#include "Engine/Animation/Animator.h"
#include "Engine/Particles/DecalManager.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Scene/Components/SquashStretchComponent.h"
#include "Engine/Physics/PhysicsQueries.h"
#include "Engine/Physics/PhysicsWorld2D.h"
#include "Engine/Renderer/SceneRenderer.h"
#include "Engine/Scene/ECS/Component.h"
#include "Engine/Scene/EntityPoolManager.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/UI/Widgets/UIButtonComponent.h"
#include "Engine/Scene/Prefab.h"
#include "Engine/Scene/Serialization/SceneSerializer.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"
#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Terrain/TerrainFireGrid.h"
#include "Engine/Terrain/Streaming/ProceduralPropFactory.h"
#include "Engine/Scene/ECS/Transform.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <utility>

namespace Engine {

namespace {

std::atomic<uint64_t> s_NextSceneInstanceId{ 1 };

void RegisterPhaseEntry(std::vector<Component*>& list, uint32_t& indexField, Component* comp) noexcept {
    if (indexField == Component::kInvalidPhaseIndex) {
        indexField = static_cast<uint32_t>(list.size());
        list.push_back(comp);
    }
}

template <typename IndexMember>
void RemoveFromPhaseList(std::vector<Component*>& list, IndexMember indexMember,
                         Component* comp, uint32_t& indexField, bool isIterating, bool& hasHoles) noexcept {
    const uint32_t idx = indexField;
    if (idx != Component::kInvalidPhaseIndex && idx < list.size() && list[idx] == comp) {
        if (isIterating) {
            list[idx] = nullptr;
            hasHoles = true;
        } else {
            Component* back = list.back();
            list[idx] = back;
            if (back && back != comp) {
                back->*indexMember = idx;
            }
            list.pop_back();
        }
    }
    indexField = Component::kInvalidPhaseIndex;
}

} // namespace

void Scene::AppendToSceneEntityList(std::vector<std::unique_ptr<GameObject>>& vec,
                                    std::unique_ptr<GameObject> go) {
    go->m_SceneListIndex = static_cast<uint32_t>(vec.size());
    vec.push_back(std::move(go));
}

// Verify cache alignment and layout identity between Scene::Box2DTask and PhysicsWorld2D::Box2DTask
static_assert(sizeof(Scene::Box2DTask) == sizeof(PhysicsWorld2D::Box2DTask), "Scene::Box2DTask and PhysicsWorld2D::Box2DTask must match in size");
static_assert(alignof(Scene::Box2DTask) == alignof(PhysicsWorld2D::Box2DTask), "Scene::Box2DTask and PhysicsWorld2D::Box2DTask must match in alignment");

uint64_t Scene::GetInstanceId() const noexcept {
    return m_InstanceId;
}

size_t Scene::GetEntityUUIDMapCount() const noexcept {
    return m_EntityUUIDMap.size();
}

size_t Scene::GetTempChildrenScratchCapacity() const noexcept {
    return m_TempChildrenScratch.capacity();
}

const std::vector<std::unique_ptr<GameObject>>& Scene::GetGameObjects() const noexcept {
    return m_GameObjects;
}

const std::vector<std::unique_ptr<GameObject>>& Scene::GetPendingSpawnGameObjects() const noexcept {
    return m_PendingSpawnQueue;
}

bool Scene::IsIteratingEntities() const noexcept {
    return m_IterationDepth > 0;
}

void Scene::SetIsIteratingEntities(bool iterating) noexcept {
    m_IterationDepth = iterating ? 1 : 0;
}

uint32_t Scene::GetIterationDepth() const noexcept {
    return m_IterationDepth;
}

void Scene::BeginIteration() noexcept {
    ++m_IterationDepth;
}

Scene::ScopedIterationGuard::ScopedIterationGuard(Scene& scene) noexcept
    : m_Scene(scene) {
    m_Scene.BeginIteration();
}

Scene::ScopedIterationGuard::~ScopedIterationGuard() {
    m_Scene.EndIteration();
}

Scene::ScopedDeferPhysicsRegistration::ScopedDeferPhysicsRegistration(Scene& scene) noexcept
    : m_Scene(scene), m_PreviousState(scene.m_DeferPhysicsRegistration) {
    m_Scene.m_DeferPhysicsRegistration = true;
}

Scene::ScopedDeferPhysicsRegistration::~ScopedDeferPhysicsRegistration() noexcept {
    m_Scene.m_DeferPhysicsRegistration = m_PreviousState;
}

bool Scene::IsPhysicsRegistrationDeferred() const noexcept {
    return m_DeferPhysicsRegistration;
}

uint64_t Scene::GetFrameTick() const noexcept {
    return m_FrameTick;
}

void Scene::InvalidateTerrainCache() noexcept {
    m_TerrainCacheDirty = true;
}

bool Scene::IsTerrainCacheDirty() const noexcept {
    return m_TerrainCacheDirty;
}

void Scene::InvalidateCameraCache() noexcept {
    m_CameraCacheDirty = true;
}

TerrainFireGrid* Scene::GetFiniteFireGrid() noexcept {
    return m_FiniteFireGrid.get();
}

const TerrainFireGrid* Scene::GetFiniteFireGrid() const noexcept {
    return m_FiniteFireGrid.get();
}

const std::vector<GameObject*>& Scene::GetFixedUpdateEntities() const noexcept {
    return m_FixedUpdateEntities;
}

const std::vector<GameObject*>& Scene::GetPointLightEntities() const noexcept {
    return m_PointLightEntities;
}

void Scene::InvalidateLightSnapshot() noexcept {
    m_LightSnapshotDirty = true;
}

bool Scene::HasValidLightSnapshot() const noexcept {
    return !m_LightSnapshotDirty && m_FrameTick > 0;
}

float Scene::GetLightSnapshotTime() const noexcept {
    return m_LightSnapshotTime;
}

const std::vector<PackedPointLight>& Scene::GetPackedLights() const noexcept {
    return m_PackedLights;
}

const std::unordered_map<uint64_t, std::vector<uint32_t>>& Scene::GetLightGrid() const noexcept {
    return m_LightGrid;
}

size_t Scene::GetUpdatePhaseCount() const noexcept {
    return m_UpdateComponents.size();
}

size_t Scene::GetLateUpdatePhaseCount() const noexcept {
    return m_LateUpdateComponents.size();
}

const std::string& Scene::GetName() const noexcept {
    return m_Name;
}

void Scene::SetName(const std::string& name) {
    m_Name = name;
}

void Scene::AssertMainThreadAffinity([[maybe_unused]] const char* operation) const noexcept {
#ifndef NDEBUG
    Detail::AssertThreadAffinity(m_OwnerThreadId, operation);
#endif
}

bool Scene::IsOnOwnerThread() const noexcept {
#ifndef NDEBUG
    return std::this_thread::get_id() == m_OwnerThreadId;
#else
    return true;
#endif
}

Scene::Scene(const std::string& name)
    : m_Name(name),
      m_PhysicsWorld(std::make_unique<PhysicsWorld2D>(this)),
      m_PoolManager(std::make_unique<EntityPoolManager>(this)),
      m_Renderer(std::make_unique<SceneRenderer>()),
      m_DecalManager(std::make_unique<DecalManager>(512u)),
      m_FiniteFireGrid(std::make_unique<TerrainFireGrid>()),
      m_InstanceId(s_NextSceneInstanceId.fetch_add(1, std::memory_order_relaxed)) {
    m_TempChildrenScratch.reserve(64);

    m_FiniteFireGrid->ConfigureCallbacks(
        [this](float wx, float wz) -> float {
            return SampleSurfaceAtXZ(wx, wz).Flammability;
        },
        [this](const glm::vec2& centerXZ, float radius, float strength) {
            PaintMaterialWorld(centerXZ, 5u /*Scorched Ash*/, radius, strength);
            if (m_DecalManager) {
                GroundDecal decal{};
                decal.Position = glm::vec3(centerXZ.x, 0.0f, centerXZ.y);
                decal.SizeXZ = glm::vec2(radius * 2.0f);
                decal.Color = glm::vec4(0.12f, 0.10f, 0.08f, 0.85f);
                decal.MaxLifetime = 30.0f;
                decal.FadeOutDuration = 5.0f;
                m_DecalManager->SpawnDecal(decal);
            }
        },
        [this](const glm::vec2& centerXZ) -> uint64_t {
            if (!m_PoolManager) return 0;
            static const std::shared_ptr<Prefab> s_FirewallPrefab = ProceduralPropFactory::BuildTarFirewallPrefab();
            if (!s_FirewallPrefab) {
                ENGINE_CORE_WARN("Scene '{}': Tar firewall prefab is null", m_Name);
                return 0;
            }
            GameObject* firewall = m_PoolManager->AcquirePooled(
                "pool_tar_firewall", *s_FirewallPrefab, glm::vec3(centerXZ.x, 0.45f, centerXZ.y));
            if (!firewall) {
                ENGINE_CORE_WARN("Scene '{}': Failed to acquire tar firewall from pool", m_Name);
                return 0;
            }
            if (auto* t = firewall->GetTransform()) {
                t->position = glm::vec3(centerXZ.x, 0.45f, centerXZ.y);
                t->SnapshotPrevious();
            }
            return firewall->GetUUID();
        },
        [this](uint64_t uuid) {
            if (uuid == 0 || !m_PoolManager) return;
            if (GameObject* go = FindGameObjectByUUID(uuid)) {
                m_PoolManager->ReleaseToPool("pool_tar_firewall", go);
            }
        }
    );

    ENGINE_CORE_INFO("Scene created: '{}'", m_Name);
}

Scene::~Scene() {
    if (m_FiniteFireGrid) {
        m_FiniteFireGrid->Clear();
        m_FiniteFireGrid->ConfigureCallbacks(nullptr, nullptr, nullptr, nullptr);
    }
    if (m_PhysicsWorld && m_PhysicsWorld->IsRuntimeRunning()) {
        m_PhysicsWorld->OnRuntimeStop();
    }
    m_IterationDepth = 0;
    if (m_PoolManager) {
        m_PoolManager->ClearAllPools();
    }

    auto destroyBatch = [](const std::vector<GameObject*>& rawPtrs) {
        for (GameObject* go : rawPtrs) {
            if (!go || go->m_LifecycleState == EntityLifecycle::Destroyed) {
                continue;
            }
            go->m_LifecycleState = EntityLifecycle::Destroyed;
            GameObject::ScopedComponentIterationGuard guard(*go);
            for (size_t i = 0; i < go->m_Components.size(); ++i) {
                auto* comp = go->m_Components[i].get();
                if (comp && !comp->IsPendingRemoval()) {
                    comp->OnDestroy();
                }
            }
        }
    };

    auto clearTransientSceneCaches = [&]() noexcept {
        m_FixedUpdateEntities.clear();
        m_PendingFixedUpdateAdditions.clear();
        m_PointLightEntities.clear();
        m_PendingStartComponents.clear();
        m_UpdateComponents.clear();
        m_LateUpdateComponents.clear();
        m_StartPhaseIterDepth = 0;
        m_UpdatePhaseIterDepth = 0;
        m_LateUpdatePhaseIterDepth = 0;
        m_StartPhaseHasHoles = false;
        m_UpdatePhaseHasHoles = false;
        m_LateUpdatePhaseHasHoles = false;
        m_FixedUpdateIterDepth = 0;
        m_FixedUpdateHasHoles = false;
        for (auto& bucket : m_TagBuckets) {
            bucket.clear();
        }
        m_ActiveCameraCache = nullptr;
        m_CameraCacheDirty = false;
        m_CachedChunkManager = nullptr;
        m_CachedTerrain = nullptr;
        m_CachedTerrainTransform = nullptr;
        m_TerrainCacheDirty = false;
    };

    clearTransientSceneCaches();

    while (!m_PendingDestroyQueue.empty() || !m_PendingDestroyOwnedEntities.empty() || !m_GameObjects.empty() || !m_PendingSpawnQueue.empty()) {
        if (!m_PendingDestroyQueue.empty()) {
            auto queuedDestroys = std::move(m_PendingDestroyQueue);
            m_PendingDestroyQueue.clear();
            destroyBatch(queuedDestroys);
            clearTransientSceneCaches();
        }

        auto surviving = std::move(m_GameObjects);
        m_GameObjects.clear();
        auto pendingSpawns = std::move(m_PendingSpawnQueue);
        m_PendingSpawnQueue.clear();
        auto pendingDestroyOwned = std::move(m_PendingDestroyOwnedEntities);
        m_PendingDestroyOwnedEntities.clear();

        std::vector<GameObject*> rawSurviving;
        rawSurviving.reserve(surviving.size() + pendingSpawns.size() + pendingDestroyOwned.size());
        for (auto& go : surviving) {
            if (go) {
                rawSurviving.push_back(go.get());
            }
        }
        for (auto& pending : pendingSpawns) {
            if (pending) {
                rawSurviving.push_back(pending.get());
            }
        }
        for (auto& ownedDestroyed : pendingDestroyOwned) {
            if (ownedDestroyed) {
                rawSurviving.push_back(ownedDestroyed.get());
            }
        }
        destroyBatch(rawSurviving);

        for (GameObject* go : rawSurviving) {
            m_EntityUUIDMap.erase(go->GetUUID());
        }
        clearTransientSceneCaches();
    }

    m_EntityUUIDMap.clear();
    ENGINE_CORE_INFO("Scene destroyed: '{}'", m_Name);
}

// ============================================================================
// Subsystem Accessors
// ============================================================================

PhysicsWorld2D& Scene::GetPhysicsWorld() noexcept { return *m_PhysicsWorld; }
const PhysicsWorld2D& Scene::GetPhysicsWorld() const noexcept { return *m_PhysicsWorld; }
EntityPoolManager& Scene::GetPoolManager() noexcept { return *m_PoolManager; }
const EntityPoolManager& Scene::GetPoolManager() const noexcept { return *m_PoolManager; }
SceneRenderer& Scene::GetRenderer() noexcept { return *m_Renderer; }
const SceneRenderer& Scene::GetRenderer() const noexcept { return *m_Renderer; }
DecalManager& Scene::GetDecalManager() noexcept { return *m_DecalManager; }
const DecalManager& Scene::GetDecalManager() const noexcept { return *m_DecalManager; }

// ============================================================================
// Entity Lifecycle and UUID Indexing
// ============================================================================

GameObject* Scene::CreateGameObject(const std::string& name) {
    AssertMainThreadAffinity("Scene::CreateGameObject");
    auto gameObject = std::make_unique<GameObject>(name);
    GameObject* rawPtr = gameObject.get();
    rawPtr->SetScene(this);
    m_EntityUUIDMap[rawPtr->GetUUID()] = rawPtr;

    if (IsIteratingEntities()) {
        rawPtr->m_LifecycleState = EntityLifecycle::PendingSpawn;
        AppendToSceneEntityList(m_PendingSpawnQueue, std::move(gameObject));
    } else {
        rawPtr->m_LifecycleState = EntityLifecycle::Alive;
        AppendToSceneEntityList(m_GameObjects, std::move(gameObject));
    }
    return rawPtr;
}

GameObject* Scene::CreateGameObjectWithUUID(uint64_t uuid, const std::string& name) {
    AssertMainThreadAffinity("Scene::CreateGameObjectWithUUID");
    auto gameObject = std::make_unique<GameObject>(uuid, name);
    GameObject* rawPtr = gameObject.get();
    rawPtr->SetScene(this);
    m_EntityUUIDMap[rawPtr->GetUUID()] = rawPtr;

    if (IsIteratingEntities()) {
        rawPtr->m_LifecycleState = EntityLifecycle::PendingSpawn;
        AppendToSceneEntityList(m_PendingSpawnQueue, std::move(gameObject));
    } else {
        rawPtr->m_LifecycleState = EntityLifecycle::Alive;
        AppendToSceneEntityList(m_GameObjects, std::move(gameObject));
    }
    return rawPtr;
}

void Scene::DestroyGameObject(GameObject* gameObject) {
    AssertMainThreadAffinity("Scene::DestroyGameObject");
    if (!gameObject) {
        ENGINE_CORE_WARN("Scene '{}': Attempted to destroy null GameObject", m_Name);
        return;
    }
    if (gameObject->IsPendingDestroy()) {
        return;
    }

    ScopedIterationGuard guard(*this);
    const bool wasPendingSpawn = (gameObject->m_LifecycleState == EntityLifecycle::PendingSpawn);
    gameObject->m_LifecycleState = EntityLifecycle::PendingDestroy;
    gameObject->MarkPendingDestroyHierarchyState();
    if (!wasPendingSpawn) {
        m_PendingDestroyQueue.push_back(gameObject);
    }

    RemoveFromTagBucket(gameObject);
    if (gameObject->m_FixedUpdateIndex != GameObject::kInvalidRegistryIndex || gameObject->m_PendingFixedUpdateAdd) {
        UnregisterFixedUpdateEntity(gameObject);
    }
    if (gameObject->m_PointLightIndex != GameObject::kInvalidRegistryIndex) {
        UnregisterPointLightEntity(gameObject);
    }
    if (gameObject->HasComponent<CameraComponent>()) {
        InvalidateCameraCache();
    }
    if (gameObject->HasComponent<TerrainChunkManager>() || gameObject->HasComponent<TerrainComponent>()) {
        InvalidateTerrainCache();
    }

    if (m_PhysicsWorld) {
        m_PhysicsWorld->DisableRuntimeBody(gameObject);
    }

    if (m_PoolManager) {
        m_PoolManager->OnGameObjectDestroyed(gameObject);
    }

    // Recursively cascade destruction to all child GameObjects in hierarchy without per-node copies
    if (auto* transform = gameObject->GetTransform()) {
        transform->ForEachChildBuffered(m_TempChildrenScratch, [this](Transform* child) {
            if (auto* childGo = child->GetGameObject()) {
                DestroyGameObject(childGo);
            }
        });
    }
}

void Scene::EndIteration() {
    AssertMainThreadAffinity("Scene::EndIteration");
    if (m_IterationDepth > 0) {
        --m_IterationDepth;
        if (m_IterationDepth == 0) {
            FlushEntityLifecycleQueues();
        }
    }
}

void Scene::FlushEntityLifecycleQueues() {
    AssertMainThreadAffinity("Scene::FlushEntityLifecycleQueues");
    if (m_IterationDepth > 0) {
        return;
    }
    if (m_PendingSpawnQueue.empty() && m_PendingDestroyQueue.empty() && m_PendingFixedUpdateAdditions.empty()) {
        return;
    }
    ENGINE_CORE_TRACE("Scene '{}': Flushing lifecycle queues (spawns={}, destroys={}, fixedUpdateAdds={})",
                      m_Name, m_PendingSpawnQueue.size(), m_PendingDestroyQueue.size(),
                      m_PendingFixedUpdateAdditions.size());

    struct FlushDepthGuard {
        uint32_t& depth;
        explicit FlushDepthGuard(uint32_t& d) noexcept : depth(d) { depth = 1; }
        ~FlushDepthGuard() noexcept { depth = 0; }
    } flushGuard(m_IterationDepth);

    constexpr uint32_t kMaxFlushPasses = 16;
    uint32_t passes = 0;

    while ((!m_PendingSpawnQueue.empty() || !m_PendingDestroyQueue.empty()) && passes < kMaxFlushPasses) {
        ++passes;

        // 1. Process pending spawns
        if (!m_PendingSpawnQueue.empty()) {
            auto pendingSpawns = std::move(m_PendingSpawnQueue);
            m_PendingSpawnQueue.clear();

            bool staticColliderSpawned = false;
            std::vector<GameObject*> promotedSpawns;
            promotedSpawns.reserve(pendingSpawns.size());

            for (auto& pending : pendingSpawns) {
                if (!pending) continue;
                pending->m_SceneListIndex = GameObject::kInvalidRegistryIndex;

                if (pending->IsPendingDestroy()) {
                    pending->m_LifecycleState = EntityLifecycle::Destroyed;
                    RemoveFromTagBucket(pending.get());

                    if (m_PhysicsWorld && m_PhysicsWorld->IsRuntimeRunning()) {
                        m_PhysicsWorld->UnregisterRuntimeBody(pending.get());
                    }

                    {
                        GameObject::ScopedComponentIterationGuard guard(*pending);
                        for (size_t i = 0; i < pending->m_Components.size(); ++i) {
                            auto* comp = pending->m_Components[i].get();
                            if (comp && !comp->IsPendingRemoval()) {
                                comp->OnDestroy();
                            }
                        }
                    }

                    auto it = m_EntityUUIDMap.find(pending->GetUUID());
                    if (it != m_EntityUUIDMap.end() && it->second == pending.get()) {
                        m_EntityUUIDMap.erase(it);
                    }
                } else {
                    pending->m_LifecycleState = EntityLifecycle::Alive;
                    GameObject* rawPending = pending.get();
                    if (m_PhysicsWorld && m_PhysicsWorld->IsRuntimeRunning()) {
                        m_PhysicsWorld->RegisterRuntimeBody(rawPending);
                    }
                    if (rawPending->HasStaticSpatialCollider()) {
                        staticColliderSpawned = true;
                    }
                    AppendToSceneEntityList(m_GameObjects, std::move(pending));
                    promotedSpawns.push_back(rawPending);
                }
            }

            // Invoke Start() only after all pending spawns are safely in m_GameObjects
            for (GameObject* rawPending : promotedSpawns) {
                if (rawPending && rawPending->IsAlive() && !rawPending->IsPendingDestroy() && !rawPending->IsInFreeList()) {
                    rawPending->ProcessPendingStarts();
                }
            }

            if (staticColliderSpawned && m_PhysicsWorld) {
                m_PhysicsWorld->InvalidateSpatialGrid();
            }
        }

        // 2. Process pending destroys
        if (!m_PendingDestroyQueue.empty()) {
            auto pendingDestroys = std::move(m_PendingDestroyQueue);
            m_PendingDestroyQueue.clear();

            bool staticColliderDestroyed = false;

            for (auto* go : pendingDestroys) {
                if (!go) continue;

                RemoveFromTagBucket(go);
                go->m_LifecycleState = EntityLifecycle::Destroyed;

                if (m_PhysicsWorld && m_PhysicsWorld->IsRuntimeRunning()) {
                    m_PhysicsWorld->UnregisterRuntimeBody(go);
                }

                if (go->HasStaticSpatialCollider()) {
                    staticColliderDestroyed = true;
                }

                // Invoke OnDestroy() on all components
                {
                    GameObject::ScopedComponentIterationGuard guard(*go);
                    for (size_t i = 0; i < go->m_Components.size(); ++i) {
                        auto* comp = go->m_Components[i].get();
                        if (comp && !comp->IsPendingRemoval()) {
                            comp->OnDestroy();
                        }
                    }
                }

                auto it = m_EntityUUIDMap.find(go->GetUUID());
                if (it != m_EntityUUIDMap.end() && it->second == go) {
                    m_EntityUUIDMap.erase(it);
                }
            }

            size_t writeIdx = 0;
            for (size_t i = 0; i < m_GameObjects.size(); ++i) {
                if (m_GameObjects[i] && !m_GameObjects[i]->IsDestroyed()) {
                    m_GameObjects[i]->m_SceneListIndex = static_cast<uint32_t>(writeIdx);
                    if (writeIdx != i) {
                        m_GameObjects[writeIdx] = std::move(m_GameObjects[i]);
                    }
                    ++writeIdx;
                } else if (m_GameObjects[i]) {
                    m_GameObjects[i]->m_SceneListIndex = GameObject::kInvalidRegistryIndex;
                }
            }
            m_GameObjects.resize(writeIdx);
            std::erase_if(m_PendingDestroyOwnedEntities, [](const std::unique_ptr<GameObject>& ptr) {
                return !ptr || ptr->IsDestroyed();
            });

            if (staticColliderDestroyed && m_PhysicsWorld) {
                m_PhysicsWorld->InvalidateSpatialGrid();
            }
        }
    }

    if (passes >= kMaxFlushPasses) {
        ENGINE_CORE_ERROR("Scene '{}': Reached max flush passes ({}), possible infinite lifecycle recursion", m_Name, kMaxFlushPasses);
    }

    for (auto* go : m_PendingFixedUpdateAdditions) {
        if (!go) continue;
        go->m_PendingFixedUpdateAdd = false;
        if (!go->IsPendingDestroy() && go->HasFixedUpdate() &&
            go->m_FixedUpdateIndex == GameObject::kInvalidRegistryIndex) {
            go->m_FixedUpdateIndex = static_cast<uint32_t>(m_FixedUpdateEntities.size());
            m_FixedUpdateEntities.push_back(go);
        }
    }
    m_PendingFixedUpdateAdditions.clear();
}

GameObject* Scene::FindGameObjectByUUID(uint64_t uuid) const noexcept {
    auto it = m_EntityUUIDMap.find(uuid);
    if (it != m_EntityUUIDMap.end() && !it->second->IsPendingDestroy()) {
        return it->second;
    }
    return nullptr;
}

void Scene::SyncTagBucket(GameObject* go) noexcept {
    if (!go || go->GetScene() != this) {
        return;
    }
    const bool shouldBeInBucket = !go->IsPendingDestroy() && go->IsActiveInHierarchy();
    const size_t bucketIdx = static_cast<size_t>(go->GetTag());
    if (bucketIdx >= kEntityTagCount) {
        return;
    }

    if (!shouldBeInBucket) {
        RemoveFromTagBucket(go);
        return;
    }

    if (go->m_TagBucketIndex != GameObject::kInvalidRegistryIndex) {
        return;
    }

    auto& bucket = m_TagBuckets[bucketIdx];
    go->m_TagBucketIndex = static_cast<uint32_t>(bucket.size());
    bucket.push_back(go);
}

void Scene::RemoveFromTagBucket(GameObject* go) noexcept {
    if (!go || go->m_TagBucketIndex == GameObject::kInvalidRegistryIndex) {
        return;
    }
    const size_t bucketIdx = static_cast<size_t>(go->GetTag());
    if (bucketIdx < kEntityTagCount) {
        auto& bucket = m_TagBuckets[bucketIdx];
        const uint32_t idx = go->m_TagBucketIndex;
        if (idx < bucket.size() && bucket[idx] == go) {
            GameObject* back = bucket.back();
            bucket[idx] = back;
            back->m_TagBucketIndex = idx;
            bucket.pop_back();
        }
    }
    go->m_TagBucketIndex = GameObject::kInvalidRegistryIndex;
}

std::span<GameObject* const> Scene::GetActiveEntitiesWithTag(EntityTag tag) const noexcept {
    const size_t bucketIdx = static_cast<size_t>(tag);
    if (bucketIdx >= kEntityTagCount) {
        return {};
    }
    return m_TagBuckets[bucketIdx];
}

void Scene::FindGameObjectsWithTag(EntityTag tag, std::vector<GameObject*>& out) const {
    const auto span = GetActiveEntitiesWithTag(tag);
    out.assign(span.begin(), span.end());
}

std::vector<GameObject*> Scene::FindGameObjectsWithTag(EntityTag tag) const {
    std::vector<GameObject*> result;
    FindGameObjectsWithTag(tag, result);
    return result;
}

GameObject* Scene::FindFirstGameObjectWithTag(EntityTag tag) const noexcept {
    const auto span = GetActiveEntitiesWithTag(tag);
    return span.empty() ? nullptr : span.front();
}

void Scene::FindGameObjectsInLayer(uint32_t layerMask, std::vector<GameObject*>& out) const {
    out.clear();
    for (const auto& go : m_GameObjects) {
        if (go->IsActiveInHierarchy() && !go->IsPendingDestroy() && go->IsInLayer(layerMask)) {
            out.push_back(go.get());
        }
    }
    for (const auto& go : m_PendingSpawnQueue) {
        if (go->IsActiveInHierarchy() && !go->IsPendingDestroy() && go->IsInLayer(layerMask)) {
            out.push_back(go.get());
        }
    }
}

std::vector<GameObject*> Scene::FindGameObjectsInLayer(uint32_t layerMask) const {
    std::vector<GameObject*> result;
    FindGameObjectsInLayer(layerMask, result);
    return result;
}

// ============================================================================
// Prefab Instantiation
// ============================================================================

GameObject* Scene::InstantiatePrefab(const Prefab& prefab, const glm::vec3& worldPos) {
    AssertMainThreadAffinity("Scene::InstantiatePrefab");
    const Prefab::CompiledTemplate* tmpl = prefab.GetCompiledTemplate();
    if (!tmpl || tmpl->Entities.empty()) {
        ENGINE_CORE_ERROR("Scene::InstantiatePrefab: Invalid prefab JSON");
        return nullptr;
    }

    std::vector<GameObject*> createdList;
    createdList.reserve(tmpl->Entities.size());
    std::unordered_map<uint64_t, uint64_t> oldToNewUUID;
    GameObject* rootGameObject = nullptr;

    try {
        ScopedDeferPhysicsRegistration deferPhysics(*this);

        // Pass 1: Instantiate GameObjects from compiled template
        for (size_t i = 0; i < tmpl->Entities.size(); ++i) {
            const auto& ce = tmpl->Entities[i];
            GameObject* go = CreateGameObject(ce.Name);
            createdList.push_back(go);

            if (tmpl->NeedsUUIDRemap && ce.OriginalUUID != 0) {
                oldToNewUUID[ce.OriginalUUID] = go->GetUUID();
            }
            if (ce.Tag != EntityTag::Untagged) {
                go->SetTag(ce.Tag);
            }
            if (ce.LayerMask != EntityLayer::Default) {
                go->SetLayer(ce.LayerMask);
            }
            if (ce.ComponentsJson) {
                SceneSerializer::DeserializeEntityComponents(go, *ce.ComponentsJson, ce.Name);
            }
        }

        if (tmpl->RootIndex >= 0 && static_cast<size_t>(tmpl->RootIndex) < createdList.size()) {
            rootGameObject = createdList[static_cast<size_t>(tmpl->RootIndex)];
        } else if (!createdList.empty()) {
            rootGameObject = createdList[0];
        }

        // Pass 2: Position root entity at requested world position
        if (rootGameObject) {
            if (auto* tr = rootGameObject->GetTransform()) {
                tr->position = worldPos;
                tr->SnapshotPrevious();
                tr->SetDirty();
            }
        }

        // Pass 3: Re-link parent-child hierarchy using precomputed indices
        if (tmpl->HasParentLinks) {
            for (size_t i = 0; i < tmpl->Entities.size(); ++i) {
                const int32_t pIdx = tmpl->Entities[i].ParentIndex;
                if (pIdx >= 0 && static_cast<size_t>(pIdx) < createdList.size() && createdList[i] && createdList[pIdx]) {
                    createdList[i]->GetTransform()->SetParent(createdList[pIdx]->GetTransform(), /*keepWorldTransform=*/false);
                }
            }
        }

        // Pass 4: Remap UIButtonComponent neighbor UUIDs and sync CameraComponents
        for (GameObject* go : createdList) {
            if (!go) continue;

            if (tmpl->NeedsUUIDRemap) {
                if (auto* btn = go->GetComponent<UIButtonComponent>()) {
                    auto remap = [&oldToNewUUID](uint64_t& id) {
                        if (id != 0) {
                            if (auto it = oldToNewUUID.find(id); it != oldToNewUUID.end()) {
                                id = it->second;
                            }
                        }
                    };
                    remap(btn->UpNeighborUUID);
                    remap(btn->DownNeighborUUID);
                    remap(btn->LeftNeighborUUID);
                    remap(btn->RightNeighborUUID);
                }
            }

            if (auto* cam = go->GetComponent<CameraComponent>()) {
                cam->ForceSyncFromTransform(go->GetTransform());
            }
        }

        // Pass 5: Apply active state saved in prefab
        for (size_t i = 0; i < tmpl->Entities.size(); ++i) {
            if (tmpl->Entities[i].HasActive && createdList[i]) {
                createdList[i]->SetActive(tmpl->Entities[i].Active);
            }
        }
    } catch (const std::exception& e) {
        ENGINE_CORE_ERROR("Scene::InstantiatePrefab: Exception while instantiating prefab: {}", e.what());
        for (GameObject* go : createdList) {
            if (go) {
                DestroyGameObject(go);
            }
        }
        return nullptr;
    }

    // Pass 6: Create runtime physics bodies if runtime is active
    if (m_PhysicsWorld && m_PhysicsWorld->IsRuntimeRunning()) {
        for (GameObject* go : createdList) {
            m_PhysicsWorld->RegisterRuntimeBody(go);
        }
    }

    ENGINE_CORE_DEBUG("Scene '{}': Instantiated prefab ({} entity(s)) at ({:.2f}, {:.2f}, {:.2f}), root='{}' (UUID={})",
                      m_Name, createdList.size(), worldPos.x, worldPos.y, worldPos.z,
                      rootGameObject ? rootGameObject->GetName() : "<none>",
                      rootGameObject ? rootGameObject->GetUUID() : 0ULL);
    return rootGameObject;
}

// ============================================================================
// Facade: Object Pooling (delegates to EntityPoolManager)
// ============================================================================

std::unique_ptr<GameObject> Scene::ExtractEntityForPool(GameObject* go) {
    if (!go) {
        return nullptr;
    }
    auto extractFrom = [go](std::vector<std::unique_ptr<GameObject>>& vec) -> std::unique_ptr<GameObject> {
        uint32_t idx = go->m_SceneListIndex;
        if (idx == GameObject::kInvalidRegistryIndex || idx >= vec.size() || vec[idx].get() != go) {
            idx = GameObject::kInvalidRegistryIndex;
            for (size_t i = vec.size(); i > 0; --i) {
                if (vec[i - 1].get() == go) {
                    idx = static_cast<uint32_t>(i - 1);
                    break;
                }
            }
        }
        if (idx == GameObject::kInvalidRegistryIndex) {
            return nullptr;
        }
        auto owned = std::move(vec[idx]);
        if (idx + 1u != static_cast<uint32_t>(vec.size())) {
            vec[idx] = std::move(vec.back());
            if (vec[idx]) {
                vec[idx]->m_SceneListIndex = idx;
            }
        }
        vec.pop_back();
        go->m_SceneListIndex = GameObject::kInvalidRegistryIndex;
        return owned;
    };
    if (go->m_LifecycleState == EntityLifecycle::PendingSpawn) {
        if (auto owned = extractFrom(m_PendingSpawnQueue)) {
            return owned;
        }
    }
    return extractFrom(m_GameObjects);
}

void Scene::ReattachEntityFromPool(std::unique_ptr<GameObject> entity) {
    if (!entity) {
        return;
    }
    if (IsIteratingEntities()) {
        entity->m_LifecycleState = EntityLifecycle::PendingSpawn;
        AppendToSceneEntityList(m_PendingSpawnQueue, std::move(entity));
    } else {
        entity->m_LifecycleState = EntityLifecycle::Alive;
        AppendToSceneEntityList(m_GameObjects, std::move(entity));
    }
}

void Scene::TransferPooledEntityOwnershipForDestroy(std::unique_ptr<GameObject> entity) {
    if (!entity) {
        return;
    }
    m_PendingDestroyOwnedEntities.push_back(std::move(entity));
}

void Scene::PrewarmPool(std::string_view poolKey, const Prefab& prefab, uint32_t count) {
    if (m_PoolManager) m_PoolManager->PrewarmPool(poolKey, prefab, count);
}

GameObject* Scene::AcquirePooled(std::string_view poolKey, const Prefab& prefab, const glm::vec3& worldPos) {
    return m_PoolManager ? m_PoolManager->AcquirePooled(poolKey, prefab, worldPos) : nullptr;
}

void Scene::ReleaseToPool(std::string_view poolKey, GameObject* instance) {
    if (m_PoolManager) m_PoolManager->ReleaseToPool(poolKey, instance);
}

void Scene::ReleaseToPool(GameObject* instance) {
    if (m_PoolManager) m_PoolManager->ReleaseToPool(instance);
}

void Scene::PropagatePoolAcquire(GameObject* root) {
    if (m_PoolManager) m_PoolManager->PropagatePoolAcquire(root);
}

void Scene::PropagatePoolRelease(GameObject* root) {
    if (m_PoolManager) m_PoolManager->PropagatePoolRelease(root);
}

size_t Scene::GetPoolFreeCount(std::string_view poolKey) const noexcept {
    return m_PoolManager ? m_PoolManager->GetPoolFreeCount(poolKey) : 0;
}

size_t Scene::GetPoolTotalCount(std::string_view poolKey) const noexcept {
    return m_PoolManager ? m_PoolManager->GetPoolTotalCount(poolKey) : 0;
}

void Scene::ClearPool(std::string_view poolKey) {
    if (m_PoolManager) m_PoolManager->ClearPool(poolKey);
}

void Scene::ClearAllPools() {
    if (m_PoolManager) m_PoolManager->ClearAllPools();
}

// ============================================================================
// Lifecycle Loop & Facade: Rendering
// ============================================================================

void Scene::Update(float deltaTime) {
    AssertMainThreadAffinity("Scene::Update");
    if (!std::isfinite(deltaTime)) {
        ENGINE_CORE_WARN("Scene '{}': Update received non-finite deltaTime ({})", m_Name, deltaTime);
    }
    ++m_FrameTick;
    ENGINE_PROFILE_SCOPE(ProfileCategory::SceneUpdate);

    {
        ScopedIterationGuard guard(*this);
        FlushPendingComponentStarts();

        if (!m_UpdateComponents.empty()) {
            const uint16_t squashTypeID = Detail::GetComponentTypeID<SquashStretchComponent>();
            const uint16_t particleTypeID = Detail::GetComponentTypeID<ParticleSystem>();
            const uint16_t animatorTypeID = Detail::GetComponentTypeID<Animator>();
            const bool canParallelize = (m_UpdateComponents.size() >= 128u) && JobSystem::IsInitialized();

            auto isComponentActive = [](const Component* c) noexcept -> bool {
                if (!c || !c->IsEnabled() || c->IsPendingRemoval()) {
                    return false;
                }
                const GameObject* go = c->GetGameObject();
                return go && go->IsActiveInHierarchy();
            };

            struct UpdatePhaseGuard {
                uint32_t& depth;
                bool& hasHoles;
                std::vector<Component*>& list;
                UpdatePhaseGuard(uint32_t& d, bool& h, std::vector<Component*>& l) noexcept
                    : depth(d), hasHoles(h), list(l) { ++depth; }
                ~UpdatePhaseGuard() noexcept {
                    --depth;
                    if (depth == 0u && hasHoles) {
                        size_t write = 0;
                        for (size_t i = 0; i < list.size(); ++i) {
                            if (Component* c = list[i]) {
                                c->m_UpdatePhaseIndex = static_cast<uint32_t>(write);
                                list[write++] = c;
                            }
                        }
                        list.resize(write);
                        hasHoles = false;
                    }
                }
            } updateGuard{ m_UpdatePhaseIterDepth, m_UpdatePhaseHasHoles, m_UpdateComponents };

            for (size_t i = 0; i < m_UpdateComponents.size(); ++i) {
                Component* comp = m_UpdateComponents[i];
                if (!isComponentActive(comp)) continue;
                GameObject* go = comp->GetGameObject();
                GameObject::ScopedComponentIterationGuard compGuard(*go);
                if (!comp->HasStarted()) {
                    comp->SetStarted(true);
                    if (comp->HasOverriddenStart()) {
                        comp->Start();
                        if (!comp->IsPendingRemoval()) {
                            SyncComponentPhases(comp);
                        }
                    }
                }
                if (isComponentActive(comp)) {
                    if (canParallelize) {
                        const uint16_t tid = comp->GetTypeID();
                        if (tid == squashTypeID || tid == particleTypeID || tid == animatorTypeID) {
                            continue;
                        }
                    }
                    comp->Update(deltaTime);
                }
            }

            if (canParallelize) {
                m_ParallelSquashScratch.clear();
                m_ParallelParticleScratch.clear();
                m_ParallelAnimatorScratch.clear();

                for (size_t i = 0; i < m_UpdateComponents.size(); ++i) {
                    Component* comp = m_UpdateComponents[i];
                    if (!isComponentActive(comp)) continue;
                    const uint16_t tid = comp->GetTypeID();
                    if (tid == squashTypeID) {
                        m_ParallelSquashScratch.push_back(comp);
                    } else if (tid == particleTypeID) {
                        m_ParallelParticleScratch.push_back(comp);
                    } else if (tid == animatorTypeID) {
                        m_ParallelAnimatorScratch.push_back({ comp, static_cast<uint32_t>(i) });
                    }
                }

                const bool willDispatchParallel =
                    (m_ParallelSquashScratch.size() >= 128u) ||
                    (m_ParallelParticleScratch.size() >= 128u) ||
                    (m_ParallelAnimatorScratch.size() >= 128u);
                if (willDispatchParallel) {
                    // Flush dirty parent/child world matrices on the main thread before workers read GetWorldPosition().
                    UpdateWorldTransforms();
                }

                if (m_ParallelSquashScratch.size() >= 128u) {
                    JobSystem::ParallelForBatched(size_t(0), m_ParallelSquashScratch.size(), [&](size_t s, size_t e) {
                        for (size_t i = s; i < e; ++i) {
                            m_ParallelSquashScratch[i]->Update(deltaTime);
                        }
                    });
                } else {
                    for (Component* c : m_ParallelSquashScratch) {
                        if (isComponentActive(c)) {
                            GameObject::ScopedComponentIterationGuard compGuard(*c->GetGameObject());
                            c->Update(deltaTime);
                        }
                    }
                }

                if (m_ParallelParticleScratch.size() >= 128u) {
                    JobSystem::ParallelForBatched(size_t(0), m_ParallelParticleScratch.size(), [&](size_t s, size_t e) {
                        for (size_t i = s; i < e; ++i) {
                            m_ParallelParticleScratch[i]->Update(deltaTime);
                        }
                    });
                } else {
                    for (Component* c : m_ParallelParticleScratch) {
                        if (isComponentActive(c)) {
                            GameObject::ScopedComponentIterationGuard compGuard(*c->GetGameObject());
                            c->Update(deltaTime);
                        }
                    }
                }

                auto isAnimatorEntryAlive = [&](const ParallelAnimatorEntry& entry) noexcept -> bool {
                    return entry.updateSlot < m_UpdateComponents.size() &&
                           m_UpdateComponents[entry.updateSlot] == entry.comp &&
                           isComponentActive(entry.comp);
                };

                if (m_ParallelAnimatorScratch.size() >= 128u) {
                    m_ParallelAnimatorDeferred.assign(m_ParallelAnimatorScratch.size(), 0u);
                    JobSystem::ParallelForBatched(size_t(0), m_ParallelAnimatorScratch.size(), [&](size_t s, size_t e) {
                        for (size_t i = s; i < e; ++i) {
                            auto* anim = static_cast<Animator*>(m_ParallelAnimatorScratch[i].comp);
                            if (!anim->UpdateTimeStepParallel(deltaTime)) {
                                m_ParallelAnimatorDeferred[i] = 1u;
                            }
                        }
                    });
                    for (size_t i = 0; i < m_ParallelAnimatorScratch.size(); ++i) {
                        const auto& entry = m_ParallelAnimatorScratch[i];
                        if (m_ParallelAnimatorDeferred[i] && isAnimatorEntryAlive(entry)) {
                            GameObject::ScopedComponentIterationGuard compGuard(*entry.comp->GetGameObject());
                            entry.comp->Update(deltaTime);
                        }
                    }
                } else {
                    for (const auto& entry : m_ParallelAnimatorScratch) {
                        if (isAnimatorEntryAlive(entry)) {
                            GameObject::ScopedComponentIterationGuard compGuard(*entry.comp->GetGameObject());
                            entry.comp->Update(deltaTime);
                        }
                    }
                }
            }
        }

        if (!m_LateUpdateComponents.empty()) {
            struct LateUpdatePhaseGuard {
                uint32_t& depth;
                bool& hasHoles;
                std::vector<Component*>& list;
                LateUpdatePhaseGuard(uint32_t& d, bool& h, std::vector<Component*>& l) noexcept
                    : depth(d), hasHoles(h), list(l) { ++depth; }
                ~LateUpdatePhaseGuard() noexcept {
                    --depth;
                    if (depth == 0u && hasHoles) {
                        size_t write = 0;
                        for (size_t i = 0; i < list.size(); ++i) {
                            if (Component* c = list[i]) {
                                c->m_LateUpdatePhaseIndex = static_cast<uint32_t>(write);
                                list[write++] = c;
                            }
                        }
                        list.resize(write);
                        hasHoles = false;
                    }
                }
            } lateGuard{ m_LateUpdatePhaseIterDepth, m_LateUpdatePhaseHasHoles, m_LateUpdateComponents };

            for (size_t i = 0; i < m_LateUpdateComponents.size(); ++i) {
                Component* comp = m_LateUpdateComponents[i];
                if (!comp || !comp->IsEnabled() || comp->IsPendingRemoval()) continue;
                GameObject* go = comp->GetGameObject();
                if (!go || !go->IsActiveInHierarchy()) continue;
                GameObject::ScopedComponentIterationGuard compGuard(*go);
                comp->LateUpdate(deltaTime);
            }
        }
    }

    if (m_PhysicsWorld && !m_PhysicsWorld->IsRuntimeRunning()) {
        m_PhysicsWorld->UpdateNonRuntime(deltaTime);
    }

    RebuildLightSnapshot();

    if (m_DecalManager) {
        m_DecalManager->Update(deltaTime);
    }

    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_FiniteFireGrid) {
        ENGINE_PROFILE_SCOPE(ProfileCategory::TerrainFireGrid);
        if (!m_CachedChunkManager && m_CachedTerrain) {
            m_FiniteFireGrid->Update(deltaTime);
        } else if (m_FiniteFireGrid->GetActiveFireCount() > 0) {
            m_FiniteFireGrid->Clear();
        }
    }
}

void Scene::UpdateWorldTransforms() {
    auto flushBatch = [this](uint64_t& totalRecomputed) {
        const size_t count = m_TransformDirtyBatch.size();
        if (count == 0u) {
            return;
        }
        if (count >= 128u && JobSystem::IsInitialized()) {
            JobSystem::ParallelFor(count, [this](size_t i) {
                m_TransformDirtyBatch[i]->UpdateWorldMatrixFromParent();
            }, 64u);
        } else {
            for (size_t i = 0; i < count; ++i) {
                m_TransformDirtyBatch[i]->UpdateWorldMatrixFromParent();
            }
        }
        totalRecomputed += static_cast<uint64_t>(count);
        m_TransformDirtyBatch.clear();
    };

    m_TransformLevelCurr.clear();
    m_TransformLevelNext.clear();
    m_TransformDirtyBatch.clear();

    uint64_t recomputed = 0;
    auto collectRoots = [this](const std::vector<std::unique_ptr<GameObject>>& list) {
        for (const auto& goPtr : list) {
            if (!goPtr || goPtr->IsPendingDestroy()) {
                continue;
            }
            Transform* tr = goPtr->GetTransform();
            if (!tr || tr->GetParent()) {
                continue;
            }
            const bool dirty = tr->IsLocallyDirtyOrModified();
            if (!dirty && !tr->HasChildren()) {
                continue;
            }
            if (dirty) {
                m_TransformDirtyBatch.push_back(tr);
            }
            for (Transform* child = tr->GetFirstChild(); child != nullptr; child = child->GetNextSibling()) {
                if (const auto* childGo = child->GetGameObject(); !childGo || !childGo->IsPendingDestroy()) {
                    m_TransformLevelNext.push_back({ child, dirty });
                }
            }
        }
    };
    collectRoots(m_GameObjects);
    collectRoots(m_PendingSpawnQueue);

    flushBatch(recomputed);

    while (!m_TransformLevelNext.empty()) {
        m_TransformLevelCurr.swap(m_TransformLevelNext);
        m_TransformLevelNext.clear();

        for (const TransformLevelEntry& entry : m_TransformLevelCurr) {
            Transform* tr = entry.tr;
            const bool dirty = entry.parentRecomputed || tr->IsLocallyDirtyOrModified() || tr->NeedsParentSync();
            if (dirty) {
                m_TransformDirtyBatch.push_back(tr);
            }
            for (Transform* child = tr->GetFirstChild(); child != nullptr; child = child->GetNextSibling()) {
                if (const auto* childGo = child->GetGameObject(); !childGo || !childGo->IsPendingDestroy()) {
                    m_TransformLevelNext.push_back({ child, dirty });
                }
            }
        }

        flushBatch(recomputed);
    }

    m_LastWorldTransformRecomputeCount = recomputed;
}

void Scene::Render(const PerspectiveCamera* overrideCamera) {
    UpdateWorldTransforms();
    if (m_Renderer) {
        m_Renderer->Render(*this, overrideCamera);
    }
}

void Scene::OnViewportResize(uint32_t width, uint32_t height) {
    ENGINE_CORE_TRACE_FUNC();
    if (width == 0 || height == 0) {
        ENGINE_CORE_WARN("Scene '{}': OnViewportResize with zero dimension ({}x{})", m_Name, width, height);
    }
#ifndef NDEBUG
    else {
        ENGINE_CORE_DEBUG("Scene '{}': OnViewportResize({}x{})", m_Name, width, height);
    }
#endif
    if (m_Renderer) {
        m_Renderer->OnViewportResize(*this, width, height);
    }
}

PerspectiveCamera& Scene::GetCamera() noexcept {
    return m_Renderer->GetCamera();
}

const PerspectiveCamera& Scene::GetCamera() const noexcept {
    return m_Renderer->GetCamera();
}

const PerspectiveCamera& Scene::GetActiveCamera() const {
    return m_Renderer->GetActiveCamera(*this);
}

float Scene::GetOrthographicSize() const noexcept {
    return m_Renderer->GetOrthographicSize();
}

void Scene::SetOrthographicSize(float size) {
    if (m_Renderer) {
        m_Renderer->SetOrthographicSize(size);
    }
}

// ============================================================================
// Facade: Physics Simulation Lifecycle & Queries (delegates to PhysicsWorld2D)
// ============================================================================

void Scene::OnRuntimeStart() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Scene '{}': Runtime starting ({} GameObjects)", m_Name, m_GameObjects.size());
    if (m_PhysicsWorld) {
        m_PhysicsWorld->OnRuntimeStart();
    } else {
        ENGINE_CORE_WARN("Scene '{}': OnRuntimeStart called without PhysicsWorld2D", m_Name);
    }
}

void Scene::OnRuntimeStop() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Scene '{}': Runtime stopping", m_Name);
    if (m_PhysicsWorld) m_PhysicsWorld->OnRuntimeStop();
    if (m_DecalManager) m_DecalManager->Clear();
}

void Scene::UpdateRuntime(float deltaTime) {
    AssertMainThreadAffinity("Scene::UpdateRuntime");
    if (m_PhysicsWorld) {
        ENGINE_PROFILE_SCOPE(ProfileCategory::PhysicsStep);
        m_PhysicsWorld->UpdateRuntime(deltaTime);
    }
    Update(deltaTime);
}

bool Scene::IsRuntimeRunning() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->IsRuntimeRunning() : false;
}

uint32_t Scene::GetPhysicsWorldId() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetPhysicsWorldId() : 0;
}

float Scene::GetPhysicsAlpha() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetPhysicsAlpha() : 0.0f;
}

void Scene::ResetPhysicsAccumulator() noexcept {
    if (m_PhysicsWorld) m_PhysicsWorld->ResetPhysicsAccumulator();
}

void Scene::RegisterRuntimeBody(GameObject* go) {
    if (m_DeferPhysicsRegistration) return;
    if (m_PhysicsWorld) m_PhysicsWorld->RegisterRuntimeBody(go);
}

void Scene::UnregisterRuntimeBody(GameObject* go) {
    if (m_PhysicsWorld) m_PhysicsWorld->UnregisterRuntimeBody(go);
}

void Scene::MarkPhysicsDirty(GameObject* go) {
    if (m_DeferPhysicsRegistration) return;
    if (m_PhysicsWorld) m_PhysicsWorld->MarkPhysicsDirty(go);
}

size_t Scene::GetPendingPhysicsSyncCount() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetPendingPhysicsSyncCount() : 0;
}

void Scene::OverlapCircleXZ(glm::vec2 centerXZ, float radius, uint64_t maskBits, std::vector<GameObject*>& outHits) const {
    if (m_PhysicsWorld) m_PhysicsWorld->OverlapCircleXZ(centerXZ, radius, maskBits, outHits);
}

void Scene::OverlapArcXZ(glm::vec2 originXZ, glm::vec2 forwardXZ, float radius, float halfAngleDegrees, uint64_t maskBits, std::vector<GameObject*>& outHits) const {
    if (m_PhysicsWorld) m_PhysicsWorld->OverlapArcXZ(originXZ, forwardXZ, radius, halfAngleDegrees, maskBits, outHits);
}

bool Scene::RaycastClosestXZ(glm::vec2 startXZ, glm::vec2 endXZ, uint64_t maskBits, RaycastHitXZ& outHit) const {
    return m_PhysicsWorld ? m_PhysicsWorld->RaycastClosestXZ(startXZ, endXZ, maskBits, outHit) : false;
}

IlluminationSample Scene::EvaluateIlluminationAtXZ(glm::vec2 worldXZ) const noexcept {
    return LightQuerySystem::EvaluateIlluminationAtXZ(*this, worldXZ);
}

IlluminationSample Scene::EvaluateIlluminationDetailedXZ(glm::vec2 worldXZ,
                                                         const IlluminationQueryOptions& options) const noexcept {
    return LightQuerySystem::EvaluateIlluminationDetailedXZ(*this, worldXZ, options);
}

void Scene::InvalidateSpatialGrid() noexcept {
    if (m_PhysicsWorld) m_PhysicsWorld->InvalidateSpatialGrid();
}

bool Scene::IsSpatialGridDirty() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->IsSpatialGridDirty() : false;
}

size_t Scene::GetStaticGridCellCount() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetStaticGridCellCount() : 0;
}

size_t Scene::GetStaticColliderCount() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetStaticColliderCount() : 0;
}

uint64_t Scene::GetBox2DParallelTasksDispatched() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetBox2DParallelTasksDispatched() : 0;
}

uint64_t Scene::GetBox2DSerialTasksExecuted() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetBox2DSerialTasksExecuted() : 0;
}

uint64_t Scene::GetBox2DTotalTasks() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetBox2DTotalTasks() : 0;
}

const Scene::Box2DTask* Scene::GetBox2DTaskSlots() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetBox2DTaskSlots() : nullptr;
}

size_t Scene::GetBox2DTaskSlotCount() const noexcept {
    return m_PhysicsWorld ? m_PhysicsWorld->GetBox2DTaskSlotCount() : 0;
}

Scene::ScopedFixedUpdateIterationGuard::ScopedFixedUpdateIterationGuard(Scene& scene) noexcept
    : m_Scene(scene) {
    ++m_Scene.m_FixedUpdateIterDepth;
}

Scene::ScopedFixedUpdateIterationGuard::~ScopedFixedUpdateIterationGuard() noexcept {
    if (m_Scene.m_FixedUpdateIterDepth > 0u) {
        --m_Scene.m_FixedUpdateIterDepth;
        if (m_Scene.m_FixedUpdateIterDepth == 0u && m_Scene.m_FixedUpdateHasHoles) {
            size_t write = 0;
            for (size_t i = 0; i < m_Scene.m_FixedUpdateEntities.size(); ++i) {
                if (GameObject* go = m_Scene.m_FixedUpdateEntities[i]) {
                    go->m_FixedUpdateIndex = static_cast<uint32_t>(write);
                    m_Scene.m_FixedUpdateEntities[write++] = go;
                }
            }
            m_Scene.m_FixedUpdateEntities.resize(write);
            m_Scene.m_FixedUpdateHasHoles = false;
        }
    }
}

void Scene::RegisterFixedUpdateEntity(GameObject* go) {
    if (!go || go->IsPendingDestroy()) return;
    if (m_IterationDepth > 0 || m_FixedUpdateIterDepth > 0) {
        if (go->m_FixedUpdateIndex == GameObject::kInvalidRegistryIndex && !go->m_PendingFixedUpdateAdd) {
            go->m_PendingFixedUpdateAdd = true;
            m_PendingFixedUpdateAdditions.push_back(go);
        }
    } else if (go->m_FixedUpdateIndex == GameObject::kInvalidRegistryIndex) {
        go->m_FixedUpdateIndex = static_cast<uint32_t>(m_FixedUpdateEntities.size());
        m_FixedUpdateEntities.push_back(go);
    }
}

void Scene::UnregisterFixedUpdateEntity(GameObject* go) {
    if (!go) return;
    if (go->m_PendingFixedUpdateAdd) {
        go->m_PendingFixedUpdateAdd = false;
        std::erase(m_PendingFixedUpdateAdditions, go);
    }
    const uint32_t idx = go->m_FixedUpdateIndex;
    if (idx != GameObject::kInvalidRegistryIndex && idx < m_FixedUpdateEntities.size() && m_FixedUpdateEntities[idx] == go) {
        if (m_FixedUpdateIterDepth > 0u) {
            m_FixedUpdateEntities[idx] = nullptr;
            m_FixedUpdateHasHoles = true;
        } else {
            GameObject* back = m_FixedUpdateEntities.back();
            m_FixedUpdateEntities[idx] = back;
            if (back) {
                back->m_FixedUpdateIndex = idx;
            }
            m_FixedUpdateEntities.pop_back();
        }
    }
    go->m_FixedUpdateIndex = GameObject::kInvalidRegistryIndex;
}

void Scene::SyncComponentPhases(Component* comp) noexcept {
    if (!comp) return;
    if (!comp->HasOverriddenStart() && !comp->HasOverriddenUpdate() && !comp->HasOverriddenLateUpdate()) {
        return;
    }

    GameObject* go = comp->GetGameObject();
    const bool active = go && go->GetScene() == this && !go->IsPendingDestroy() &&
                        go->IsActiveInHierarchy() && comp->IsEnabled() && !comp->IsPendingRemoval();
    const bool wantStart = active && comp->HasOverriddenStart() && !comp->HasStarted();
    const bool wantUpdate = active && comp->HasOverriddenUpdate();
    const bool wantLate = active && comp->HasOverriddenLateUpdate();

    if (wantStart) {
        RegisterPhaseEntry(m_PendingStartComponents, comp->m_StartPhaseIndex, comp);
    } else if (comp->m_StartPhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_PendingStartComponents, &Component::m_StartPhaseIndex,
                            comp, comp->m_StartPhaseIndex, m_StartPhaseIterDepth > 0u, m_StartPhaseHasHoles);
    }

    if (wantUpdate) {
        RegisterPhaseEntry(m_UpdateComponents, comp->m_UpdatePhaseIndex, comp);
    } else if (comp->m_UpdatePhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_UpdateComponents, &Component::m_UpdatePhaseIndex,
                            comp, comp->m_UpdatePhaseIndex, m_UpdatePhaseIterDepth > 0u, m_UpdatePhaseHasHoles);
    }

    if (wantLate) {
        RegisterPhaseEntry(m_LateUpdateComponents, comp->m_LateUpdatePhaseIndex, comp);
    } else if (comp->m_LateUpdatePhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_LateUpdateComponents, &Component::m_LateUpdatePhaseIndex,
                            comp, comp->m_LateUpdatePhaseIndex, m_LateUpdatePhaseIterDepth > 0u, m_LateUpdatePhaseHasHoles);
    }
}

void Scene::UnregisterComponentPhases(Component* comp) noexcept {
    if (!comp) return;
    if (comp->m_StartPhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_PendingStartComponents, &Component::m_StartPhaseIndex,
                            comp, comp->m_StartPhaseIndex, m_StartPhaseIterDepth > 0u, m_StartPhaseHasHoles);
    }
    if (comp->m_UpdatePhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_UpdateComponents, &Component::m_UpdatePhaseIndex,
                            comp, comp->m_UpdatePhaseIndex, m_UpdatePhaseIterDepth > 0u, m_UpdatePhaseHasHoles);
    }
    if (comp->m_LateUpdatePhaseIndex != Component::kInvalidPhaseIndex) {
        RemoveFromPhaseList(m_LateUpdateComponents, &Component::m_LateUpdatePhaseIndex,
                            comp, comp->m_LateUpdatePhaseIndex, m_LateUpdatePhaseIterDepth > 0u, m_LateUpdatePhaseHasHoles);
    }
}

void Scene::FlushPendingComponentStarts() {
    if (m_PendingStartComponents.empty()) return;
    struct StartPhaseGuard {
        uint32_t& depth;
        bool& hasHoles;
        std::vector<Component*>& list;
        StartPhaseGuard(uint32_t& d, bool& h, std::vector<Component*>& l) noexcept
            : depth(d), hasHoles(h), list(l) { ++depth; }
        ~StartPhaseGuard() noexcept {
            --depth;
            if (depth == 0u && hasHoles) {
                size_t write = 0;
                for (size_t i = 0; i < list.size(); ++i) {
                    if (Component* c = list[i]) {
                        c->m_StartPhaseIndex = static_cast<uint32_t>(write);
                        list[write++] = c;
                    }
                }
                list.resize(write);
                hasHoles = false;
            }
        }
    } startGuard{ m_StartPhaseIterDepth, m_StartPhaseHasHoles, m_PendingStartComponents };

    for (size_t i = 0; i < m_PendingStartComponents.size(); ++i) {
        Component* comp = m_PendingStartComponents[i];
        if (!comp) continue;
        m_PendingStartComponents[i] = nullptr;
        m_StartPhaseHasHoles = true;
        comp->m_StartPhaseIndex = Component::kInvalidPhaseIndex;
        if (!comp->IsEnabled() || comp->IsPendingRemoval() || comp->HasStarted()) continue;
        GameObject* go = comp->GetGameObject();
        if (!go || !go->IsActiveInHierarchy()) continue;
        GameObject::ScopedComponentIterationGuard compGuard(*go);
        comp->SetStarted(true);
        comp->Start();
    }
}

void Scene::RegisterPointLightEntity(GameObject* go) {
    if (!go || go->GetScene() != this || go->IsPendingDestroy() || go->IsDestroyed()) {
        return;
    }
    if (go->m_PointLightIndex == GameObject::kInvalidRegistryIndex) {
        go->m_PointLightIndex = static_cast<uint32_t>(m_PointLightEntities.size());
        m_PointLightEntities.push_back(go);
        m_LightSnapshotDirty = true;
    }
}

void Scene::UnregisterPointLightEntity(GameObject* go) noexcept {
    if (!go) return;
    const uint32_t idx = go->m_PointLightIndex;
    if (idx != GameObject::kInvalidRegistryIndex && idx < m_PointLightEntities.size() && m_PointLightEntities[idx] == go) {
        GameObject* back = m_PointLightEntities.back();
        m_PointLightEntities[idx] = back;
        back->m_PointLightIndex = idx;
        m_PointLightEntities.pop_back();
        m_LightSnapshotDirty = true;
    }
    go->m_PointLightIndex = GameObject::kInvalidRegistryIndex;
}

void Scene::RebuildLightSnapshot() {
    m_PackedLights.clear();
    for (auto& [key, bucket] : m_LightGrid) {
        (void)key;
        bucket.clear();
    }

    const float timeNow = Time::GetTotalTime();
    m_LightSnapshotTime = timeNow;
    m_LightSnapshotDirty = false;

    static const auto kPointLightMask = Detail::GetComponentTypeMask<PointLightComponent>();
    m_PackedLights.reserve(m_PointLightEntities.size());

    for (GameObject* go : m_PointLightEntities) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
            continue;
        }
        if (!(go->GetComponentMask() & kPointLightMask)) {
            continue;
        }
        const auto* pl = go->GetComponent<PointLightComponent>();
        if (!pl || !pl->IsEnabled() || pl->Radius <= 0.0f || pl->Intensity <= 0.0f) {
            continue;
        }
        const Transform* transform = go->GetTransform();
        const glm::vec3 worldPos = transform ? transform->GetWorldPosition() : glm::vec3(0.0f);
        if (!std::isfinite(worldPos.x) || !std::isfinite(worldPos.z)) {
            continue;
        }

        const float safeRadius = std::max(0.05f, pl->Radius);
        const float effIntensity = pl->EvaluateEffectiveIntensity(timeNow, static_cast<uint32_t>(go->GetUUID()));

        PackedPointLight packed;
        packed.Entity = go;
        packed.WorldXZ = { worldPos.x, worldPos.z };
        packed.Radius = safeRadius;
        packed.RadiusSq = safeRadius * safeRadius;
        packed.InvRadius = 1.0f / safeRadius;
        packed.Intensity = std::max(0.0f, pl->Intensity);
        packed.EffectiveIntensity = effIntensity;
        packed.Falloff = pl->Falloff;
        packed.Semantic = pl->Semantic;
        packed.Priority = pl->Priority;
        packed.CastShadows = pl->CastShadows;

        const uint32_t packedIdx = static_cast<uint32_t>(m_PackedLights.size());
        m_PackedLights.push_back(packed);

        const int32_t minCX = static_cast<int32_t>(std::floor((packed.WorldXZ.x - safeRadius) / kLightGridCellSize));
        const int32_t maxCX = static_cast<int32_t>(std::floor((packed.WorldXZ.x + safeRadius) / kLightGridCellSize));
        const int32_t minCZ = static_cast<int32_t>(std::floor((packed.WorldXZ.y - safeRadius) / kLightGridCellSize));
        const int32_t maxCZ = static_cast<int32_t>(std::floor((packed.WorldXZ.y + safeRadius) / kLightGridCellSize));
        for (int32_t cz = minCZ; cz <= maxCZ; ++cz) {
            for (int32_t cx = minCX; cx <= maxCX; ++cx) {
                m_LightGrid[GetCellKey(cx, cz)].push_back(packedIdx);
            }
        }
    }
}

CameraComponent* Scene::GetActiveCameraComponent() const noexcept {
    if (m_CameraCacheDirty) {
        m_ActiveCameraCache = nullptr;
        for (const auto& go : m_GameObjects) {
            if (!go || !go->HasComponent<CameraComponent>() || !go->IsActiveInHierarchy()) {
                continue;
            }
            if (auto* cam = go->GetComponent<CameraComponent>(); cam && cam->IsEnabled()) {
                m_ActiveCameraCache = cam;
                break;
            }
        }
        m_CameraCacheDirty = false;
    }
    return m_ActiveCameraCache;
}

void Scene::RefreshTerrainCache() const noexcept {
    m_CachedChunkManager = nullptr;
    m_CachedTerrain = nullptr;
    m_CachedTerrainTransform = nullptr;

    for (const auto& go : m_GameObjects) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) continue;
        if (auto* tcm = go->GetComponent<TerrainChunkManager>()) {
            m_CachedChunkManager = tcm;
            break;
        }
    }

    if (!m_CachedChunkManager) {
        for (const auto& go : m_GameObjects) {
            if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) continue;
            if (auto* tc = go->GetComponent<TerrainComponent>()) {
                m_CachedTerrain = tc;
                m_CachedTerrainTransform = go->GetTransform();
                break;
            }
        }
    }

    m_TerrainCacheDirty = false;
    ENGINE_CORE_DEBUG("Scene '{}': Refreshed terrain cache (chunkManager={}, finiteTerrain={})",
                      m_Name, m_CachedChunkManager != nullptr, m_CachedTerrain != nullptr);
}

const WorldBiomeGenerator* Scene::GetActiveBiomeGenerator() const noexcept {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    return m_CachedChunkManager ? m_CachedChunkManager->GetBiomeGenerator() : nullptr;
}

SurfaceSample Scene::SampleSurfaceAtXZ(float worldX, float worldZ) const noexcept {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        return m_CachedChunkManager->SampleSurfaceAtXZ(worldX, worldZ);
    }
    if (m_CachedTerrain) {
        const glm::vec3 origin = m_CachedTerrainTransform ? m_CachedTerrainTransform->GetWorldPosition() : glm::vec3(0.0f);
        const glm::vec3 scale = m_CachedTerrainTransform ? m_CachedTerrainTransform->scale : glm::vec3(1.0f);
        SurfaceSample sample = m_CachedTerrain->SampleSurfaceAtXZ(worldX, worldZ, origin, scale);
        sample.IsBurning = m_FiniteFireGrid ? m_FiniteFireGrid->IsBurningAtXZ(worldX, worldZ) : false;
        return sample;
    }
    return SurfaceSample{};
}

void Scene::PaintMaterialWorld(const glm::vec2& centerXZ, uint32_t layerIdx, float radius, float strength) {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        m_CachedChunkManager->PaintMaterialWorld(centerXZ, layerIdx, radius, strength);
        return;
    }
    if (m_CachedTerrain) {
        const glm::vec3 origin = m_CachedTerrainTransform ? m_CachedTerrainTransform->GetWorldPosition() : glm::vec3(0.0f);
        const glm::vec3 scale = m_CachedTerrainTransform ? m_CachedTerrainTransform->scale : glm::vec3(1.0f);
        m_CachedTerrain->PaintMaterialWorld(centerXZ, layerIdx, radius, strength, origin, scale);
        return;
    }
}

void Scene::IgniteAtXZ(const glm::vec2& centerXZ, float radius) {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        m_CachedChunkManager->IgniteAtXZ(centerXZ, radius);
    } else if (m_CachedTerrain && m_FiniteFireGrid) {
        m_FiniteFireGrid->IgniteAtXZ(centerXZ, radius);
    }
}

void Scene::ExtinguishAtXZ(const glm::vec2& centerXZ, float radius) {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        m_CachedChunkManager->ExtinguishAtXZ(centerXZ, radius);
    } else if (m_CachedTerrain && m_FiniteFireGrid) {
        m_FiniteFireGrid->ExtinguishAtXZ(centerXZ, radius);
    }
}

void Scene::ExtinguishInBoundsXZ(const glm::vec2& minXZ, const glm::vec2& maxXZ) {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        m_CachedChunkManager->ExtinguishInBoundsXZ(minXZ, maxXZ);
    } else if (m_CachedTerrain && m_FiniteFireGrid) {
        m_FiniteFireGrid->ExtinguishInBoundsXZ(minXZ, maxXZ);
    }
}

const TerrainFireGrid* Scene::GetActiveFireGrid() const noexcept {
    if (m_TerrainCacheDirty) {
        RefreshTerrainCache();
    }
    if (m_CachedChunkManager) {
        return &m_CachedChunkManager->GetFireGrid();
    }
    if (m_CachedTerrain && m_FiniteFireGrid) {
        return m_FiniteFireGrid.get();
    }
    return nullptr;
}

bool Scene::HasActiveFire() const noexcept {
    const TerrainFireGrid* grid = GetActiveFireGrid();
    return grid && grid->GetActiveFireCount() > 0;
}

bool Scene::IsBurningAtXZ(float worldX, float worldZ) const noexcept {
    const TerrainFireGrid* grid = GetActiveFireGrid();
    return grid ? grid->IsBurningAtXZ(worldX, worldZ) : false;
}

} // namespace Engine
