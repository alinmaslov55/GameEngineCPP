#ifndef SCENE_SCENE_H
#define SCENE_SCENE_H

#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Scene/ECS/EntityTag.h"
#include "Engine/Scene/LightQuerySystem.h"
#include "Engine/Terrain/SurfaceSample.h"
#include "Engine/Physics/Box2DTask.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Core/Jobs/ThreadAffinity.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <string>
#include <thread>
#include <vector>
#include <memory>
#include <utility>
#include <unordered_map>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace Engine {

class PhysicsWorld2D;
class EntityPoolManager;
class SceneRenderer;
class DecalManager;
class Prefab;
class CameraComponent;
class TerrainChunkManager;
class TerrainComponent;
class TerrainFireGrid;
class WorldBiomeGenerator;
struct RaycastHitXZ;

/// @brief Core Scene orchestrator coordinating entity lifecycle (ECS), UUID indexing,
/// and delegating physics, object pooling, and rendering pipelines to cohesive subsystems.
class Scene {
public:
    explicit Scene(const std::string& name = "Untitled Scene");
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    Scene(Scene&&) = delete;
    Scene& operator=(Scene&&) = delete;

    // Subsystem accessors (SRP & DIP)
    [[nodiscard]] uint64_t GetInstanceId() const noexcept;
    [[nodiscard]] PhysicsWorld2D& GetPhysicsWorld() noexcept;
    [[nodiscard]] const PhysicsWorld2D& GetPhysicsWorld() const noexcept;
    [[nodiscard]] EntityPoolManager& GetPoolManager() noexcept;
    [[nodiscard]] const EntityPoolManager& GetPoolManager() const noexcept;
    [[nodiscard]] SceneRenderer& GetRenderer() noexcept;
    [[nodiscard]] const SceneRenderer& GetRenderer() const noexcept;
    [[nodiscard]] DecalManager& GetDecalManager() noexcept;
    [[nodiscard]] const DecalManager& GetDecalManager() const noexcept;

    // Entity lifecycle and UUID lookup
    GameObject* CreateGameObject(const std::string& name);
    GameObject* CreateGameObjectWithUUID(uint64_t uuid, const std::string& name);
    void DestroyGameObject(GameObject* gameObject);
    void FlushEntityLifecycleQueues();
    [[nodiscard]] GameObject* FindGameObjectByUUID(uint64_t uuid) const noexcept;
    [[nodiscard]] std::span<GameObject* const> GetActiveEntitiesWithTag(EntityTag tag) const noexcept;
    void FindGameObjectsWithTag(EntityTag tag, std::vector<GameObject*>& out) const;
    [[nodiscard]] std::vector<GameObject*> FindGameObjectsWithTag(EntityTag tag) const;
    [[nodiscard]] GameObject* FindFirstGameObjectWithTag(EntityTag tag) const noexcept;
    void SyncTagBucket(GameObject* go) noexcept;
    void RemoveFromTagBucket(GameObject* go) noexcept;
    void FindGameObjectsInLayer(uint32_t layerMask, std::vector<GameObject*>& out) const;
    [[nodiscard]] std::vector<GameObject*> FindGameObjectsInLayer(uint32_t layerMask) const;
    [[nodiscard]] size_t GetEntityUUIDMapCount() const noexcept;
    [[nodiscard]] size_t GetTempChildrenScratchCapacity() const noexcept;
    [[nodiscard]] const std::vector<std::unique_ptr<GameObject>>& GetGameObjects() const noexcept;
    [[nodiscard]] const std::vector<std::unique_ptr<GameObject>>& GetPendingSpawnGameObjects() const noexcept;

    // Iteration safety guard
    [[nodiscard]] bool IsIteratingEntities() const noexcept;
    void SetIsIteratingEntities(bool iterating) noexcept;
    [[nodiscard]] uint32_t GetIterationDepth() const noexcept;
    void BeginIteration() noexcept;
    void EndIteration();

    class ScopedIterationGuard {
    public:
        explicit ScopedIterationGuard(Scene& scene) noexcept;
        ~ScopedIterationGuard();
        ScopedIterationGuard(const ScopedIterationGuard&) = delete;
        ScopedIterationGuard& operator=(const ScopedIterationGuard&) = delete;
        ScopedIterationGuard(ScopedIterationGuard&&) = delete;
        ScopedIterationGuard& operator=(ScopedIterationGuard&&) = delete;

    private:
        Scene& m_Scene;
    };

    class ScopedDeferPhysicsRegistration {
    public:
        explicit ScopedDeferPhysicsRegistration(Scene& scene) noexcept;
        ~ScopedDeferPhysicsRegistration() noexcept;
        ScopedDeferPhysicsRegistration(const ScopedDeferPhysicsRegistration&) = delete;
        ScopedDeferPhysicsRegistration& operator=(const ScopedDeferPhysicsRegistration&) = delete;
        ScopedDeferPhysicsRegistration(ScopedDeferPhysicsRegistration&&) = delete;
        ScopedDeferPhysicsRegistration& operator=(ScopedDeferPhysicsRegistration&&) = delete;

    private:
        Scene& m_Scene;
        bool m_PreviousState;
    };

    [[nodiscard]] bool IsPhysicsRegistrationDeferred() const noexcept;

    // Prefab instantiation with recursive UUID remapping and world positioning
    GameObject* InstantiatePrefab(const Prefab& prefab, const glm::vec3& worldPos = glm::vec3(0.0f));

    // Facade: Object Pooling (delegates to EntityPoolManager)
    void PrewarmPool(std::string_view poolKey, const Prefab& prefab, uint32_t count);
    GameObject* AcquirePooled(std::string_view poolKey, const Prefab& prefab, const glm::vec3& worldPos = glm::vec3(0.0f));
    void ReleaseToPool(std::string_view poolKey, GameObject* instance);
    void ReleaseToPool(GameObject* instance);
    void PropagatePoolAcquire(GameObject* root);
    void PropagatePoolRelease(GameObject* root);
    [[nodiscard]] size_t GetPoolFreeCount(std::string_view poolKey) const noexcept;
    [[nodiscard]] size_t GetPoolTotalCount(std::string_view poolKey) const noexcept;
    void ClearPool(std::string_view poolKey);
    void ClearAllPools();

    // Lifecycle loop
    void Update(float deltaTime);
    void UpdateWorldTransforms();
    [[nodiscard]] uint64_t GetLastWorldTransformRecomputeCount() const noexcept { return m_LastWorldTransformRecomputeCount; }
    void Render(const PerspectiveCamera* overrideCamera = nullptr);
    void OnViewportResize(uint32_t width, uint32_t height);

    // Facade: Physics simulation lifecycle & queries (delegates to PhysicsWorld2D)
    void OnRuntimeStart();
    void OnRuntimeStop();
    void UpdateRuntime(float deltaTime);
    [[nodiscard]] bool IsRuntimeRunning() const noexcept;
    [[nodiscard]] uint32_t GetPhysicsWorldId() const noexcept;
    [[nodiscard]] float GetPhysicsAlpha() const noexcept;
    void ResetPhysicsAccumulator() noexcept;

    void RegisterRuntimeBody(GameObject* go);
    void UnregisterRuntimeBody(GameObject* go);
    void MarkPhysicsDirty(GameObject* go);
    [[nodiscard]] size_t GetPendingPhysicsSyncCount() const noexcept;

    void OverlapCircleXZ(glm::vec2 centerXZ, float radius, uint64_t maskBits, std::vector<GameObject*>& outHits) const;
    void OverlapArcXZ(glm::vec2 originXZ, glm::vec2 forwardXZ, float radius, float halfAngleDegrees, uint64_t maskBits, std::vector<GameObject*>& outHits) const;
    bool RaycastClosestXZ(glm::vec2 startXZ, glm::vec2 endXZ, uint64_t maskBits, RaycastHitXZ& outHit) const;

    // CPU Illumination & Umbral Visibility Queries (LGT-03)
    [[nodiscard]] IlluminationSample EvaluateIlluminationAtXZ(glm::vec2 worldXZ) const noexcept;
    [[nodiscard]] IlluminationSample EvaluateIlluminationDetailedXZ(glm::vec2 worldXZ,
                                                                    const IlluminationQueryOptions& options) const noexcept;

    // CPU Surface & Fire Simulation Queries
    [[nodiscard]] SurfaceSample SampleSurfaceAtXZ(float worldX, float worldZ) const noexcept;
    void PaintMaterialWorld(const glm::vec2& centerXZ, uint32_t layerIdx, float radius, float strength = 1.0f);
    void IgniteAtXZ(const glm::vec2& centerXZ, float radius);
    void ExtinguishAtXZ(const glm::vec2& centerXZ, float radius);
    void ExtinguishInBoundsXZ(const glm::vec2& minXZ, const glm::vec2& maxXZ);
    [[nodiscard]] bool IsBurningAtXZ(float worldX, float worldZ) const noexcept;
    [[nodiscard]] bool HasActiveFire() const noexcept;
    [[nodiscard]] const TerrainFireGrid* GetActiveFireGrid() const noexcept;
    [[nodiscard]] uint64_t GetFrameTick() const noexcept;
    void InvalidateTerrainCache() noexcept;
    [[nodiscard]] bool IsTerrainCacheDirty() const noexcept;
    void RefreshTerrainCache() const noexcept;
    void InvalidateCameraCache() noexcept;
    [[nodiscard]] CameraComponent* GetActiveCameraComponent() const noexcept;
    [[nodiscard]] TerrainFireGrid* GetFiniteFireGrid() noexcept;
    [[nodiscard]] const TerrainFireGrid* GetFiniteFireGrid() const noexcept;
    [[nodiscard]] const WorldBiomeGenerator* GetActiveBiomeGenerator() const noexcept;

    // FixedUpdate entity registry
    class ScopedFixedUpdateIterationGuard {
    public:
        explicit ScopedFixedUpdateIterationGuard(Scene& scene) noexcept;
        ~ScopedFixedUpdateIterationGuard() noexcept;
        ScopedFixedUpdateIterationGuard(const ScopedFixedUpdateIterationGuard&) = delete;
        ScopedFixedUpdateIterationGuard& operator=(const ScopedFixedUpdateIterationGuard&) = delete;
        ScopedFixedUpdateIterationGuard(ScopedFixedUpdateIterationGuard&&) = delete;
        ScopedFixedUpdateIterationGuard& operator=(ScopedFixedUpdateIterationGuard&&) = delete;

    private:
        Scene& m_Scene;
    };

    [[nodiscard]] const std::vector<GameObject*>& GetFixedUpdateEntities() const noexcept;
    void RegisterFixedUpdateEntity(GameObject* go);
    void UnregisterFixedUpdateEntity(GameObject* go);

    // PointLight entity registry for O(N_lights) illumination queries
    [[nodiscard]] const std::vector<GameObject*>& GetPointLightEntities() const noexcept;
    void RegisterPointLightEntity(GameObject* go);
    void UnregisterPointLightEntity(GameObject* go) noexcept;
    void RebuildLightSnapshot();
    void InvalidateLightSnapshot() noexcept;
    [[nodiscard]] bool HasValidLightSnapshot() const noexcept;
    [[nodiscard]] float GetLightSnapshotTime() const noexcept;
    [[nodiscard]] const std::vector<PackedPointLight>& GetPackedLights() const noexcept;
    [[nodiscard]] const std::unordered_map<uint64_t, std::vector<uint32_t>>& GetLightGrid() const noexcept;
    static constexpr float kLightGridCellSize = 4.0f;

    // Dense component phase registries (Start / Update / LateUpdate)
    void SyncComponentPhases(Component* comp) noexcept;
    void UnregisterComponentPhases(Component* comp) noexcept;
    void FlushPendingComponentStarts();
    [[nodiscard]] size_t GetUpdatePhaseCount() const noexcept;
    [[nodiscard]] size_t GetLateUpdatePhaseCount() const noexcept;

    // Facade: Camera & Viewport (delegates to SceneRenderer)
    [[nodiscard]] PerspectiveCamera& GetCamera() noexcept;
    [[nodiscard]] const PerspectiveCamera& GetCamera() const noexcept;
    [[nodiscard]] const PerspectiveCamera& GetActiveCamera() const;
    [[nodiscard]] float GetOrthographicSize() const noexcept;
    void SetOrthographicSize(float size);

    // Spatial hash grid facade
    static constexpr float kSpatialCellSize = 2.0f;
    [[nodiscard]] static constexpr uint64_t GetCellKey(int32_t cx, int32_t cz) noexcept {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
               static_cast<uint64_t>(static_cast<uint32_t>(cz));
    }
    void InvalidateSpatialGrid() noexcept;
    [[nodiscard]] bool IsSpatialGridDirty() const noexcept;
    [[nodiscard]] size_t GetStaticGridCellCount() const noexcept;
    [[nodiscard]] size_t GetStaticColliderCount() const noexcept;

    // Box2D task pool diagnostics facade
    using Box2DTask = ::Engine::Box2DTask;
    static constexpr size_t kMaxBox2DTasks = Engine::kMaxBox2DTasks;
    [[nodiscard]] uint64_t GetBox2DParallelTasksDispatched() const noexcept;
    [[nodiscard]] uint64_t GetBox2DSerialTasksExecuted() const noexcept;
    [[nodiscard]] uint64_t GetBox2DTotalTasks() const noexcept;
    [[nodiscard]] const Box2DTask* GetBox2DTaskSlots() const noexcept;
    [[nodiscard]] size_t GetBox2DTaskSlotCount() const noexcept;

    // Metadata
    [[nodiscard]] const std::string& GetName() const noexcept;
    void SetName(const std::string& name);

    // Debug owner-thread affinity enforcement
    void AssertMainThreadAffinity([[maybe_unused]] const char* operation) const noexcept;
    [[nodiscard]] bool IsOnOwnerThread() const noexcept;

private:
    friend class EntityPoolManager;
    static void AppendToSceneEntityList(std::vector<std::unique_ptr<GameObject>>& vec,
                                         std::unique_ptr<GameObject> go);
    std::unique_ptr<GameObject> ExtractEntityForPool(GameObject* go);
    void ReattachEntityFromPool(std::unique_ptr<GameObject> entity);
    void TransferPooledEntityOwnershipForDestroy(std::unique_ptr<GameObject> entity);

#ifndef NDEBUG
    std::thread::id m_OwnerThreadId{ std::this_thread::get_id() };
#endif
    std::string m_Name;

    // Subsystems (declared before entity storage so reverse member destruction destroys entities first)
    std::unique_ptr<PhysicsWorld2D> m_PhysicsWorld;
    std::unique_ptr<EntityPoolManager> m_PoolManager;
    std::unique_ptr<SceneRenderer> m_Renderer;
    std::unique_ptr<DecalManager> m_DecalManager;
    std::unique_ptr<TerrainFireGrid> m_FiniteFireGrid;

    std::vector<Transform*> m_TempChildrenScratch;
    std::unordered_map<uint64_t, GameObject*> m_EntityUUIDMap;
    std::vector<GameObject*> m_PendingDestroyQueue;
    std::vector<std::unique_ptr<GameObject>> m_PendingDestroyOwnedEntities;
    std::vector<std::unique_ptr<GameObject>> m_GameObjects;
    std::vector<std::unique_ptr<GameObject>> m_PendingSpawnQueue;
    uint32_t m_IterationDepth = 0;
    bool m_DeferPhysicsRegistration = false;

    // Terrain fast-lookup cache for O(1) surface queries
    mutable TerrainChunkManager* m_CachedChunkManager{ nullptr };
    mutable TerrainComponent* m_CachedTerrain{ nullptr };
    mutable Transform* m_CachedTerrainTransform{ nullptr };
    mutable bool m_TerrainCacheDirty{ true };

    // Active physics & scripted entity registry for FixedUpdate
    std::vector<GameObject*> m_FixedUpdateEntities;
    std::vector<GameObject*> m_PendingFixedUpdateAdditions;
    uint32_t m_FixedUpdateIterDepth{ 0 };
    bool m_FixedUpdateHasHoles{ false };

    // Active PointLight entity registry for O(N_lights) queries
    std::vector<GameObject*> m_PointLightEntities;
    std::vector<PackedPointLight> m_PackedLights;
    std::unordered_map<uint64_t, std::vector<uint32_t>> m_LightGrid;
    bool m_LightSnapshotDirty{ true };
    float m_LightSnapshotTime{ -1.0f };

    // O(1) Tag buckets & cached active camera
    std::array<std::vector<GameObject*>, kEntityTagCount> m_TagBuckets;
    mutable CameraComponent* m_ActiveCameraCache{ nullptr };
    mutable bool m_CameraCacheDirty{ true };

    // Dense active component phase lists (only active/enabled components overriding each phase)
    std::vector<Component*> m_PendingStartComponents;
    std::vector<Component*> m_UpdateComponents;
    std::vector<Component*> m_LateUpdateComponents;
    uint32_t m_StartPhaseIterDepth{ 0 };
    uint32_t m_UpdatePhaseIterDepth{ 0 };
    uint32_t m_LateUpdatePhaseIterDepth{ 0 };
    bool m_StartPhaseHasHoles{ false };
    bool m_UpdatePhaseHasHoles{ false };
    bool m_LateUpdatePhaseHasHoles{ false };
    uint64_t m_FrameTick{ 0 };
    uint64_t m_InstanceId{ 0 };
    struct TransformLevelEntry {
        Transform* tr{ nullptr };
        bool parentRecomputed{ false };
    };
    std::vector<TransformLevelEntry> m_TransformLevelCurr;
    std::vector<TransformLevelEntry> m_TransformLevelNext;
    std::vector<Transform*> m_TransformDirtyBatch;
    uint64_t m_LastWorldTransformRecomputeCount{ 0 };
    struct ParallelAnimatorEntry {
        Component* comp{ nullptr };
        uint32_t updateSlot{ Component::kInvalidPhaseIndex };
    };
    std::vector<Component*> m_ParallelSquashScratch;
    std::vector<Component*> m_ParallelParticleScratch;
    std::vector<ParallelAnimatorEntry> m_ParallelAnimatorScratch;
    std::vector<uint8_t> m_ParallelAnimatorDeferred;
};

} // namespace Engine

#endif // SCENE_SCENE_H
