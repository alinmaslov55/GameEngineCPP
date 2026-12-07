# ECS Lifecycle, Transform Sockets, Prefabs, Pooling & Serialization Guide (`DOC-03`)

> **Scope:** Entity/component lifecycle guarantees, bitmask & tag indexing, intrusive transform hierarchies, attachment sockets, prefab instantiation, object pooling, and JSON scene serialization.  
> **Key Headers:** [Component.h](../../Engine/include/Engine/Scene/ECS/Component.h) · [GameObject.h](../../Engine/include/Engine/Scene/ECS/GameObject.h) · [Transform.h](../../Engine/include/Engine/Scene/ECS/Transform.h) · [ComponentMask128.h](../../Engine/include/Engine/Scene/ECS/ComponentMask128.h) · [EntityTag.h](../../Engine/include/Engine/Scene/ECS/EntityTag.h) · [Scene.h](../../Engine/include/Engine/Scene/Scene.h) · [Prefab.h](../../Engine/include/Engine/Scene/Prefab.h) · [EntityPoolManager.h](../../Engine/include/Engine/Scene/EntityPoolManager.h) · [SceneSerializer.h](../../Engine/include/Engine/Scene/Serialization/SceneSerializer.h)  
> **Verification Suites:** [DeferredLifecycleTests.cpp](../../Tests/src/Scene/DeferredLifecycleTests.cpp) · [TransformHierarchyTests.cpp](../../Tests/src/Scene/TransformHierarchyTests.cpp) · [PrefabTests.cpp](../../Tests/src/Scene/PrefabTests.cpp) · [EntityPoolManagerTests.cpp](../../Tests/src/Scene/EntityPoolManagerTests.cpp) · [TagsAndLayersTests.cpp](../../Tests/src/Scene/TagsAndLayersTests.cpp) · [SceneSerializerCoreTests.cpp](../../Tests/src/Scene/SceneSerializerCoreTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. `GameObject` & `Component` Lifecycle State Machine (`ECS-01`)

Every `Component` ([Component.h](../../Engine/include/Engine/Scene/ECS/Component.h)) and `GameObject` ([GameObject.h](../../Engine/include/Engine/Scene/ECS/GameObject.h)) transitions deterministically through creation, active simulation, pooling, and destruction:

```mermaid
stateDiagram-v2
    [*] --> Created: CreateGameObject() / AddComponent()
    Created --> AwakeCalled: Awake()
    AwakeCalled --> Enabled: Active & Enabled -> OnEnable()
    Enabled --> Started: FlushPendingComponentStarts() -> Start()
    Started --> Simulating: FixedUpdate() / Update() / LateUpdate()
    Simulating --> Disabled: SetActive(false) / SetEnabled(false) -> OnDisable()
    Disabled --> Enabled: SetActive(true) / SetEnabled(true) -> OnEnable()

    Simulating --> PooledInactive: ReleaseToPool() -> OnPoolRelease() + OnDisable()
    PooledInactive --> Simulating: AcquirePooled() -> OnEnable() + OnPoolAcquire()

    Simulating --> PendingDestroy: DestroyGameObject() / RemoveComponent()
    Disabled --> PendingDestroy: DestroyGameObject()
    PendingDestroy --> Destroyed: FlushEntityLifecycleQueues() -> OnDisable() + OnDestroy()
    Destroyed --> [*]
```

### 1.1 Deferred Lifecycle & Iteration Safety

- **Queueing During Iteration:** `Scene::Update()`, `Scene::UpdateRuntime()`, and `PhysicsWorld2D::UpdateRuntime()` hold a `Scene::ScopedIterationGuard` (`m_IterationDepth > 0`) and phase guards (`m_StartPhaseIterDepth`, `m_UpdatePhaseIterDepth`, `m_LateUpdatePhaseIterDepth`, `m_FixedUpdateIterDepth`).
  - Calling `Scene::CreateGameObject()` while iterating appends to `m_PendingSpawnQueue` and registers into `m_GameObjects` only when `FlushEntityLifecycleQueues()` runs at guard exit.
  - Calling `Scene::DestroyGameObject()` marks `m_PendingDestroyQueue` (`IsPendingDestroy() == true`) so callbacks/queries immediately skip the entity without invalidating active loops.
- **Inline Phase Indices (`kInvalidPhaseIndex`):** Each `Component` caches `m_StartPhaseIndex`, `m_UpdatePhaseIndex`, and `m_LateUpdatePhaseIndex` ([Component.h#L67-L69](../../Engine/include/Engine/Scene/ECS/Component.h#L67-L69)), while `Component::m_Flags` records override bits (`kFlagOverriddenStart`, `Update`, `FixedUpdate`, `LateUpdate`) so `Scene` only dispatches components that actually override each hook. Removal during iteration nulls the slot (`hasHoles = true`) and compacts in $O(N)$ on guard exit.

---

## 2. Bitmasks, Tags, Layers & $O(1)$ Lookup

| Mechanism | Type / Header | Purpose & Complexity |
| :--- | :--- | :--- |
| **`ComponentMask128`** | [ComponentMask128.h](../../Engine/include/Engine/Scene/ECS/ComponentMask128.h) | 128-bit (`lo`, `hi`) bitset per `GameObject` supporting $O(1)$ bitwise `Intersects()` checks for system/query filtering (`FromBit(typeId)`). |
| **`EntityTag`** | [EntityTag.h](../../Engine/include/Engine/Scene/ECS/EntityTag.h#L9-L22) | `12` gameplay tags (`Untagged`, `Player`, `Enemy`, `Companion`, `Foliage`, `HarvestableTree`, `DestructibleProp`, `TacticalStructure`, `SafeZoneBrazier`, `Shrine`, `ResourcePickup`, `Projectile`), indexed in `Scene::m_TagBuckets` for $O(1)$ tag-list access (`GetActiveEntitiesWithTag`). |
| **`EntityLayer`** | [EntityTag.h](../../Engine/include/Engine/Scene/ECS/EntityTag.h#L26-L38) | 32-bit bitmask (`Default`, `Environment`, `LowObstacle`, `Player`, `Enemy`, `Companion`, `PlayerHitbox`, `EnemyHitbox`, `Projectile`, `Pickup`, `All`). |
| **UUID & Index Tracking** | [Scene.cpp](../../Engine/src/Scene/Scene.cpp) | `Scene::FindGameObjectByUUID(uint64_t)` resolves in $O(1)$ via `m_UUIDMap`; `GameObject::m_SceneListIndex` and `m_FixedUpdateIndex` enable $O(1)$ swap-pop removal without linear scans. |

---

## 3. `Transform` Hierarchy, Attachment Sockets & Render Interpolation (`ECS-03`)

`Transform` ([Transform.h](../../Engine/include/Engine/Scene/ECS/Transform.h)) uses an **intrusive sibling linked list** (`m_Parent`, `m_FirstChild`, `m_NextSibling`) to avoid per-entity `std::vector` heap allocations.

### 3.1 Dirty Propagation & Single-Pass `UpdateWorldTransforms()`

- Mutating `position`, `rotation`, `scale`, or `SetParent()` marks `m_WorldDirty = true` and increments `m_WorldVersion`.
- `SetParent(newParent, keepWorldTransform)` preserves world TRS using `Transform::SafeInvertMatrix()`, which falls back to a regularized pseudo-inverse if a parent has zero/near-zero scale so `NaN`/`Inf` never poisons child transforms.
- `Scene::UpdateWorldTransforms()` ([Scene.cpp#L1178](../../Engine/src/Scene/Scene.cpp#L1178)) performs a single level-order BFS over dirty roots/children (`NeedsParentSync()` checks `m_Parent->m_WorldVersion != m_LastSyncedParentVersion`), dispatching batches `>= 128` via `JobSystem::ParallelFor`.

### 3.2 Attachment Sockets (Torch & Weapon Example)

Attach child `GameObject`s to a character's `Transform` with `SetParent(playerTransform, false)` (e.g., `TorchSocket` carrying a `PointLightComponent` + `TorchComponent`, and `WeaponSocket` carrying weapon visuals/FX). Updating `socket->position` and `socket->rotation.y` in local space and calling `socket->SetDirty()` automatically orbits the world-space light and hitbox around the character.

### 3.3 Sub-Frame Render Interpolation ($\alpha \in [0, 1)$)

During `PhysicsWorld2D::UpdateRuntime()`, every fixed step begins with `Transform::SnapshotPrevious()` (`prevPosition = position`, `prevRotation = rotation`). After the accumulator finishes, `m_PhysicsAlpha = accumulator / fixedDt` ($\alpha \in [0, 1)$) drives smooth rendering:

$$P_{\text{render}}(\alpha) = \text{lerp}(\text{prevPosition},\, \text{position},\, \alpha), \qquad R_{\text{render}}(\alpha) = \text{lerp}(\text{prevRotation},\, \text{rotation},\, \alpha)$$

---

## 4. `Prefab` Instantiation & `EntityPoolManager`

### 4.1 `Prefab` Multi-Pass Instantiation ([Prefab.h](../../Engine/include/Engine/Scene/Prefab.h), [Scene.cpp#L770-L852](../../Engine/src/Scene/Scene.cpp#L770-L852))

`Prefab::GetCompiledTemplate()` caches a pre-parsed `CompiledTemplate` (entities, parent indices, `RootIndex`, `NeedsUUIDRemap`) so spawning avoids repeated JSON traversal. `Scene::InstantiatePrefab(prefab, worldPos)` executes 6 deterministic passes:
1. **Create & Deserialize:** Spawn entities, apply `EntityTag` / `EntityLayer`, and run `SceneSerializer::DeserializeEntityComponents()`.
2. **Position Root:** Set root `Transform::position = worldPos`, `SnapshotPrevious()`, and `SetDirty()`.
3. **Re-Link Hierarchy:** Wire `Transform::SetParent(..., false)` using precomputed `ParentIndex` links.
4. **UUID Remap & Camera Sync:** Remap internal `UIButtonComponent` neighbor UUIDs (`Up/Down/Left/RightNeighborUUID`) and call `CameraComponent::ForceSyncFromTransform()`.
5. **Apply Active State:** Restore saved `Active` flags (`SetActive`).
6. **Runtime Physics Registration:** If runtime is active, call `PhysicsWorld2D::RegisterRuntimeBody()` so Box2D shapes are created at their final world coordinates and scale.

### 4.2 `EntityPoolManager` Contract ([EntityPoolManager.h](../../Engine/include/Engine/Scene/EntityPoolManager.h))

- **Handle-Based Pools:** `GetOrCreateHandle(poolKey)` returns a `PoolHandle` (`uint32_t`) for $O(1)$ lookup without string hashing on hot spawn/release paths.
- **Prewarm / Acquire / Release:**
  - `PrewarmPool(handle, prefab, count)` instantiates `count` entities and moves them into `EntityPool::inactiveStorage` (`OnPoolRelease` + `OnDisable`).
  - `AcquirePooled(handle, prefab, worldPos)` extracts an inactive root (or instantiates a new one if empty), resets `Transform` + `SnapshotPrevious()`, moves ownership back to `Scene`, and calls `PropagatePoolAcquire()` (`OnEnable()` + `OnPoolAcquire()` across the hierarchy).
  - `ReleaseToPool(handle, instance)` calls `PropagatePoolRelease()` (`OnPoolRelease()` + `OnDisable()` across the hierarchy) and extracts the entity tree back into `inactiveStorage` in $O(1)$ via `m_SceneListIndex` and pool tracking indices.

---

## 5. `SceneSerializer` JSON Format Specification

`SceneSerializer` ([SceneSerializer.h](../../Engine/include/Engine/Scene/Serialization/SceneSerializer.h), [SceneSerializer.cpp](../../Engine/src/Scene/Serialization/SceneSerializer.cpp)) serializes scenes and prefabs to `nlohmann::json` (`Entities` array, each entity containing `UUID`, `Name`, `Active`, `Tag`, `LayerMask`, `ParentUUID`, and `Components`):

```json
{
  "Scene": "AlphaRunScene",
  "Entities": [
    {
      "UUID": 1234567890123456789,
      "Name": "Player",
      "Active": true,
      "Tag": "Player",
      "LayerMask": 8,
      "ParentUUID": 0,
      "Components": {
        "Transform": { "Position": [0.0, 0.0, 0.0], "Rotation": [0.0, 0.0, 0.0], "Scale": [1.0, 1.0, 1.0] }
      }
    }
  ]
}
```

### Supported Component Drawers (`s_ComponentSerializers`)

| Category | Serialized Keys in `Components` |
| :--- | :--- |
| **Core & Visuals** | `Transform`, `SpriteRenderer`, `Animator`, `ParticleSystem`, `Wind`, `SquashStretch` |
| **Terrain & Tiles** | `Tilemap`, `Terrain`, `TerrainChunkManager` |
| **Lighting & Camera** | `DirectionalLight`, `PointLight`, `PostProcess`, `CameraComponent` |
| **2.5D Physics** | `Rigidbody2D`, `BoxCollider2D`, `CircleCollider2D`, `CapsuleCollider2D` |
| **Audio** | `AudioSource` |
| **Scalable UI** | `UIPanels`, `UILabels`, `UIButtonComponent`, `UIMinimapComponent`, `UIRadialWheelComponent` |
