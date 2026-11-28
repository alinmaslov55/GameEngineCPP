# Engine & Sandbox Performance Optimization Plan (`PERF-01` – `PERF-22`)

A deep performance and memory-architecture audit of both `Engine/` (ECS/Scene, Renderer/GPU/Shaders, Physics, Terrain/WorldGen/FireGrid, AI, Audio, Threading, Core) and `Sandbox/` (gameplay scripts, scenes, and Editor), split into **22 discrete, self-contained feature-improvements**.

> [!IMPORTANT]
> **Root Force Multiplier (`N ≈ 5,670` entities — up to `11,330` in Editor Play Mode):**
> `AlphaRunScene::Create` pre-populates a `7×7` chunk window that spawns **5,661 pooled procedural props** (`Bone Pile`: 2,877, `Procedural Grass`: 1,001, `Bog Bubble`: 827, `Broken Fence`: 587, `Procedural Shrub`: 182, `Procedural Pine`: 99, `Dead Snag`: 83, `Umbral Shrine POI`: 5) into `Scene::m_GameObjects` **before** `Player` is created at **index ~5,668**. Because inactive/static pooled entities remain in `m_GameObjects` and `Scene` has no tag/camera/updatable indices, every `O(N)` query traverses ~5,670 heap-allocated `GameObject`s. Fixing this multiplier alongside the GPU/simulation bottlenecks unlocks 3×–10× frame-time improvements.

---

## Quick Index

| ID | Tier | Subsystem | Summary |
|---|---|---|---|
| **PERF-01** | Critical | Serialization / Editor | Exclude pooled procedural props from `SceneSerializer` & clip `SceneHierarchyPanel` |
| **PERF-02** | Critical | Engine Scene / Queries | Add `Scene` tag buckets, cached `ActiveCamera`, $O(D)$ lifecycle flush & terrain cache fix |
| **PERF-03** | Critical | Engine ECS (`GameObject`) | Guard `FlushPendingComponentRemovals`, cache `IsActiveInHierarchy`, dense phase lists |
| **PERF-04** | Critical | Engine FireGrid | Fix missing `!cell.HasSpread` guard & cluster `TarFirewall` entities to 2m×2m super-cells |
| **PERF-05** | Critical | Sandbox Combat / Audio | Throttle Burn DoT ticks, suppress heavy DoT impact feedback & cache audio clips cleanly |
| **PERF-06** | Critical | Engine UI / Sandbox HUD | Throttle `MinimapFogSystem`, remove 22k/frame string scans, dirty-check HUD labels |
| **PERF-07** | Critical | Physics / Streaming / Jobs | $O(1)$ `MarkPhysicsDirty`, skip foliage sync, fix parallel thresholds & upload slicing |
| **PERF-08** | High | Renderer / `Batch2D.glsl` | Split monolithic `Batch2D.glsl` uber-shader, unlit/VS particles & front-to-back cutouts |
| **PERF-09** | High | Renderer / Terrain Shaders | Enable HW `sampler2DShadow` PCF, eliminate 88-float terrain arrays & per-chunk light mask |
| **PERF-10** | High | Renderer RHI / PostProcess | CPU GL state cache (kill 25+ `glGet*`), shared `SceneUBO` & `GL_R11F_G11F_B10F` HDR/Bloom |
| **PERF-11** | High | TerrainRenderer / Culling | Async `Texture2DArray` packing, path-only hash, DDS slices & complete frustum culling |
| **PERF-12** | High | Engine WorldGen | Cache Poisson candidate grids & sample `outBiomeMap` (~50–70% faster chunk generation) |
| **PERF-13** | High | Engine AI / Sandbox AI | Single-overlap `SteeringSystem`, fire early-out & 10–15 Hz staggered `EnemyAIController` |
| **PERF-14** | High | Engine Lighting | `LightQuerySystem` distance-first culling & per-frame packed `PackedPointLight` snapshot |
| **PERF-15** | High | Engine Animation | Pre-index `Animator` directional clips at load time & zero-alloc event dispatch |
| **PERF-16** | High | Engine Audio | Background OGG Vorbis streaming thread, unbound idle voices & skip no-op mixer calls |
| **PERF-17** | High | Sandbox Scripts | Pool splinters/rings/zones, `PlayerInteractionSensor` registry, `PlayerController` & `SceneContext` fixes |
| **PERF-18** | Medium | Engine Transform / Memory | Lock-free `Transform`, fast analytical TRS, inline `Transform` & depth-ordered updates |
| **PERF-19** | Medium | Engine Pooling | Handle-based `EntityPoolManager` & move inactive pooled entities out of `m_GameObjects` |
| **PERF-20** | Medium | Engine Threading | Lock-free `JobSystem` instance, Chase-Lev deque, batch submission & parallel `Scene::Update` |
| **PERF-21** | Medium | Renderer UI & CPU Pass | Cache `UILabel` layout, zero-alloc `GenerateQuads`, delete `m_FoliageInteractorGrid` churn |
| **PERF-22** | Low–Med | Core / Physics / Editor | `ResourceManager` `shared_mutex`, remove `Rigidbody2D::FixedUpdate`, `StateMachine` & Core polish |

---

## Phase 1 — Critical Surgical Wins (Immediate 3×–10× FPS & Hitch Recovery)

### PERF-01: Exclude Pooled Procedural Props from `SceneSerializer` & Clip `SceneHierarchyPanel`
- **Impact:** Critical (eliminates 12.17 MB Play-Mode JSON hitch, 2× entity duplication `~11,330 -> ~5,670`, and Editor ImGui stall)
- **Current Problem:**
  - `Engine/src/Scene/Serialization/SceneSerializer.cpp:156-175` serializes all **5,661** pooled procedural chunk props into `Sandbox/assets/AlphaTest.scene` (**12.17 MB** pretty-printed JSON).
  - Entering Play Mode in `Sandbox/src/Editor/EditorLayer.cpp:173-205` dumps and re-parses all 5,670 entities as pretty-printed JSON (`dump(4)`), and `TerrainChunkManager` then streams a second copy of the procedural props (~11,330 entities).
  - `Sandbox/src/Panels/SceneHierarchyPanel.cpp:95-103` renders all 5,670–11,330 root GameObjects every ImGui frame with no `ImGuiListClipper`, and `Sandbox/src/Editor/EditorLayer.cpp:104-121` scans all entities every Edit-mode frame.
- **Improvement:**
  - Skip pooled / runtime-generated procedural chunk props (`go->IsPooled()` or a dedicated `TransientProcedural` flag) in `SceneSerializer::SerializeToString()` and `AlphaRunScene::SaveAlphaTestScene()` so `TerrainChunkManager` deterministically regenerates them from `WorldGenConfig.Seed`.
  - Add an in-memory/compact JSON path (`dump(-1)` or direct `nlohmann::json` clone) for `EditorLayer::OnScenePlay()`.
  - Hide or group pooled/procedural entities under a collapsed virtual node in `SceneHierarchyPanel.cpp` and render visible rows with `ImGuiListClipper`.
- **Verification:** Re-save `AlphaTest.scene` and assert serialized entity count `< 50` (file `< 50 KB`); unit-test round-trip Play-mode clone verifies no duplicate procedural props are created.

---

### PERF-02: `Scene` Tag Buckets, Active Camera Cache, $O(D)$ Lifecycle Flush & Terrain Cache Fix
- **Impact:** Critical (eliminates $O(E \cdot N)$ tag queries, 17k/frame `GetActiveCamera()` scans, $O(K \cdot N)$ pool teardown, and per-spawn terrain cache thrashing)
- **Current Problem:**
  - `Engine/src/Scene/Scene.cpp:433-485`: `FindGameObjectsWithTag`, `FindFirstGameObjectWithTag`, and `FindGameObjectsInLayer` linearly scan all ~5,670 `m_GameObjects` + `m_PendingSpawnQueue` (`EntityTag` has only 12 enum values).
  - `Engine/src/Renderer/SceneRenderer.cpp:133-141`: `GetActiveCamera()` linearly walks `m_GameObjects` without even testing `ComponentMask128`, scanning ~5,668 entities on every call from `PlayerController` (3×/frame) and `Animator::PlayState`.
  - `Engine/src/Scene/Scene.cpp:184, 203, 238, 422`: Every unrelated `CreateGameObject`, `DestroyGameObject`, and `FlushEntityLifecycleQueues` unconditionally sets `m_TerrainCacheDirty = true`, forcing up to two full $O(N)$ `RefreshTerrainCache()` scans.
  - `Engine/src/Scene/Scene.cpp:225-237, 268-423, 890-924` & `Engine/src/Scene/EntityPoolManager.cpp:189-221`: Dead `if (m_IterationDepth == 0)` branch in `DestroyGameObject`, per-entity `std::erase` inside flush loops + duplicate trailing `std::erase_if` passes, $O(F^2)$ `std::find` on registration, and unguarded `ClearPool`/`ClearAllPools` causing $O(K \cdot N)$ scene teardown.
- **Improvement:**
  - Add `std::array<std::vector<GameObject*>, kEntityTagCount> m_TagBuckets` maintained via intrusive `uint32_t m_TagIndex` swap-and-pop on `GameObject` (`SetTag`, `SetActive`, `SetScene`, `Destroy`); expose zero-copy `std::span<GameObject* const> GetActiveEntitiesWithTag(EntityTag)` and $O(1)$ `FindFirstGameObjectWithTag`.
  - Cache `CameraComponent* m_ActiveCameraCache` on `Scene` (updated on `CameraComponent` `OnEnable`/`OnDisable`/`OnDestroy`) for $O(1)$ `GetActiveCamera()`.
  - Remove unconditional `m_TerrainCacheDirty = true` from `CreateGameObject`/`DestroyGameObject`/`FlushEntityLifecycleQueues` (invalidate only when an entity carrying `TerrainChunkManager`/`TerrainComponent` changes or is destroyed).
  - Replace linear `std::erase` / duplicate `std::erase_if` in `FlushEntityLifecycleQueues` with swap-and-pop dense indices on `GameObject`, and wrap `EntityPoolManager::ClearPool` / `ClearAllPools` in `Scene::ScopedIterationGuard`.
- **Verification:** Unit tests verifying $O(1)$ tag bucket sync across `SetTag`, `SetActive(false/true)`, pool acquire/release, and destroy; verify `GetActiveCamera()` updates on camera toggle/destroy; verify spawning/destroying non-terrain entities does not dirty terrain cache.

---

### PERF-03: `GameObject` Hot-Loop Guards & Dense Component Phase Lists
- **Impact:** Critical (eliminates 4× per-entity component scans, unused `LateUpdate` full-scene pass, and `4 + 3C` recursive hierarchy walks/frame)
- **Current Problem:**
  - `Engine/src/Scene/Scene.cpp:708-722`: `Scene::Update` iterates all ~5,670 entities twice (`Update` + `LateUpdate`) even though **0** components override `LateUpdate` and ~98% of entities (static foliage/props/lights/pooled reserves) override neither `Update` nor `LateUpdate`.
  - `Engine/include/Engine/Scene/GameObject.h:162-182` & `Engine/src/Scene/GameObject.cpp:87-122`: `ScopedComponentIterationGuard::~ScopedComponentIterationGuard()` unconditionally calls `FlushPendingComponentRemovals()` with no dirty flag, scanning `m_Components` twice per `Update`/`LateUpdate`/`FixedUpdate` (**4 full scans per entity per frame**).
  - `Engine/include/Engine/Scene/GameObject.h:257-267, 292-335`: `IsActiveInHierarchy()` recursively walks parents **`4 + 3C` times** per entity per frame.
  - `Engine/include/Engine/Scene/GameObject.h:309-325`: `GameObject::FixedUpdate()` never checks `component->HasOverriddenFixedUpdate()`, invoking empty virtual stubs on every component up to 6×/frame.
  - `Engine/include/Engine/Scene/GameObject.h:82-85` & `GameObject.cpp:12-18`: `HasComponent<T>()` performs $O(C)$ linear scan instead of $O(1)$ `ComponentMask128` test; `HasDynamicRigidbody()` scans twice back-to-back.
- **Improvement:**
  - Add `uint16_t m_PendingRemovalCount = 0` on `GameObject` to early-out `FlushPendingComponentRemovals()` in 1 branch (and compact with `erase-remove` instead of $O(C^2)$ `erase(it)` in a loop).
  - Cache `bool m_ActiveInHierarchy` on `GameObject`, updated eagerly in `SetActive()`, `SetParent()`, and `DestroyGameObject()` so `IsActiveInHierarchy()` is an $O(1)$ byte read.
  - Check `component->HasOverriddenFixedUpdate()` inside `GameObject::FixedUpdate()`.
  - Mirror `Detail::HasOverriddenFixedUpdate<T>` with `HasOverriddenUpdate<T>`, `HasOverriddenLateUpdate<T>`, and `HasOverriddenStart<T>`, and maintain dense `Scene` vectors of only active components overriding each phase (zero cost for static props and empty stubs).
  - Short-circuit `HasComponent<T>()` via `m_ComponentMask.Intersects(...)` for `final`/registered base types, and fold `HasDynamicRigidbody()` into a single `GetComponent<Rigidbody2D>()` call.
- **Verification:** Existing ECS lifecycle tests + new unit test verifying cached `IsActiveInHierarchy` across 3-level parenting/reparenting/activation toggles and verifying non-overriding components are skipped.

---

### PERF-04: `TerrainFireGrid` Infinite Re-Spread Bug Fix & Super-Cell `TarFirewall` Clustering
- **Impact:** Critical (eliminates 25× wasted fire-spread splat sampling and 16× explosion of PointLights/ParticleSystems/Box2D sensors during tar fires)
- **Current Problem:**
  - `Engine/src/Terrain/TerrainFireGrid.cpp:235-258`: `cell.HasSpread = true;` is assigned on line 241 and **never checked**. Every burning cell re-queries 8 neighbors + full bilinear splatmap flammability every `0.18s` for `4.5s` (**25× redundant spread passes per cell**).
  - `Engine/src/Terrain/ProceduralPropFactory.cpp:121-179` & `Engine/src/Terrain/TerrainChunkManager.cpp:852-878`: Every `0.5m × 0.5m` burning cell spawns a heavyweight `TarFirewall` GameObject containing a `PointLightComponent`, 64-slot `ParticleSystem`, Box2D sensor body, and `SpriteRenderer`. An 8m×8m tar fire spawns **256 PointLights + 256 ParticleSystems (16,384 slots) + 256 Box2D sensor bodies**.
  - `Engine/src/Terrain/TerrainFireGrid.cpp:87-148`: `ExtinguishAtXZ` heap-allocates `std::vector<FireCellCoord> toRemove` (ignoring member `m_ExtinguishScratch`) and re-hashes every erased coord; `ExtinguishInBoundsXZ` scans all active cells per evicted chunk.
  - `Engine/src/Renderer/TerrainRenderer.cpp:507-510` & `Engine/src/Terrain/TerrainChunk.cpp:57-86`: Decaying fire cells bypass `MaxGpuUploadsPerFrame` and synchronously upload **both** `GpuSplatTexture` and `GpuSplatTexture1` per dirty cell.
- **Improvement:**
  - Guard line 239 with `if (!cell.HasSpread && cell.SpreadTimer >= SpreadDelay)` (or maintain a frontier vector of un-spread cells so interior cells only tick `BurnTime`).
  - Decouple `0.5m` simulation cells from visual/light entities: cluster `TarFirewall` visuals/lights to **2m×2m super-cells** (ref-counted by constituent 0.5m cells -> **16× fewer PointLights, ParticleSystems, and Box2D sensors**), or drop per-cell Box2D sensors in favor of `FireGrid::IsBurningAtXZ()`.
  - Erase directly via iterator return value in `ExtinguishAtXZ` / `ExtinguishInBoundsXZ` (and iterate grid rect when `rectArea < m_ActiveCells.size()`).
  - Track `GpuDirty0` and `GpuDirty1` separately on `TerrainChunk` and route fire-scorch uploads through the chunk upload budget.
- **Verification:** Unit tests verifying each burning cell queries flammability for its 8 neighbors only once (`HasSpread`), super-cell visual spawning caps light/entity counts on an 8m×8m tar burn, and `ExtinguishAtXZ` cleanly releases super-cell visuals.

---

### PERF-05: `StatusEffectsComponent` Burn DoT Throttling & Lightweight DoT Feedback
- **Impact:** Critical (eliminates ~900 `PlayOneShot`/sec, ~1,800 mutex locks/sec, and ~7,200 particles/sec under AoE fire)
- **Current Problem:**
  - `Sandbox/src/Scripts/StatusEffectsComponent.h:119-125` accumulates burn damage every frame and `Sandbox/src/Scripts/HealthComponent.h:211-222` immediately flushes it into full `HealthComponent::ApplyDamage()` every single frame.
  - `HealthComponent::ApplyDamage` (`HealthComponent.h:125-179`) executes hit-flash, squash-stretch impulse, 8-particle burst, `Engine::ResourceManager::Load<Engine::AudioClip>()` (**2 global mutex locks + string path resolution**), and `Engine::AudioManager::PlayOneShot()` on every single frame for every burning enemy.
  - `Sandbox/src/Scripts/TorchComponent.cpp:104` also calls `ResourceManager::Load<AudioClip>` directly, and `Sandbox/src/Scripts/AudioCueHelper.h:16-37` allocates a heap `std::string` (>15B SSO) on every `GetCachedAudioClip(const char*)` lookup.
- **Improvement:**
  - Accumulate burn damage in `StatusEffectsComponent` on a discrete `0.25s` interval (`m_BurnTickTimer`) before flushing `m_PendingBurnDamage`.
  - Add `bool IsDotTick = false` on `DamageEvent` (`CombatTypes.h`) so `HealthComponent::ApplyDamage` skips heavy hit-SFX, squash-stretch impulse, and 8-particle bursts on DoT ticks (retaining subtle tint/damage numbers).
  - Switch `HealthComponent.h:168` and `TorchComponent.cpp:104` to `Sandbox::GetCachedAudioClip(...)`, and add C++20 transparent `std::string_view` hashing to `AudioCueHelper::AudioClipCache()`.
- **Verification:** Unit test asserting 1s of burning ticks `ApplyDamage` ~4 times (not 60) with `IsDotTick == true` and deals identical total DPS.

---

### PERF-06: `MinimapFogSystem` & `AlphaHUDController` Dirty-Throttling & Zero-String-Scan Updates
- **Impact:** Critical (eliminates per-frame 256 KB GPU upload + 3× `glGetIntegerv` stalls + 22,680 string scans/frame)
- **Current Problem:**
  - `Sandbox/src/Scripts/AlphaHUDController.cpp:138-162` calls `m_FogSystem->UpdateFromScene(*scene, ...)` every frame, immediately discards all discovered pins with `m_FogSystem->ClearPins()`, runs a second `O(N)` brazier scan, and calls `SyncGpuTexture()` redundantly.
  - `Engine/src/UI/MinimapFogSystem.cpp:51-56, 153-400` allocates 2 `std::vector`s, scans all ~5,670 GameObjects running **4× `std::string::find`** (~22,680 substring scans/frame), zeroes & rebuilds all 65,536 texels using **131,072 `%` modulos**, sets `m_TextureDirty = true` unconditionally, and uploads 256 KB via `glTexSubImage2D` (`Texture.cpp:359-399`, incurring 3 `glGetIntegerv` syncs) **every frame**.
  - `Sandbox/src/Scripts/AlphaHUDController.cpp:61-185` unconditionally formats `snprintf` and allocates heap `std::string`s (`rune.Name + " [Q]"`, clock, phase, HP, XP, resources) every frame even when values haven't changed.
- **Improvement:**
  - Throttle minimap fog updates to 5–10 Hz and/or dirty-check on `(playerGridCoord != lastGrid || |torchRadius - lastRadius| > 0.5f || lightsChanged)`.
  - Replace `% TextureSize` in `GridToToroidalTexel` with `& 255` bitmasking, reject by `distSq <= radiusSq` before `sqrt` in `StampExploration`, and scroll toroidal fog on GPU via `GL_REPEAT` UV offset (eliminating the 65K-pixel `RebuildDisplayBuffer()` copy).
  - Have `AlphaHUDController` feed `m_FogSystem->Update(...)` directly from `scene->GetPointLightEntities()` + cached `TerrainChunkManager::GetBiomeGenerator()` (eliminating `UpdateFromScene`'s 5,670-entity string scan and duplicate `ClearPins()`/`SyncGpuTexture()`).
  - Cache previous integer/enum HUD values on `AlphaHUDController` and only format/assign `UILabel::text` when changed.
- **Verification:** Unit tests verifying `MinimapFogSystem::SyncGpuTexture()` is skipped on stationary frames (`IsTextureDirty() == false`), toroidal wrap `& 255` matches negative coordinates, and HUD labels still update immediately when HP/Torch/XP/Phase/Wood change.

---

### PERF-07: `PhysicsWorld2D` $O(1)$ Dirty Queue, Streaming Guard & Parallel/Upload Budgets
- **Impact:** Critical–High (fixes $O(N^2)$ chunk-spawn sync stall, 100×–300× slower tiny-batch `ParallelFor`, and frame-time spikes from unbounded GPU texture uploads)
- **Current Problem:**
  - `Engine/src/Physics/PhysicsWorld2D.cpp:39-45, 63`: `MarkPhysicsDirty` linearly scans `m_PendingPhysicsSync` (`std::find` -> $O(P^2)$ during chunk bursts), and `RegisterRuntimeBody` heap-allocates `std::vector<Collider2D*>` via `GetComponents<Collider2D>()` and unconditionally recomputes body mass (`L221-236`).
  - `Engine/src/Terrain/TerrainChunkManager.cpp:310, 408-456, 749-803`: `UpdateStreaming` heap-allocates `missingCoords` and `evictCandidates` (ignoring existing member `m_EvictCandidatesScratch`!) and scans all chunks every frame even when `center == m_LastViewerChunk`. `DrainReadyPayloads` spawns unbounded chunks/entities synchronously on the main thread and calls `MarkPhysicsDirty` even on non-colliding foliage (>60% of props).
  - `Engine/src/Physics/PhysicsWorld2D.cpp:1122-1137`: `IntegrateVerticalElevation` dispatches 32 `JobSystem` jobs for 64 bodies (~150 ns math wrapped in ~15–50 µs of mutex/CV dispatch — **100×–300× slower than serial**).
  - `Engine/src/Renderer/Renderer2D.cpp:912, 1102`: `SubmitStandeesInternal` and `DrawParticlesParallel` call `JobSystem::ParallelFor` with no minimum threshold (spawning full thread-pool barriers for 2–20 quad silhouette/quadrant/emitter batches).
  - `Engine/src/Renderer/SceneRenderer.cpp:1274`: Calls `ResourceManager::ProcessPendingUploads()` with default `maxUploads = 0` (unbounded), defeating `Application::Run()`'s `4`-upload budget (`Application.cpp:121`).
- **Improvement:**
  - Add `bool m_PhysicsDirtyQueued` on `GameObject` for $O(1)$ `MarkPhysicsDirty`; add zero-alloc `GameObject::ForEachComponent<T>(fn)`; only recompute mass when shape geometry/density changes.
  - Short-circuit `TerrainChunkManager::UpdateStreaming` when `center == m_LastViewerChunk` and no pending uploads/generations remain; reuse `m_MissingCoordsScratch` and `m_EvictCandidatesScratch`; time-slice `SpawnChunkEntities` (e.g., max 1 chunk or 32 entities/frame); only call `MarkPhysicsDirty` when `spec.HasCollider`.
  - Raise `kParallelVerticalThreshold` to `>= 2048` (or run serially) in `PhysicsWorld2D`, and add a `constexpr uint32_t kParallelThreshold = 256` serial fast-path in `Renderer2D` / `JobSystem::ParallelForImpl`.
  - Remove the unbounded `ResourceManager::ProcessPendingUploads()` call from `SceneRenderer::Render` (or pass a bounded budget) and add atomic fast-exit counters in `ResourceManager::ProcessPendingUploads()` for idle frames.
- **Verification:** Unit tests verifying `MarkPhysicsDirty` deduplication, non-collider foliage skips physics dirty queue, `TerrainChunkManager` steady-state zero-alloc streaming, and `Renderer2D` small-batch serial path.

---

## Phase 2 — High-Impact GPU, Shader & Simulation Overhauls

### PERF-08: Split Monolithic `Batch2D.glsl` Uber-Shader & Front-to-Back Cutout Sorting
- **Impact:** High (restores Early-Z/Hi-Z globally, eliminates 18-tap PCF + 32-light shading on translucent particles, cuts standee overdraw & shadow pass draw calls)
- **Current Problem:**
  - `Sandbox/assets/shaders/Batch2D.glsl:107-305` has unconditional `discard` paths that disable Early-Z for every pass (tilemaps, decals, particles, UI, standees).
  - `Engine/src/Renderer/SceneRenderer.cpp:840` + `Renderer2D.cpp:1130`: Alpha-blended particles pass `emissive >= 0.0f`, running **18-tap PCF + 32-point-light `pow()` loop** on every overlapping particle pixel.
  - `Engine/src/Renderer/SceneRenderer.cpp:791-796`: Standees sort back-to-front with `GL_BLEND` on, shading occluded background standees before overwriting them.
  - Shadow passes (`SceneRenderer.cpp:591-662`) bind the full lighting uber-shader, stream 80-byte vertices, and submit shadow casters unsorted by `texID`, thrashing the 12 texture slots.
- **Improvement:**
  - Split `Batch2D.glsl` into dedicated shaders: `Batch2D_Shadow.glsl` (depth + alpha-cutoff/dissolve only), `Batch2D_Particle.glsl` (no `discard`; per-vertex or unlit lighting), `Batch2D_UI.glsl` (no `discard`/lighting/wind/dissolve), `Batch2D_OpaqueGround.glsl` (no `discard` -> Early-Z enabled), and `Batch2D_Cutout.glsl` (standees).
  - Move `u_LightSpaceMatrix * vec4(samplePos, 1.0)` from fragment shader to vertex shader.
  - For hard-cutout standees, disable `GL_BLEND` and sort **front-to-back** (or run a cheap depth pre-pass); sort shadow pass commands (`m_ShadowStandeeCommands`, `m_TorchQuadrantScratch`) by `texID` to minimize batch splits.
- **Verification:** Visual parity check across Sandbox Diorama & AlphaRun scenes (shadows, dissolve, flash, particles, UI); unit/shader compile test for all split shader variants.

---

### PERF-09: Hardware `sampler2DShadow` PCF & `TerrainSplatmap.glsl` Register/Light Optimization
- **Impact:** High (2×+ faster shadow sampling, removes GPU register spilling on terrain, skips noise/normals on single-layer pixels, culls distant point lights per chunk)
- **Current Problem:**
  - `Engine/src/Renderer/ShadowMap.cpp:64-80` & `TorchShadowMap.cpp:70-85`: Configure `GL_NEAREST` without `GL_TEXTURE_COMPARE_MODE`, forcing 9+9 = **18 manual depth taps/pixel** in `TerrainSplatmap.glsl` and `Batch2D.glsl`.
  - `Sandbox/assets/shaders/TerrainSplatmap.glsl:89-352`: Declares 7 local 8-element arrays (**88 scalar floats/thread**) across divergent `textureGrad` loops (causing register spill / low wavefront occupancy), runs 8 `hash21` calls (`organicBreakup`) and normal fetches on single-layer pixels, and loops all 32 point lights with `pow()` per fragment.
- **Improvement:**
  - Enable `GL_LINEAR` + `GL_TEXTURE_COMPARE_MODE = GL_COMPARE_REF_TO_TEXTURE` + `GL_COMPARE_REF_TO_TEXTURE` (`GL_LEQUAL`) on `ShadowMap` & `TorchShadowMap`, and switch shaders to `sampler2DShadow` with a 4-tap rotated grid (4 HW bilinear taps = 16 compared samples).
  - Add a single-layer fast path in `TerrainSplatmap.glsl` (`maxWeight >= 0.996` -> 1 albedo + 1 normal, skip `organicBreakup` & blend loops); on transition pixels, track only top-3/4 layers in `vec4` registers and defer `u_NormalRoughnessArray` fetches until after height-blend weighting.
  - Hoist `u_LightSpaceMatrix * worldPos` to the terrain vertex shader, and upload a per-chunk 32-bit `u_ChunkLightMask` (AABB-vs-sphere tested on CPU) so terrain fragments only iterate intersecting lights via `findLSB(mask)`.
- **Verification:** Shader compilation test + visual shadow & terrain splat parity check + GPU frame-time comparison on 7×7 arena.

---

### PERF-10: RHI CPU-Side GL State Cache, Shared `SceneUBO` & `GL_R11F_G11F_B10F` HDR/Bloom
- **Impact:** High (eliminates 25+ per-frame `glGet*`/`glIsEnabled` driver syncs, 3–4× duplicate uniform uploads, and cuts HDR/Bloom memory bandwidth in half)
- **Current Problem:**
  - `Engine/src/Renderer/PostProcessor.cpp:269-340` (14 queries), `ShadowMap.cpp:115-122` (4), `TorchShadowMap.cpp:119-122` (4), `Renderer2D.cpp:518-522`, `Texture.cpp:379-386`: Issue **25+ synchronous `glGet*`/`glIsEnabled` calls/frame** because `Renderer` has no CPU-side GL state cache.
  - `Engine/src/Renderer/SceneRenderer.cpp:591-871` & `Renderer2D.cpp:274-483`: Upload ~22 identical lighting/shadow/wind uniforms 3–4×/frame (including empty ground and unlit silhouette passes) and rebind slots 13–15 on every batch flush.
  - `Engine/src/Renderer/PostProcessor.cpp:114-171`: Allocates `GL_RGBA16F` (64 bpp) for HDR + 5-mip Bloom despite alpha being unused (`PostProcess_Composite.glsl:68-72`); `Framebuffer.cpp:78-81` attaches depth as `GL_TEXTURE_2D` instead of `GL_RENDERBUFFER`.
  - `UniformBuffer.cpp:49-55` & `Renderer2D.cpp:510-511`: Call `glBufferSubData` at offset 0 without orphaning (flickering lights defeat UBO `memcmp` dedup).
- **Improvement:**
  - Add a CPU-side GL state cache in `Renderer` (FBO, viewport, scissor, program, VAO, depth test/mask, blend state, bound textures per unit, unpack alignment, cached line-width range) eliminating all hot-path `glGet*`/`glIsEnabled` readbacks.
  - Move frame-constant lighting, shadow, torch shadow matrices, and wind data into one `std140` `SceneUBO` (binding 1) uploaded once per frame; guard empty `RenderPassGroundPlane`; pass unlit mode to Silhouette pass; bind global textures once per pass.
  - Switch HDR & Bloom textures to `GL_R11F_G11F_B10F` (32 bpp) and `Framebuffer` depth to `GL_RENDERBUFFER`; orphan `UniformBuffer` & `LineVertexBuffer` before `glBufferSubData`.
- **Verification:** Render pipeline & PostProcessor unit tests pass; confirm zero `glGet*` calls in steady-state frame path.

---

### PERF-11: `TerrainRenderer` Async Texture-Array Packing & Complete Frustum Culling
- **Impact:** High (eliminates 85–341 MB VRAM bloat, main-thread 24-PNG `stbi_load` stalls, and off-screen particle/terrain rendering)
- **Current Problem:**
  - `Engine/src/Renderer/TerrainRenderer.cpp:86-214`: `ComputeLayerSignatureHash` hashes `GetRendererID()` and `IsLoaded()`. As async layer textures finish loading, the hash mutates repeatedly, triggering synchronous main-thread `stbi_load` of 24 PNGs + CPU bilinear resize + 85.3 MB uncompressed `Texture2DArray` rebuilds (up to 341 MB across 4 cache entries). `Texture2DArray.cpp:99` also calls `glGenerateMipmap` on uninitialized `nullptr` storage and loops `glGetStringi` every construction (`L29-46`).
  - `Engine/src/Renderer/SceneRenderer.cpp:539-545`: Zero frustum culling on `ParticleSystem`s (all off-screen emitters in the 112m×112m window build vertices and upload quads).
  - `Engine/src/Renderer/TerrainRenderer.cpp:432-467, 501-505`: Zero frustum culling on finite `TerrainComponent`s and loose sphere culling on chunks; 1 draw call per 2-triangle chunk.
- **Improvement:**
  - Hash only resolved layer file paths in `ComputeLayerSignatureHash` (avoiding standalone GPU `Texture` duplication for terrain layers); offload `TerrainTexturePacker` decode/pack to `JobSystem` worker threads and upload 1–2 slices/frame; support pre-compressed BC7/BC5 DDS slices; remove bogus ctor `glGenerateMipmap` and cache `SupportsAnisotropyExtension()`.
  - Track a world-space bounding sphere/AABB on `ParticleSystem` (updated in `Update()`) and frustum-cull in `GatherRenderContext`.
  - Use `Frustum::IntersectsAABB` for both `RenderTerrain` and `RenderChunkManager` (and consider instanced chunk rendering via pooled splatmap `Texture2DArray`).
- **Verification:** Unit tests verifying `ParticleSystem` bounds culling, `TerrainRenderer` hash stability during async texture load, and `TerrainChunkManager` AABB culling.

---

### PERF-12: `WorldBiomeGenerator` Candidate-Grid Caching & `outBiomeMap` Reuse
- **Impact:** High (~50–70% faster procedural chunk generation; eliminates ~4.5M `Simplex2D` calls on 7×7 startup)
- **Current Problem:**
  - `Engine/src/Terrain/WorldBiomeGenerator.cpp:223-277, 398-544`: Pass 2 evaluates 14-octave warped noise for all 4,225 texels (`59,150 Simplex2D` calls) and stores `outBiomeMap`. Pass 3 (`scatterTier`) then ignores `outBiomeMap`, runs a 5×5 neighbor loop recomputing `EvaluateCellCandidate` **25×/cell**, and re-evaluates full 14-octave `EvaluateBiomeAtXZWithPOIs` for every candidate and higher-priority neighbor (~84k–100k `Simplex2D` + ~28k `std::exp` calls/chunk).
  - `EvaluateBiomeAtXZ` (`L236-242`) heap-allocates `std::vector<POISpawnDesc> localPOIs` on fallback surface queries.
- **Improvement:**
  - Precompute and cache each tier's candidate grid (`(maxCellX - minCellX + 5) × (maxCellZ - minCellZ + 5)`) once per chunk so `EvaluateCellCandidate` and exclusion checks execute at most once per cell.
  - Sample `outBiomeMap` directly for candidates inside chunk bounds (falling back to `EvaluateBiomeAtXZWithPOIs` only for the 1–2 cell exterior border needed for cross-chunk determinism); optionally evaluate splat noise at 33×33 (0.5m) and bilinearly upsample to 65×65 (4× splat-gen speedup).
  - Replace `std::vector<POISpawnDesc>` in `EvaluateBiomeAtXZ` with stack `std::array<POISpawnDesc, 9>` + `std::span`.
- **Verification:** Determinism unit tests verifying identical chunk generation for a fixed seed, cross-chunk seam continuity, and benchmark comparing `GenerateChunkData` wall-clock time before/after.

---

### PERF-13: `SteeringSystem` Single-Overlap Obstacle Query & Staggered Sandbox AI
- **Impact:** High (cuts ~672–744 Box2D queries/frame to ~8–15, eliminates ~1,400 empty-fire probes/frame and $O(E^2)$ neighbor separation)
- **Current Problem:**
  - `Engine/src/AI/SteeringSystem.cpp:165-235` & `Engine/src/Physics/PhysicsQueries.cpp:301-333`: Every chasing enemy runs 12 `RaycastClosestXZ` calls/frame, each executing **both** `b2World_OverlapShape` and `b2World_CastRay` (**24 Box2D BVH queries/agent/frame**), plus 48–60 `IsBurningAtXZ` probes even when 0 fire cells exist, plus `glm::length` (`sqrt`) over all `E-1` neighbors regardless of distance.
  - `Sandbox/src/Scripts/EnemyAIController.cpp:287-320` & `EnemyArchetypes.h:64-135, 184`: Runs steering every frame at 60+ Hz, repeats full `O(N)` tag/scene scans in `ThrallArchetype::SelectTarget` and default `SelectTarget`, and builds 3 `std::function` closures per attack frame in `BuildAttackContext` (`EnemyAIController.cpp:335-362`).
  - Non-runtime fallback in `PhysicsQueries.cpp:150-236, 339-686` ignores `m_StaticGrid` and allocates 3 `std::vector`s per entity via `GetComponents<T>()`.
- **Improvement:**
  - Replace the 12 obstacle raycasts in `SteeringSystem::EvaluateContextMap` with **1 `b2World_OverlapShape`** (circle of radius `startOffset + whiskerLen`) and project overlapping obstacles analytically onto the 12 slots (up to **24× fewer Box2D traversals**).
  - Guard obstacle/fire loops with `safeAvoidanceWeight > 0` and `scene.HasActiveFire()`; when fire is active, iterate only local `FireCellCoord` bounds once instead of ray-marching 60 probes; reject neighbors by `distSq >= sepRadiusSq` before `sqrt`.
  - Add an optional `bool checkOriginContainment = false` parameter to `RaycastClosestXZ` (or inspect Box2D v3's `fraction == 0.0f` hit) and fix non-runtime `PhysicsQueries` to use `ComponentMask128` + `ForEachComponent<T>` + `m_StaticGrid` + clamped tilemap/DDA traversal.
  - In `EnemyAIController`: stagger steering to **10–15 Hz** (`uuid % 4` phase offset) caching `m_DesiredVelocityXZ`, query targets/neighbors from a per-frame `CombatFrameCache` (using `Scene::m_TagBuckets` + 2m spatial grid for `r ≤ 1.2m` neighbors), and replace the 3 `std::function`s in `EnemyAttackContext` with a non-owning callback struct/pointer.
- **Verification:** SteeringSystem obstacle/fire/separation unit tests + EnemyAIController chase/attack tests pass.

---

### PERF-14: `LightQuerySystem` Distance-First Culling & Per-Frame Packed Light Snapshot
- **Impact:** High (eliminates wasted `sin()`/`sqrt()`/`pow()`/`Transform` spinlocks on out-of-range lights and $O(N)$ `SafeLifeline` scans)
- **Current Problem:**
  - `Engine/src/Scene/LightQuerySystem.cpp:37-140` & `PointLightComponent.h:45-79`: Linearly scans `m_PointLightEntities` (including inactive pooled lights that are never unregistered on `SetActive(false)`). For every light, it calls `IsActiveInHierarchy()`, `GetComponent<PointLightComponent>()`, `EvaluateEffectiveIntensity()` (**2× `std::sin()`**), `GetWorldPosition()` (`Transform` spinlock), `std::sqrt()`, and `std::pow()` **before** testing `distSqXZ >= safeRadius * safeRadius`.
  - `Sandbox/src/Scripts/TorchComponent.cpp:337-355`: `IsShelteredBySafeLifeline` linearly scans all ~5,670 `scene.GetGameObjects()` instead of `scene.GetPointLightEntities()`.
- **Improvement:**
  - Immediately reject lights with `distSqXZ >= safeRadius * safeRadius` before computing flicker `sin()`, `sqrt()`, or `pow()`; unregister/re-register `PointLightComponent` on `OnDisable`/`OnEnable`.
  - Build a compact per-frame `std::vector<PackedPointLight>` POD snapshot (pre-evaluated `worldXZ`, `radiusSq`, `invRadius`, `effectiveIntensity`, `falloff`, `semantic`, `priority`) indexed in a coarse 4m 2D spatial grid once per frame after transforms update.
  - Switch `TorchComponent::IsShelteredBySafeLifeline` to `scene.GetPointLightEntities()` (or the packed light table) and evaluate `UpdateSearingRim` on its `0.25s` tick.
- **Verification:** Illumination & Torch Darkness Dread / SafeLifeline unit tests pass, including inactive pooled lights contributing 0 illumination.

---

### PERF-15: `Animator` Load-Time Directional Clip Index & Zero-Alloc Event Dispatch
- **Impact:** High (eliminates $O(N)$ camera scan + ~8 heap allocations per animated entity per frame + $O(L^2)$ event dispatch)
- **Current Problem:**
  - `Engine/src/Animation/Animator.cpp:197-220, 327-481, 592-609`: `PlayState()` runs every frame even on unchanged state/facing, calling $O(N)$ `GetActiveCamera()`, heap-allocating `std::vector<std::string>` + 4–7 concatenated `std::string`s in `ResolveClipName()`, and churning `GetComponent<SpriteRenderer>()` + `shared_ptr<SubTexture2D>` refcounts. One-shot completion calls `GetCameraBasis` + `ResolveClipName` twice.
  - `Engine/src/Animation/Animator.cpp:131-178`: `TriggerFrameEvents()` unconditionally heap-allocates `matchingEvents.reserve(...)` even when 0 events match the frame; `DispatchEvent()` copies `std::vector<std::function>` and runs $O(L^2)$ `std::any_of`. `AnimationClip` duplicates `Frames` and `frames`.
- **Improvement:**
  - Pre-build a directional lookup table in `AddClip()` (`StateHash → std::array<AnimationClip*, 5>` indexed by `FacingDirection`) with transparent `std::string_view` hashing on `m_Clips`.
  - Early-out in `PlayState()` when `(stateName, facingDir, flipX)` is unchanged and `!forceRestart`; cache `SpriteRenderer*` on `Animator` and only update sub-texture when clip/frame changes.
  - Collect matching frame events into a stack `std::array<const AnimationEvent*, 8>` (skipping entirely when `Events.empty() || m_EventListeners.empty()`); guard `m_EventListeners` with a re-entrancy depth counter + deferred removal; deprecate duplicate `AnimationClip::frames`.
- **Verification:** All existing `Animator` & directional facing tests pass + new test asserting zero state/clip change when `PlayState` is called repeatedly with identical inputs.

---

### PERF-16: Background OGG Vorbis Streaming Thread & AudioManager Mixer Hygiene
- **Impact:** High (eliminates main-thread Vorbis decode & disk I/O hitches, 48 idle SDL mixer polls, and redundant per-frame SDL/trig calls)
- **Current Problem:**
  - `Engine/src/Audio/MusicDirector.cpp:158-301, 405-411`, `AudioManager.cpp:130-220, 314-476, 659-751`, `AudioStreamTrack.cpp:153, 234, 301-587`: `AudioManager::Update()` and `MusicDirector::Update()` decode OGG Vorbis + do synchronous disk I/O on the **main thread** while holding global/registry mutexes. `PlaySynchronizedStems` blocks the main thread opening 3 files, seeking to EOF (`stb_vorbis_stream_length_in_samples`), and decoding 36,864 frames.
  - `MusicDirector::ApplyGainsInternal` locks 2× `s_AudioMutex` + 2× `m_TrackMutex`/stem and calls `SDL_SetAudioStreamGain` every frame even when stopped/unchanged.
  - `PumpSpatialVoiceChunks` (`AudioManager.cpp:174-179`) computes `std::cos`/`std::sin` before checking if the buffer even needs refill (~95% wasted).
  - `AudioManager::Init` pre-binds all 48 idle `SDL_AudioStream`s to the playback device; `PlayRandomVariation` allocates `std::vector<size_t>` and calls CRT-locked `std::rand()`; each `VoiceSlot` owns a separate 8 KB `PannedBuffer`; `AudioStreamTrack::EnsureAudioStream` opens a separate logical OS device instead of binding to `AudioManager::GetPlaybackDevice()`.
- **Improvement:**
  - Move OGG Vorbis open/prime/refill (`AudioStreamTrack::Update` / `PumpFrames`) onto a dedicated low-priority streaming thread (or async `JobSystem` task) feeding double-buffered PCM rings; snapshot track handles before releasing `TrackRegistryState::Mutex`.
  - Cache last applied gain/spatial state on `AudioStreamTrack` & `VoiceSlot` (skip `SDL_SetAudioStreamGain` when delta `< 1e-4f`); move `CalculateConstantPowerGains` inside the `if (queuedFrames < target)` refill branch.
  - Leave pre-allocated voice streams unbound until `PlayOneShot`; maintain a dense active-voice list/freelist; replace `validIndices` vector + `std::rand()` with stack scan + `thread_local` SplitMix64; share one `s_PannedScratch` buffer; bind `AudioStreamTrack` to `AudioManager::GetPlaybackDevice()`.
- **Verification:** All AudioManager / MusicDirector / SpatialAudio unit tests pass without race/deadlock under stress start/stop/stem-switch tests.

---

### PERF-17: Sandbox Hot-Path Cleanup, Entity Pooling & `SceneContext` Hardening
- **Impact:** High (eliminates remaining Sandbox per-frame scans, unpooled hot projectile/ring allocations, and `SceneContext` negative-miss & leak bugs)
- **Current Problem:**
  - `Sandbox/src/Scripts/SanctuaryHubComponents.h:106-131, 193-223` & `AlphaHUDController.cpp:172-185`: `PlayerInteractionSensor::FindNearest` linearly scans all ~5,670 entities every frame in `AlphaRun` (which has **0** stations!) and `4×N` in `SanctuaryHub` (also compares `.y` instead of `.z` on XZ ground).
  - `Sandbox/src/Scripts/PlayerController.h:88-100, 214, 251, 286-292, 345-383`: Calls `GetActiveCamera()` 3×/frame, `OverlapCircleXZ` every frame for pack zoom, and string-based `FindChildByName("TorchSocket"/"WeaponSocket")` every frame.
  - `Sandbox/src/Scripts/SceneContext.h:17-150`: Missing negative cache (absent components re-scan all 5,670 entities every frame), double hash lookup per call (50+/frame with magnetized pickups), and `Invalidate()` is never called on scene destruction (unbounded static map leak).
  - `Sandbox/src/Scripts/ArenaStreamingDriver.h:50-85` & `HarvestableComponent.h:42-90`: Runs 25 consecutive 5,670-entity `BindHarvestableProps` scans during chunk upload, ticks 769 idle static props every frame, runs empty-fire-grid scans, and destroys pooled felled trees instead of releasing them.
  - Unpooled hot entities & remaining allocating `FindGameObjectsWithTag` calls: `SplinterProjectileComponent` (5–7 unpooled CCD bodies + `unordered_set` for ≤3 hits), `JiangshiLandingRing`, `ShockwaveRing`, `ConsecrationZone`, `DeployableStructures.h:240` (`ThumperBehavior`), `RuneStrategies.h:46, 74, 108`, `RuneEffectsComponents.h:90, 105`, `FireHazardComponent.h:45`, `TarSiphonBehavior` (`DeployableStructures.h:291-308` unconditionally dirtying chunk splatmaps every 3s), `PickupComponent` (`4u` prewarm + per-acquire texture reload), `WaveDirectorComponent` (double `ConfigureArchetype` + unpruned `m_ActiveBossUUIDs`), `KineticBowlingComponent` (`unordered_map` + `sqrt` + player scan), `WeaponController` (per-hit `GetComponent<PlayerStatsComponent>`).
- **Improvement:**
  - Register `SanctuaryStationComponent` instances in a per-scene list (`O(1)` empty check in `AlphaRun`, fix XZ `.z` distance).
  - Have `PlayerController` read self `CameraComponent` first, cache socket `Transform*`, and throttle pack-zoom `OverlapCircleXZ` to ~5–10 Hz.
  - Add negative-cache tracking (`EntityCountAtMiss`), 1-slot last-scene fast path, and teardown `SceneContext::Invalidate()` calls; add per-frame `PlayerPosXZ` snapshot for `PickupComponent`.
  - Bind `HarvestableComponent` via chunk-spawn callback (not full-scene scan), disable until felled, add `OnPoolAcquire`/`OnPoolRelease`, and early-out fire ticks when `activeFireCount == 0`.
  - Pool `BarricadeSplinter` (with `std::array<uint64_t, 4>` hit list), `JiangshiLandingRing`, `ShockwaveRing`, and `ConsecrationZone`; prewarm 24–32 AshEmbers & 16 WoodLogs with cached `PickupSpec` textures; replace all 6 allocating `FindGameObjectsWithTag` calls with `OverlapCircleXZ` or indexed tag buckets; skip redundant `TarSiphon` repaints; prune `m_ActiveBossUUIDs` & avoid double `ConfigureArchetype`; replace `KineticBowlingComponent::m_HitCooldowns` map with fixed `std::array<std::pair<uint64_t, float>, 6>` + squared speed check; hoist `pStats` & cache `m_Behavior` in `WeaponController`.
- **Verification:** Full `SandboxUnitTests` suite + new tests for `SceneContext` negative caching/invalidation, pooled splinters/rings, `PlayerInteractionSensor` XZ distance, and `WaveDirector` boss UUID pruning.

---

## Phase 3 — Structural & Data-Oriented Engine Evolution

### PERF-18: Lock-Free `Transform` Hierarchy, Fast Analytical TRS & Inline `Transform`
- **Impact:** Medium–High (eliminates per-read atomic spinlocks, recursive ancestor walks, 5-`mat4` products, and 1 heap allocation per entity)
- **Current Problem:**
  - `Engine/src/Scene/Transform.cpp:13-17, 58-75, 210-235, 290-304`: `GetWorldMatrix()` unconditionally recurses to root, takes a busy-spin `std::atomic_flag` (no pause backoff, cache-line bounce on read-only calls), compares 9 floats, and runs 4 full `mat4 * mat4` multiplications (256 FMAs + 3 `sin`/`cos`) even when `rotation == (0,0,0)`. `GetInterpolatedTransformMatrix` has zero caching.
  - `Transform` (~224B) is heap-allocated separately via `unique_ptr<Transform>` inside every `GameObject` and heap-allocates `std::vector<Transform*> m_Children`.
- **Improvement:**
  - Embed `Transform` **inline by value** inside `GameObject`, replace `std::vector<Transform*> m_Children` with an intrusive sibling linked list (`m_FirstChild`, `m_NextSibling`), and remove `m_CacheLock` / `m_LastPosition/Rotation/Scale`.
  - Run a top-down depth-ordered `Scene::UpdateWorldTransforms()` pass (parallelizable per depth level) before rendering/queries so `GetWorldMatrix()` returns `const glm::mat4&` in $O(1)$ with zero locking.
  - Replace 4× `mat4` products in `GetLocalMatrix()` with direct analytical TRS (and a 6-op fast path when `rotation == vec3(0)`); cache interpolated world matrices per `(frameCount, alpha)`.
- **Verification:** Transform hierarchy, dirty propagation, reparenting, and interpolation unit tests pass.

---

### PERF-19: Handle-Based `EntityPoolManager` & Separate Inactive Pool Storage
- **Impact:** Medium–High (removes thousands of inactive pooled entities from active scene scans, eliminates string allocs & double spatial-grid invalidation)
- **Current Problem:**
  - `Engine/src/Scene/EntityPoolManager.cpp:41-169, 223-231` & `Scene.cpp:491-654`: Methods take `const std::string&` (heap-allocating >15B keys like `"pool_tar_firewall"`), `ReleaseToPool` copies `poolKey` by value, `AcquirePooled` hashes `m_Pools` up to 4× and double-invalidates the static spatial grid, inactive pooled entities remain in `Scene::m_GameObjects` forever, and pool misses dynamically parse `nlohmann::json`.
- **Improvement:**
  - Add interned `uint32_t PoolHandle` (indexing `std::vector<EntityPool>`) alongside transparent `std::string_view` overloads, and store `uint32_t m_PoolId` (instead of 32B `std::string m_PoolKey`) on `GameObject`.
  - Move inactive pooled entities out of `Scene::m_GameObjects` into pool-owned storage so reserves never inflate active scene traversals.
  - Guard `NotifyStaticSpatialColliderStateChanged()` with `IsActiveInHierarchy()` to prevent double invalidation on acquire, and replace JSON-driven runtime cloning in `Prefab` with a compiled prototype/template clone path.
- **Verification:** EntityPoolManager prewarm/acquire/release/destroy tests + assert `scene.GetGameObjects().size()` excludes inactive pooled reserves.

---

### PERF-20: `JobSystem` Lock-Free Instance, Work-Stealing Upgrade & Parallel `Scene::Update`
- **Impact:** Medium–High (eliminates cross-core `shared_mutex` bouncing, wake-mutex storms, $O(W)$ lock stealing, and unlocks multi-core `Scene::Update`)
- **Current Problem:**
  - `Engine/src/Core/JobSystem.cpp:10, 146-494` & `JobSystem.h:141-344`: Global `std::shared_mutex s_InstanceMutex` is locked on every `SubmitRawJob`, `ExecuteOneJob`, `IsInitialized`, and `GetWorkerCount`; `m_PendingJobs` uses `seq_cst` on every push/pop; submitting $C$ chunks locks `m_WakeMutex` and calls `notify_one()` $C$ times; `FindWork`/`ExecuteOneJob` lock every empty victim's mutex ($O(W)$) and probe unused `m_GlobalQueue`; `ParallelForImpl` spills to heap at `>64` chunks and pushes the caller's own chunk only to steal it back.
  - `Engine/src/Physics/PhysicsWorld2D.cpp:644-815` & `PhysicsWorld2D.h:179-183`: Box2D worker dispatch hits `s_InstanceMutex` per chunk and contends on non-padded `m_WorkerLeaseMask` (false sharing with counters).
  - `Engine/src/Scene/Scene.cpp:704-742`: `Scene::Update` runs 100% serially while worker threads sit idle.
- **Improvement:**
  - Replace `s_InstanceMutex` with `std::atomic<JobSystem*> s_ActiveInstance`; add `SubmitRawJobsBatch(std::span<const QueuedJob>)` (single `m_PendingJobs` update + single `notify_all()`); cap `ParallelFor` chunks to `<= kInlineChunkLimit` and execute the final chunk inline on the caller thread.
  - Upgrade `WorkerQueue` to a lock-free **Chase-Lev work-stealing deque** (or atomic `m_ApproxSize` fast-exit + randomized steal start) and remove unused `m_GlobalQueue` probes when workers exist; pool `JobState` in a freelist and specialize single-dependency `DispatchAfter`.
  - Map Box2D `workerIndex` directly from `JobSystem::GetCurrentWorkerIndex()` (+ dedicated main-thread slot) and `alignas(64)` separate counters.
  - Parallelize data-independent `Scene::Update` kernels (`SquashStretch`, `ParticleSystem`, `Animator` time-stepping with deferred main-thread events, depth-level `Transform` updates) via `ParallelForBatched` (threshold `>= 128`).
- **Verification:** `JobSystem` concurrency & Box2D multi-threaded physics stress tests + `Scene::Update` determinism tests.

---

### PERF-21: UI Pass Zero-Alloc Quads, Cached `UILabel` Layout & `SceneRenderer` CPU Cleanup
- **Impact:** Medium (eliminates per-frame UI heap allocations, static text relayout, `m_FoliageInteractorGrid` churn, and 148B value sorting)
- **Current Problem:**
  - `Engine/src/Renderer/SceneRenderer.cpp:547-569, 880-1047` & `Engine/src/UI/Font.cpp:230-391`: `GatherRenderContext` allocates `std::vector`s via `GetComponents<UI*>()`; `UIPanel`/`UIMinimap`/`UIRadialWheel::GenerateQuads` allocate and return new `std::vector<UIQuad>` (copying `shared_ptr<Texture>`) every frame; `UILabel` recomputes full UTF-8 + kerning `Font::ComputeLayout()` every frame even for static text.
  - `Engine/src/Renderer/SceneRenderer.cpp:168-570, 791-796`: Scans `m_GameObjects` 4×/frame (ignoring `GetPointLightEntities()`), destroys & reallocates `m_FoliageInteractorGrid` (`unordered_map` + `vector`s) every frame for **at most 8** rigidbodies, recomputes `WindComponent` `cos`/`sin` per standee, and value-sorts 148-byte `StandeeRenderCommand`s.
  - `Engine/include/Engine/Renderer/Renderer2D.h:20-31`: `QuadVertex` is 80B/vertex (320B/quad) even for UI/Shadow/Particle passes.
- **Improvement:**
  - Cache `TextLayoutResult` inside `UILabel` (rebuild only when text/font/scale/wrap/align/pos changes); change `GenerateQuads` to append into a reusable `std::vector<UIQuad>&` scratch buffer storing raw `const Texture*`; replace `std::stable_sort` with `std::sort` on a member `m_UIItemsScratch`.
  - Delete `m_FoliageInteractorGrid` and linearly scan the `<= 8` `m_FoliageScratch` entries with squared-distance early-out; precompute wind `dirXZ` once/frame; use `scene.GetPointLightEntities()`; sort lightweight `(float viewDepth, uint32_t cmdIndex)` keys.
  - Pack `QuadVertex::Color` as `uint32_t RGBA8` (saving 12B/vertex) and use slim vertex formats (24–40B) for Shadow/UI/Particle batches.
- **Verification:** UI layout/wrapping/rendering & SceneRenderer standee sorting unit tests pass.

---

### PERF-22: Core, Physics, AI & Editor Polish
- **Impact:** Low–Medium (cleans up residual lock contention, substep overhead, and main-loop/editor micro-bottlenecks)
- **Current Problem:**
  - **ResourceManager (`Engine/src/Core/ResourceManager.cpp:320-607`):** Exclusive `std::mutex` + 2 `std::string` heap copies per cache hit; `LoadTextureAsync` runs up to 4 blocking FS syscalls + OpenGL placeholder creation under lock on main thread; DDS parsed twice.
  - **Physics (`Engine/src/Physics/Rigidbody2D.cpp:485-502`, `PhysicsWorld2D.cpp:579-609, 927-956, 1333-1465`, `PhysicsInternalHelpers.h:46-48`):** `Rigidbody2D::FixedUpdate` forces all rigidbodies into `m_FixedUpdateEntities` and samples splatmaps every substep even when stationary; Box2D contact/hit events are enabled on all static props/tilemaps regardless of listeners; `ProcessPhysicsEvents` does $O(B \cdot (H+B))$ `vector::insert` dedup; `CreateRuntimeTilemapBody` only merges horizontally (not 2D greedy rects).
  - **AI & Tilemap (`Engine/include/Engine/AI/StateMachine.h:16-138`, `Tilemap.h:25-37`):** `StateMachine` does a hash lookup + `std::function` value copy per agent per frame and owns a per-agent `std::deque`; `Tilemap` does `unordered_map::find()` per visible tile per frame.
  - **Core & Editor (`Application.cpp:110-169`, `Time.cpp:118-159`, `SceneManager.cpp:42-44`, `Input.cpp:215-219`, `PerspectiveCamera.cpp:97-150`, `DecalManager.cpp:131-136`, `TilePalettePanel.cpp:17-33`, `ContentBrowserPanel.cpp:109-153`):** No minimized-window sleep in `Application::Run()`; `Time::Update()` divides perf ticks in 32-bit `float`; `SceneManager::GetActiveScene()` copies `shared_ptr` by value; `PerspectiveCamera` rebuilds view + `glm::inverse` 4×/frame without equality checks; `DecalManager` computes `sqrt` per decal/frame; `TilePalettePanel` scans `GetGameObjects()` twice/frame; `ContentBrowserPanel` runs `std::filesystem::relative` + `ToLowerASCII` every ImGui frame.
- **Improvement:**
  - Switch `ResourceManager` caches to `std::shared_mutex` + `std::string_view`, move `ResolveTextureDiskPath()` to worker thread, create placeholders outside lock, and store parsed `DDSInfo` in `PendingTextureUpload`.
  - Remove `Rigidbody2D::FixedUpdate` override (update terrain damping inside `PhysicsWorld2D` strictly for moved bodies), gate Box2D contact/hit events on listener presence, replace `vector::insert` dedup with sort+unique or flat hash set, and use 2D greedy rectangle merging for tilemap walls.
  - Share immutable `StateMachine` tables + cache `const State* m_ActiveState` + inline `std::array<int, 8>` queue; use direct-indexed `std::vector` in `TileSet` for IDs `< 4096`.
  - Pause rendering when minimized; cache `double s_InvPerfFreq` in `Time`; add `Scene* SceneManager::GetActiveSceneRaw()`; add lazy `m_ViewDirty` + equality guards to `PerspectiveCamera`; cache `GroundDecal::BoundingRadius`; cache terrain UUID in `TilePalettePanel` and breadcrumb/lowercased filter in `ContentBrowserPanel`.
- **Verification:** Full Debug & Release `EngineTests` and `EngineSandbox` build + pass with zero regressions.
