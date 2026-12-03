# Post-Optimization Repository Analysis (`GameEngineCPP`)

> [!NOTE]
> Audited repository state at commit `b3905db` (`[PERF-22] Core, Physics, AI and Editor Polish`), clean working tree.
> **Codebase footprint:** `Engine/` (202 files, 38,258 LOC), `Sandbox/` (82 files, 13,637 LOC), `Tests/` (66 files, 23,033 LOC) — **350 files / 74,928 LOC** total.
> **Current test baseline:** 685/685 unit tests passing in Debug and Release (`EngineTests` & `EngineSandbox`).

---

## 1. Executive Summary

The PERF-13 through PERF-22 optimization pass delivered substantial architectural upgrades across the engine (inline `Transform`, handle-based `EntityPoolManager` with separate inactive storage, lock-free `JobSystem` + parallel `Scene::Update`, background audio thread, load-time `Animator` clip indexing, single-overlap `SteeringSystem`, packed `QuadVertex` + zero-alloc UI quads, 2D greedy tilemap collider merging, and `shared_mutex` `ResourceManager`).

However, a full-repository post-optimization audit reveals **a cluster of high-impact regressions and latent concurrency/memory-safety defects** introduced alongside those optimizations — many of which are masked by the current unit test suite because existing tests either construct entities manually instead of via gameplay pools, test single-threaded / low-entity-count (`< 128`) paths, or do not exercise full Play/Stop & shutdown lifecycles.

### Subsystem Health Scorecard

| Subsystem | Perf Progress | Correctness / Safety Status | Top Concern |
| :--- | :---: | :---: | :--- |
| **Core & JobSystem** | High | **Needs Hardening** | `s_ActiveInstance` UAF on shutdown; `ParallelFor` partial-batch deadlock; Dekker ordering gap; minimized sleep guard is dead code |
| **Audio & MusicDirector** | Partial | **Needs Hardening** | Stem OGG decode still runs synchronously on main thread; `StreamThreadMain` holds `registry.Mutex` across Vorbis I/O & has no `try/catch` |
| **Scene, ECS & Pooling** | High | **Needs Hardening** | `EntityPoolManager::OnGameObjectDestroyed` UAF; parallel `Scene::Update` scratch UAF & shared `Transform` race; stale Box2D handles on pooled entities across Play/Stop |
| **Physics, Terrain & Particles** | High | **Needs Hardening** | `Collider2D` immediately undoes `enableHitEvents` gating; Box2D worker slot aliasing on >=64 threads; Tilemap sensor regression; `TerrainChunkManager::RegenerateWorld` stays blank |
| **Renderer, Camera & UI** | High | **Needs Attention** | `PackColorRGBA8` breaks overbright UI hover/focus tints; `ApplyBaselineGLState` desyncs texture units `1..31` (ShadowMap feedback-loop unbind); `SceneUBO` wind thrashing |
| **Sandbox Gameplay & Editor** | Medium | **Critical Bugs** | Wave-spawned enemies deserialize as `Kinematic` (`BodyType: 2`) breaking knockback/bowling; splinter prefabs ignore `"Type"`; HUD prompt uses `Y` instead of `Z`; staggered steering reset on frame 1 |
| **Build & Test Suite** | Good | **Coverage Gaps** | Missing pool-spawned physics, high-entity (`>= 128`) parallel `Scene::Update`, Play/Stop pooled physics, and Editor panel tests; duplicated `PUBLIC` PCH compilation |

---

## 2. Optimization Verification Matrix (PERF-13 – PERF-22)

| Track | Intended Goal | Post-Audit Status | Key Gaps / Regressions Found |
| :--- | :--- | :--- | :--- |
| **PERF-13** | Single-overlap steering & staggered Sandbox AI | **Partially Broken** | Staggered `m_SteeringTimer` phase is overwritten to `0.08f` on frame 1 ([EnemyAIController.cpp](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyAIController.cpp#L285-L336)); `CombatFrameCache` vulnerable to `Scene` address reuse & `PendingDestroy` player ([EnemyArchetypes.h](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyArchetypes.h#L86-L107)). |
| **PERF-14** | LightQuery distance-first culling & packed snapshot | **Partially Regressed** | `RebuildLightSnapshot()` runs at end of `Scene::Update()`, making queries 1-frame stale and causing flicker queries to miss the snapshot every frame; breaks `(1.0, 1.02]` `IsInSearingRim()` band ([Scene.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L876), [LightQuerySystem.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/LightQuerySystem.cpp#L50-L156)). |
| **PERF-15** | Animator directional index & zero-alloc dispatch | **Memory-Safety Bugs** | `RemoveEventListener`/`ClearEventListeners` clears `entry.Callback` mid-invocation (UAF); `m_CachedSpriteRenderer` UAF if `SpriteRenderer` is replaced; `PlayOneShot` leaves `m_CurrentBaseState` stale ([Animator.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Animation/Animator.cpp#L194-L233)). |
| **PERF-16** | Background Vorbis thread & mixer hygiene | **Incomplete / Unsafe** | `MusicDirector::Update()` still calls `RefillSynchronizedStemsInternal()` synchronously on main thread ([MusicDirector.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/MusicDirector.cpp#L454-L462)); `StreamThreadMain()` lacks `try/catch` and holds `registry.Mutex` during Vorbis decode; `UpdateInternal()` sends wasted per-frame CV wakeups ([AudioManager.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioManager.cpp#L350-L383)). |
| **PERF-17** | Sandbox hot-path cleanup, pooling & `SceneContext` | **Critical Gameplay Bugs** | Wave enemy prefabs hardcode `"BodyType": 2` (`Kinematic`), breaking knockback & bowling ([WaveDirectorComponent.cpp](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/WaveDirectorComponent.cpp#L199-L203)); splinters/pickups use unrecognized `"Type"` key ([SplinterProjectileComponent.h](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/SplinterProjectileComponent.h#L56-L59)); `AlphaHUDController` passes `{pPos.x, pPos.y}` instead of `z` ([AlphaHUDController.cpp](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/AlphaHUDController.cpp#L238)); `SceneContext` negative cache misses in-place component additions. |
| **PERF-18** | Inline `Transform`, intrusive list & fast TRS | **Mostly Sound** | `Scene::UpdateWorldTransforms()` runs twice/frame unconditionally ignoring `m_WorldDirty`; `GetInterpolatedTransformMatrix()` cache not invalidated on `SnapshotPrevious()`; `AttachChildTail`/`DetachFromParent` are O(C). |
| **PERF-19** | Handle-based `EntityPoolManager` & inactive storage | **Critical Lifecycle Bugs** | `OnGameObjectDestroyed()` destroys `inactiveStorage` `unique_ptr` then writes to freed memory ([EntityPoolManager.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/EntityPoolManager.cpp#L321-L339)); `PhysicsWorld2D::OnRuntimeStop()` skips `inactiveStorage`, leaving stale Box2D handles ([PhysicsWorld2D.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L905-L910)); multi-entity prefab children leak into `m_GameObjects` and serialization; `Prefab` copy shares raw interior JSON pointers. |
| **PERF-20** | Lock-free `JobSystem` & parallel `Scene::Update` | **Critical Concurrency Bugs** | `s_ActiveInstance` UAF on `Shutdown()` ([JobSystem.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Core/JobSystem.cpp#L165-L180)); `ParallelFor` deadlock on partial batch failure; Dekker missing `seq_cst` load; parallel `Scene::Update` scratch UAF & shared dirty parent `Transform` race ([Scene.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L748-L828)); Box2D worker slot aliasing on `>= 64` workers. |
| **PERF-21** | Zero-alloc UI quads, cached `UILabel` & `SceneRenderer` | **Visual & Edge Regressions** | `PackColorRGBA8` clamps `> 1.0` UI hover/focus tints ([Renderer2D.h](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/Renderer/Renderer2D.h#L20-L22)); shadow passes still value-sort ~200B `StandeeRenderCommand`s; foliage interactor cap picks first 8 dynamic bodies regardless of distance; `UILabel` lacks null-font guard and rebuilds when moving. |
| **PERF-22** | Core, Physics, AI & Editor polish | **Mixed** | **Sound:** 2D greedy tilemap merge, `binary_search` contact dedup, `TileSet` direct vector, `DecalManager::BoundingRadius`, `Time::s_InvPerfFreq`, `SceneManager::GetActiveSceneRaw`. **Broken/Regressed:** minimized sleep guard never triggers because `Window.cpp` ignores `<= 0` sizes ([Window.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Core/Window.cpp#L86-L106)); `Collider2D` undoes `enableHitEvents` gating ([Collider2D.cpp](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/Collider2D.cpp#L258-L260)); tilemap `enableSensorEvents=false` breaks triggers; terrain damping lags/misses sleeping & landing bodies; `StateMachine` dangling `m_ActiveState` & unsafe copy; `ResourceManager` `GetAssetRoot` exclusive lock & async DDS reload bug. |

---

## 3. Critical & High-Severity Findings

### A. Critical — Memory Safety, Concurrency & Broken Core Gameplay

1. **Wave-spawned enemies are `Kinematic` (`BodyType: 2`) instead of `Dynamic` (`1`)** — [WaveDirectorComponent.cpp:199-203](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/WaveDirectorComponent.cpp#L199-L203)
   - `Rigidbody2D::BodyType` is `Static = 0, Dynamic = 1, Kinematic = 2`. Hardcoding `2` causes Box2D to ignore all impulses (melee knockback, Shockwave Rune, Thumper, Kinetic Bowling), skip wall/barricade/enemy contact resolution, and disable Jiangshi airborne pass-through.
2. **Pooled splinter & pickup prefabs use unrecognized `"Type"` string key instead of `"BodyType"` int** — [SplinterProjectileComponent.h:56-59](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/SplinterProjectileComponent.h#L56-L59), [PickupComponent.h:138-144](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/PickupComponent.h#L138-L144)
   - `DeserializeRigidbody2D` reads `rbJson.value("BodyType", 1)`. Splinters silently spawn as gravity-affected `Dynamic` bodies (`LinearDamping = 4.5f`) instead of `Kinematic` projectiles.
3. **Immediate Use-After-Free in `EntityPoolManager::OnGameObjectDestroyed()`** — [EntityPoolManager.cpp:321-339](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/EntityPoolManager.cpp#L321-L339), [Scene.cpp:250-286](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L250-L286)
   - Destroying an inactive pooled entity (still reachable via `FindGameObjectByUUID`) pops and frees its `unique_ptr<GameObject>` from `inactiveStorage`, then immediately dereferences freed `instance` on line 338, `Scene.cpp:280`, and again during `FlushEntityLifecycleQueues()`.
4. **Stale Box2D handles on inactive pooled entities across `OnRuntimeStop()` / `OnRuntimeStart()`** — [PhysicsWorld2D.cpp:905-910](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L905-L910)
   - `OnRuntimeStop()` only resets runtime handles on `m_GameObjects` and `m_PendingSpawnGameObjects`, missing `EntityPool::inactiveStorage`. Re-acquiring pooled entities after a runtime restart skips body creation or mutates recycled Box2D handle slots.
5. **Parallel `Scene::Update()` scratch-buffer UAF & shared parent `Transform` data race** — [Scene.cpp:748-828](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L748-L828), [SquashStretchComponent.h:72](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/Scene/Components/SquashStretchComponent.h#L72), [ParticleSystem.cpp:129](file:///c:/DEV/GameEngineCPP/Engine/src/Particles/ParticleSystem.cpp#L129)
   - Buffering `SquashStretchComponent`/`ParticleSystem`/`Animator` pointers before later script `Update()` calls leaves dangling pointers if a script calls `RemoveComponent`, and omits active/enabled re-checks.
   - Dispatching parallel `SquashStretchComponent` and `ParticleSystem` jobs *before* `UpdateWorldTransforms()` (`Scene.cpp:894`) races worker threads on non-atomic `mutable m_CachedWorldMatrix` / `m_WorldDirty` of shared dirty ancestor `Transform`s.
6. **`JobSystem` concurrency defects (`s_ActiveInstance` UAF, partial-batch deadlock, Dekker ordering)** — [JobSystem.cpp:165-180](file:///c:/DEV/GameEngineCPP/Engine/src/Core/JobSystem.cpp#L165-L180), [JobSystem.cpp:363-374](file:///c:/DEV/GameEngineCPP/Engine/src/Core/JobSystem.cpp#L363-L374), [JobSystem.h:329-373](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/Core/JobSystem.h#L329-L373)
   - `Shutdown()` frees `s_Instance` while concurrent callers may still hold a loaded `s_ActiveInstance` pointer.
   - `LatchWaitGuard` deadlocks permanently if `SubmitQueuedJobsBatch` throws mid-batch (e.g. `std::bad_alloc` in `Grow()`).
   - `WorkerLoop` reads `m_PendingJobs.load(acquire)` after `m_WaitingWorkers.fetch_add(1, seq_cst)` with no `seq_cst` load/fence between them (Dekker missed wakeup), and pre-incrementing `m_PendingJobs` before pushing causes a `m_WakeMutex` spin storm.
7. **Box2D worker slot aliasing data race on `>= 64` workers** — [PhysicsWorld2D.cpp:676-685](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L676-L685)
   - `workerIdx % (workerLimit - 1)` aliases workers `0` and `63` onto the same unlocked Box2D per-worker scratch slot when `JobSystem::GetWorkerCount() >= 64` (or after `JobSystem` re-init with more workers).
8. **`AudioManager` streaming thread uncaught exception crash & shutdown race** — [AudioManager.cpp:350-367](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioManager.cpp#L350-L367), [AudioManager.cpp:1079-1092](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioManager.cpp#L1079-L1092), [AudioStreamTrack.cpp:76](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioStreamTrack.cpp#L76)
   - `StreamThreadMain` executes `task()` without `try/catch`, while `OpenFile` calls throwing `std::filesystem::exists(resolvedPath)` (`std::terminate()` on FS errors). `EnqueueStreamingTask` checks `s_StreamThreadRunning` outside `s_StreamQueueMutex`, allowing tasks to be orphaned past `Shutdown()`.
9. **Iterator invalidation / dangling reference in `BindRuntimeGameplayScripts`** — [AlphaRunScene.cpp:192-271](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scene/AlphaRunScene.cpp#L192-L271), [DemoScene.cpp:395-427](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scene/DemoScene.cpp#L395-L427)
   - Calls `runtimeScene->CreateGameObject(...)` while range-iterating `runtimeScene->GetGameObjects()` with no `ScopedIterationGuard`, risking vector reallocation UB.
10. **`CombatFrameCache` dangling pointers on `Scene` address reuse & missing `IsPendingDestroy()` guard** — [EnemyArchetypes.h:86-107](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyArchetypes.h#L86-L107), [EnemyArchetypes.h:298](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyArchetypes.h#L298)
    - Validates cache by raw `const Scene*` rather than `scene.GetInstanceId()`.

---

### B. High — Functional, Visual & Optimization Regressions

1. **PERF-22 minimized-window sleep guard never triggers** — [Application.cpp:121-126](file:///c:/DEV/GameEngineCPP/Engine/src/Core/Application.cpp#L121-L126), [Window.cpp:86-106](file:///c:/DEV/GameEngineCPP/Engine/src/Core/Window.cpp#L86-L106)
   - `Window::PollEvents()` ignores `<= 0` dimensions and never handles `SDL_EVENT_WINDOW_MINIMIZED` / `SDL_EVENT_WINDOW_RESTORED`, so `m_Width`/`m_Height` never become `<= 0`.
2. **PERF-16 incomplete: `MusicDirector::Update()` still decodes all 3 OGG stems synchronously on the main thread** — [MusicDirector.cpp:454-462](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/MusicDirector.cpp#L454-L462); `StreamThreadMain()` also holds `registry.Mutex` across Vorbis I/O ([AudioManager.cpp:369-383](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioManager.cpp#L369-L383)), and `UpdateInternal()` sends pointless per-frame CV wakeups ([AudioManager.cpp:599](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/AudioManager.cpp#L599)).
3. **PERF-22 `enableHitEvents` gating immediately undone + body-type transition bug** — [Collider2D.cpp:258-260](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/Collider2D.cpp#L258-L260), [PhysicsInternalHelpers.h:45-49](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsInternalHelpers.h#L45-L49)
   - `CreateOrUpdateShape` resets `b2Shape_EnableHitEvents(shapeId, EnableHitEvents)` (`true` by default) on every static/kinematic shape, while never enabling `enableContactEvents` if a body changes from Static/Kinematic to Dynamic.
4. **PERF-22 tilemap `enableSensorEvents = false` breaks triggers against tilemaps** — [PhysicsWorld2D.cpp:583-584](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L583-L584)
   - Box2D v3 requires `enableSensorEvents = true` on *both* shapes to emit sensor touch events.
5. **PERF-22 terrain damping regressions** — [PhysicsWorld2D.cpp:945-951, 1027-1041](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L945-L951)
   - Moving damping updates solely into `SyncMovedBodyTransform()` introduces 1-step lag on spawn/pool-acquire, skips sleeping bodies when terrain is painted underneath them, and misses landing touchdown (because `IntegrateVerticalElevation` runs *after* `SyncMovedBodyTransform`).
6. **`TerrainChunkManager::RegenerateWorld()` leaves the world blank until the viewer crosses a chunk boundary** — [TerrainChunkManager.cpp:413-420, 750-763](file:///c:/DEV/GameEngineCPP/Engine/src/Terrain/TerrainChunkManager.cpp#L750-L763)
   - Fails to reset `m_StreamingInitialized = false` and `m_PendingEntitySpawnChunks.clear()`.
7. **`PackColorRGBA8` clamps `> 1.0` UI hover/focus tints** — [Renderer2D.h:20-22](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/Renderer/Renderer2D.h#L20-L22), [UIButtonComponent.h:31-35](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/UI/UIButtonComponent.h#L31-L35), [UIRadialWheelComponent.cpp:243, 278](file:///c:/DEV/GameEngineCPP/Engine/src/UI/UIRadialWheelComponent.cpp#L243)
   - `HoverTint {1.15, 1.15, 1.15, 1.0}` packs identically to `NormalTint`, removing button hover feedback and clamping radial wheel highlights.
8. **`Renderer::ApplyBaselineGLState()` desyncs texture units `1..31`, defeating ShadowMap FBO feedback-loop unbinds** — [Renderer.cpp:122-148](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/RHI/Renderer.cpp#L122-L148), [ShadowMap.cpp:126-127](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/ShadowMap.cpp#L126-L127), [Renderer2D.cpp:352-384, 460](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/Renderer2D.cpp#L352-L384)
   - Zeroes `BoundTextures2D` cache across all 32 units while only unbinding `GL_TEXTURE0`, causing `BindTexture2D(5/6/13/14, 0)` to early-return as a no-op.
9. **`TerrainRenderer` drops compressed DDS slices in mixed compressed/uncompressed layer sets** — [TerrainRenderer.cpp:232-345](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/TerrainRenderer.cpp#L232-L345)
   - `UploadPackedSliceToLayer` has no decompression/fallback path when `array.IsCompressed() == false` and `slice.IsCompressed() == true`.
10. **`SceneUBO` wind corruption & redundant GPU uploads** — [SceneRenderer.cpp:1336](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/SceneRenderer.cpp#L1336), [Renderer2D.cpp:364-367, 433-461](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/Renderer2D.cpp#L364-L367)
    - `BeginScene` overwrites freshly uploaded frame-N wind with zeroes or stale frame-(N-1) wind, defeating `memcmp` dedup and thrashing `CachedSwayAxis`.
11. **`Animator` event-listener self-removal UAF & `m_CachedSpriteRenderer` replacement UAF** — [Animator.cpp:194-233, 340-352, 825-835](file:///c:/DEV/GameEngineCPP/Engine/src/Animation/Animator.cpp#L194-L233).
12. **`LightQuerySystem` 1-frame stale snapshot & flicker fallback miss during `Scene::Update()`** — [Scene.cpp:876](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L876), [LightQuerySystem.cpp:50-156](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/LightQuerySystem.cpp#L50-L156) (also ignores multiple `PointLightComponent`s per entity and grows `m_LightGrid` unboundedly).
13. **`StateMachine` dangling `m_ActiveState` & unsafe default copy semantics** — [StateMachine.h:25-42, 132-142](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/AI/StateMachine.h#L25-L42).
14. **`Prefab` copy UAF (`CompiledTemplate` interior pointers into `m_Json`) & pooled child entity leak** — [Prefab.h:16-55](file:///c:/DEV/GameEngineCPP/Engine/include/Engine/Scene/Prefab.h#L16-L55), [EntityPoolManager.cpp:92-106, 225-231](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/EntityPoolManager.cpp#L92-L106).
15. **`Scene::UnregisterFixedUpdateEntity()` swap-and-pops during active `FixedUpdate` iteration** — [Scene.cpp:1096-1115](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L1096-L1115), skipping entities swapped from `.back()`.
16. **Sandbox gameplay & pooling bugs**:
    - `AlphaHUDController` passes `{pPos.x, pPos.y}` instead of `{pPos.x, pPos.z}` to `PlayerInteractionSensor::FindNearest` ([AlphaHUDController.cpp:238](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/AlphaHUDController.cpp#L238)).
    - PERF-13 steering phase stagger overwritten on frame 1 ([EnemyAIController.cpp:285-336](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyAIController.cpp#L285-L336)); `Windup` flash stuck at `0.85f` on interrupt ([EnemyAIController.cpp:209-238](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/EnemyAIController.cpp#L209-L238)).
    - `PlayerController` socket cache UAF on net-zero child swap ([PlayerController.h:385-414](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/PlayerController.h#L385-L414)); `AlphaHUDController::m_CachedChunkManager` raw-pointer UAF ([AlphaHUDController.cpp:172-175](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/AlphaHUDController.cpp#L172-L175)).
    - `SceneContext` negative cache misses components added to existing entities and lacks invalidation on scene transitions ([SceneContext.h:234-252](file:///c:/DEV/GameEngineCPP/Sandbox/src/Scripts/SceneContext.h#L234-L252)).
    - Missing pool resets (`KineticBowlingComponent`, `HarvestableComponent` scale, `ConsecrationZoneComponent::m_TickTimer`) and unconditional `ReleaseToPool` on potentially non-pooled entities (`ShockwaveRingComponent`, `ConsecrationZoneComponent`, `CleanupLandingIndicator`).
17. **ResourceManager & JobSystem lifecycle issues**:
    - `s_JobStatePool` leaks on shutdown, SDOF hazard, throwing ops in `noexcept` ([JobSystem.cpp:16-50](file:///c:/DEV/GameEngineCPP/Engine/src/Core/JobSystem.cpp#L16-L50)).
    - `ResourceManager::GetAssetRoot()` takes exclusive write lock on `shared_mutex` ([ResourceManager.cpp:243-246](file:///c:/DEV/GameEngineCPP/Engine/src/Core/ResourceManager.cpp#L243-L246)); rejected `../` traversal paths cache under key `""`; async DDS textures leave `m_Filepath` as `.png` and corrupt compressed state on `Reload<Texture>` ([ResourceManager.cpp:446, 613](file:///c:/DEV/GameEngineCPP/Engine/src/Core/ResourceManager.cpp#L446), [Texture.cpp:453-507](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/Texture.cpp#L453-L507)).
    - `MusicDirector` async open failure leaves mode stuck and double-fades on success; `AudioManager::RegisterStreamTrack` has a TOCTOU race with `PauseBus`/`ResumeBus`.

---

## 4. Remaining Performance Bottlenecks (Next Optimization Tier)

| Priority | Subsystem | Bottleneck & Location | Recommended Fix |
| :---: | :--- | :--- | :--- |
| **1** | **Scene / Transform** | `Scene::UpdateWorldTransforms()` runs **twice per frame** (`Scene::Update` & `Scene::Render`) and recomputes TRS for every entity ignoring `m_WorldDirty` ([Scene.cpp:894-936](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L894-L936)). | Skip clean subtrees (propagate dirty flag top-down) and avoid redundant second pass when nothing mutated between `Update` and `Render`. |
| **2** | **Audio / Music** | `MusicDirector::Update()` decodes 3 OGG Vorbis stems synchronously on main thread + `StreamThreadMain()` holds `registry.Mutex` during I/O ([MusicDirector.cpp:454-462](file:///c:/DEV/GameEngineCPP/Engine/src/Audio/MusicDirector.cpp#L454-L462)). | Move stem refill onto `s_StreamThread` with `shared_ptr` track snapshots released from `registry.Mutex` before decode; remove per-frame spurious `s_StreamCV.notify_one()`. |
| **3** | **Renderer / Terrain** | `TerrainRenderer::ComputeLayerSetHash()` calls `ResourceManager::ResolvePath()` up to **24x/frame** (shared_lock + string copies + uncached `filesystem::exists` for missing maps) ([TerrainRenderer.cpp:135-165](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/TerrainRenderer.cpp#L135-L165)). | Cache layer-set hash on `TerrainComponent`/`TerrainChunkManager` mutation and negative-cache missing paths in `ResourceManager`. |
| **4** | **Renderer / Shadows** | `RenderPassShadowMap` and `RenderPassTorchShadowMap` (up to 4 quadrants) still value-sort ~200B `StandeeRenderCommand`s with per-compare pointer chasing ([SceneRenderer.cpp:570-664](file:///c:/DEV/GameEngineCPP/Engine/src/Renderer/SceneRenderer.cpp#L570-L664)). | Cache `uint32_t texID` once during `GatherRenderContext()` and sort 8-byte indirect keys like `RenderPassCutoutStandees`. |
| **5** | **Scene / Pooling** | `Scene::ExtractEntityForPool()` is O(N) on every `ReleaseToPool()`, and `Scene::m_ComponentPhaseMap` (`unordered_map<Component*, ...>`) churns on every pool acquire/release ([Scene.cpp:649-672, 1148-1265](file:///c:/DEV/GameEngineCPP/Engine/src/Scene/Scene.cpp#L649-L672)). | Store `m_SceneListIndex` inline on `GameObject` and 3 `uint32_t` phase indices inline on `Component` for strict O(1) pool acquire/release. |
| **6** | **JobSystem / Physics** | `SubmitQueuedJobsBatch` locks `WorkerQueue::m_Mutex` per individual job (up to 63x/ParallelFor); `Box2DFinishTask` can steal multi-ms terrain jobs mid-`b2World_Step` ([JobSystem.cpp:437-482](file:///c:/DEV/GameEngineCPP/Engine/src/Core/JobSystem.cpp#L437-L482), [PhysicsWorld2D.cpp:787-791](file:///c:/DEV/GameEngineCPP/Engine/src/Physics/PhysicsWorld2D.cpp#L787-L791)). | Batch pushes per queue under a single lock; restrict `Box2DFinishTask` helping to Box2D/high-priority tasks or avoid stealing heavy streaming jobs. |
| **7** | **Particles & Terrain** | `ParticleSystem::Update` runs 2 full passes over 80B particles (update + `RecomputeBounds`); `TerrainChunkManager::UpdateStreaming` repeats full active/eviction scans while any async job is in flight; `WorldBiomeGenerator` allocates ~80 KB scratch vectors per chunk ([ParticleSystem.cpp:151-238](file:///c:/DEV/GameEngineCPP/Engine/src/Particles/ParticleSystem.cpp#L151-L238), [TerrainChunkManager.cpp:413-471](file:///c:/DEV/GameEngineCPP/Engine/src/Terrain/TerrainChunkManager.cpp#L413-L471)). | Fuse bounds into particle update loop; decouple streaming window rebuild from async drain; reuse `thread_local` chunk generation scratch buffers. |
| **8** | **UI & Shaders** | `MinimapFogSystem::UpdateFromScene` scans all `GameObjects` with 4x `std::string::find` + 2 vector allocs/frame ([MinimapFogSystem.cpp:370-437](file:///c:/DEV/GameEngineCPP/Engine/src/UI/MinimapFogSystem.cpp#L370-L437)); `Renderer2D` double-writes UI vertices (68B -> 28B); non-terrain shaders loop all 32 point lights with `pow()` per fragment; `SceneHierarchyPanel` calls `Transform::GetChildren()` (heap vector alloc) twice per parent/frame. | Use `GetPointLightEntities()` + component tags in `MinimapFogSystem`; write UI directly to `SlimQuadVertexBuffer`; use `HasChildren()`/`ForEachChild()` in panels; share `m_ActiveCells` vs bounding-box threshold in `SteeringSystem`. |
| **9** | **Data / Save** | `SaveManager::SaveProfileAtomic` performs 2 synchronous `MOVEFILE_WRITE_THROUGH` renames on main thread ([SaveManager.cpp:145-237](file:///c:/DEV/GameEngineCPP/Engine/src/Data/SaveManager.cpp#L145-L237)). | Serialize snapshot on main thread and offload atomic write/rename to background worker. |

---

## 5. Build Hygiene & Test Coverage Gaps

### Build System
- **Duplicate PCH builds ([Engine/CMakeLists.txt:25-48](file:///c:/DEV/GameEngineCPP/Engine/CMakeLists.txt#L25-L48)):** `target_precompile_headers(Engine PUBLIC ...)` forces `SandboxGameplay`, `EngineSandbox`, `EngineTests`, and `EngineBenchmarks` to compile 4 separate copies of the 22-header PCH. Switch to `PRIVATE` + `REUSE_FROM Engine`.
- **Missing MSVC conformance/UTF-8 flags ([CMakeLists.txt:5-39](file:///c:/DEV/GameEngineCPP/CMakeLists.txt#L5-L39)):** Add `/utf-8`, `/permissive-`, `/Zc:__cplusplus`, and `set(CMAKE_CXX_EXTENSIONS OFF)` (needed for UTF-8 degree literals in `EditorLayer.cpp:420`).
- **Benchmark/profiling parity:** `RelWithDebInfo` omits LTO and `/arch:AVX2` enabled in `Release`, making profiling builds diverge from shipping codegen; `Sandbox/CMakeLists.txt:57-69` runs unconditional `copy_directory` every link instead of `copy_directory_if_different`.

### High-Value Missing Tests
1. **Wave-spawned enemy & splinter physics tests:** Verify `WaveDirectorComponent::SpawnPooledEnemy` creates `BodyType::Dynamic` bodies that respond to impulses/bowling, and `SplinterProjectileComponent` creates `BodyType::Kinematic` sensors.
2. **High-entity (`>= 128`) parallel `Scene::Update` stress tests:** Exercise `RemoveComponent` during script `Update()`, shared dirty parent `Transform`s across `SquashStretchComponent`/`ParticleSystem`, and concurrent `JobSystem::Shutdown()`.
3. **Pool lifecycle & Play/Stop tests:** Destroy an inactive pooled entity via `FindGameObjectByUUID` + `DestroyGameObject`; cycle `OnRuntimeStop()` -> `OnRuntimeStart()` -> `AcquirePooled()` and verify physics contacts; verify `KineticBowlingComponent`, `HarvestableComponent`, and `ConsecrationZoneComponent` pool resets.
4. **PERF-22 regression tests:** Tilemap sensor/trigger detection, sleeping body terrain damping after splatmap paint, `Collider2D` static vs dynamic hit/contact event flags, `TerrainChunkManager::RegenerateWorld()` without moving viewer, and `Window` minimized flag handling.
5. **UI & Renderer regression tests:** Overbright `UIButtonComponent::HoverTint` visual differentiation, `ShadowMap` FBO unbind after `ImGuiLayer::End()` (`RestoreBaselineState`), `AlphaHUDController` XZ prompt proximity, and `TilePalettePanel`/`ContentBrowserPanel` unit tests.

---

## 6. Recommended Remediation Roadmap

1. **Pass 1 — Gameplay & Crash Hotfixes (Immediate):**
   - Fix `WaveDirectorComponent.cpp` (`BodyType: 1`), `SplinterProjectileComponent.h` & `PickupComponent.h` (`"BodyType"` int), `AlphaHUDController.cpp` (`{pPos.x, pPos.z}`), `AlphaRunScene.cpp`/`DemoScene.cpp` iteration guard, and `EnemyAIController.cpp` frame-1 stagger reset + `Windup` flash cleanup.
   - Fix `EntityPoolManager::OnGameObjectDestroyed()` UAF, `PhysicsWorld2D::OnRuntimeStop()` inactive pool handle reset, `Animator::DispatchEvent()`/`ResolveSpriteRenderer()` UAFs, `StateMachine` `m_ActiveState` & copy safety, and `Prefab` copy safety.
2. **Pass 2 — Concurrency & Lifecycle Hardening:**
   - Fix `JobSystem` (`s_ActiveInstance` reader protection / epoch or `shared_mutex` on cold shutdown vs fast-path atomic counter, `ParallelFor` exception-safe latch, Dekker `seq_cst` load, `s_JobStatePool` cleanup).
   - Fix parallel `Scene::Update()` (flush dirty transforms before parallel phase; separate/re-validate parallelizable components) and Box2D worker slot cap (`<= 63`).
   - Fix `AudioManager` (`try/catch` in `StreamThreadMain`, `Shutdown`/`EnqueueStreamingTask` mutex lock, finish offloading `MusicDirector` stems off main thread, drop `registry.Mutex` during decode).
3. **Pass 3 — Physics, Terrain & Renderer Regressions:**
   - Fix `Window.cpp` minimized flag (`SDL_EVENT_WINDOW_MINIMIZED`/`RESTORED`), `Collider2D.cpp` shared `enableHitEvents`/`enableContactEvents` helper, restore tilemap `enableSensorEvents = true`, fix terrain damping on spawn/landing/paint, and fix `TerrainChunkManager::RegenerateWorld()`.
   - Fix `PackColorRGBA8` UI overbright tinting (e.g. half-float/unorm2x or `Emissive`/normalized UI tint scaling), `Renderer::ApplyBaselineGLState()` texture unit unbinding, `SceneUBO` wind sync, and `TerrainRenderer` mixed DDS/PNG fallback.
4. **Pass 4 — Next-Tier Performance & Build Cleanup:**
   - Dirty-aware single-pass `Scene::UpdateWorldTransforms()`, O(1) `EntityPoolManager` index tracking + inline `Component` phase indices, `TerrainRenderer` cached layer-set hashes, shadow-pass indirect standee sorting, `MinimapFogSystem` tag/light-list lookup, and `CMakeLists.txt` `REUSE_FROM Engine` PCH + `/utf-8`.
