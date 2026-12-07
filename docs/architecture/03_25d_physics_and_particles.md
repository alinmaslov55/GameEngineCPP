# 2.5D Box2D Physics (`XZ` + `Y`-Arc), Spatial Queries & Particle/Decal Manual (`DOC-04`)

> **Scope:** Top-down Box2D v3 `(X, Z)` ground simulation, analytical vertical `Y`-parabola, collision masks, spatial queries, Chronos Stasis, flipbook particles, and ground decals.  
> **Key Headers:** [PhysicsWorld2D.h](../../Engine/include/Engine/Physics/PhysicsWorld2D.h) · [PhysicsLayer.h](../../Engine/include/Engine/Physics/PhysicsLayer.h) · [PhysicsQueries.h](../../Engine/include/Engine/Physics/PhysicsQueries.h) · [Collision2DInfo.h](../../Engine/include/Engine/Physics/Collision2DInfo.h) · [Rigidbody2D.h](../../Engine/include/Engine/Physics/Components/Rigidbody2D.h) · [Collider2D.h](../../Engine/include/Engine/Physics/Components/Collider2D.h) · [ParticleSystem.h](../../Engine/include/Engine/Particles/ParticleSystem.h) · [DecalManager.h](../../Engine/include/Engine/Particles/DecalManager.h)  
> **Verification Suites:** [GroundPlanePhysicsTests.cpp](../../Tests/src/Physics/GroundPlanePhysicsTests.cpp) · [ContactAndSensorEventTests.cpp](../../Tests/src/Physics/ContactAndSensorEventTests.cpp) · [ElevationFilterTests.cpp](../../Tests/src/Physics/ElevationFilterTests.cpp) · [SpatialQueriesAndStasisTests.cpp](../../Tests/src/Physics/SpatialQueriesAndStasisTests.cpp) · [ParticleSystemTests.cpp](../../Tests/src/Particles/ParticleSystemTests.cpp) · [DecalManagerTests.cpp](../../Tests/src/Particles/DecalManagerTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. 2.5D Coordinate Mapping (`XZ` Box2D + Analytical `Y`-Parabola, `PHY-01`)

The engine runs Box2D v3 with zero gravity `(0, 0)` on the **3D horizontal `(X, Z)` ground plane**, paired with an independent analytical vertical `Y` integration pass for hops, knockups, and bouncing pickups.

```mermaid
flowchart LR
    T3D["3D Transform (X, Y, Z) & Rotation.y"] <-->|"b2Vec2(X, Z), theta = -yaw"| B2D["Box2D v3 World (x, z) [0 Gravity]"]
    T3D <-->|"VerticalVelocity, GravityScaleY"| YARC["IntegrateVerticalElevation(fixedDt) [Y >= 0]"]
```

### Coordinate & Yaw Conventions

- **Position:** $\text{b2Vec2}(x, y) \leftrightarrow (X, Z)$ in `Transform::position`.
- **Yaw Handedness:** Because $+Y$ rotation in 3D right-handed $(X, Y, Z)$ rotates $+Z$ toward $+X$ while Box2D 2D rotation rotates $+X$ toward $+Z$ in $(X, Z)$, the engine converts yaw via:

$$\theta_{\text{box2d}} = -\theta_{\text{world}, y}$$

- **Vertical Elevation (`Y`):** `Rigidbody2D::LaunchVertical(v0)` imparts upward velocity; `PhysicsWorld2D::IntegrateVerticalElevation(fixedDt)` integrates `Y` under gravity, bouncing at $Y = 0$ via `GroundRestitutionY` (e.g., bouncing wood/ash pickups).

---

## 2. Runtime Body Registration, Knockback, Terrain Friction & Events

### 2.1 Registration & Sync
- `PhysicsWorld2D::RegisterRuntimeBody(GameObject*)` ([PhysicsWorld2D.h](../../Engine/include/Engine/Physics/PhysicsWorld2D.h)) creates the `b2BodyId` and attached collider shapes (`BoxCollider2D`, `CircleCollider2D`, `CapsuleCollider2D`).
- `Scene::InstantiatePrefab()` defers registration until Pass 6 (`RegisterRuntimeBody`) so bodies are created at their final world position and scale. Dirty shape changes queue into `m_PendingPhysicsSync` and flush at the start of `PhysicsWorld2D::UpdateRuntime()`.

### 2.2 Knockback & Terrain Surface Friction
- **Knockback:** `Rigidbody2D::ApplyImpulseXZ(impulseXZ, wake)` ([Rigidbody2D.h](../../Engine/include/Engine/Physics/Components/Rigidbody2D.h)) applies linear impulses directly to Box2D, allowing weight-scaled domino bowling (`25 kg` Ghouls vs `90 kg` Wendigos).
- **Terrain Coupling:** When `Rigidbody2D::UseTerrainFriction == true`, controllers (e.g. `PlayerController`) sample `Scene::SampleSurfaceAtXZ()` and apply `LinearDamping` + `MaxSpeedMultiplier` (fast on Sanctuary Cobble, heavy drag in Tar Bogs, low friction on Chalk Highlands).

### 2.3 Post-Step Contact, Sensor & Hit Events
- During `b2World_Step(worldId, fixedDt, 4)`, Box2D runs across `JobSystem` tasks (worker slot cap `<= 63`).
- Immediately after step completion, `SyncMovedBodyTransform()` pulls `b2World_GetBodyEvents` for moved bodies only, and `ProcessPhysicsEvents()` dispatches snapshots safely on the main thread:
  - `OnCollisionEnter2D(const Collision2DInfo&)` — carries `Other`, `ContactPointXZ`, `NormalXZ`, `ApproachSpeed` (from `b2ContactHitEvent`), and `EffectiveImpulse` for domino collision damage ([Collision2DInfo.h](../../Engine/include/Engine/Physics/Collision2DInfo.h)).
  - `OnCollisionExit2D(GameObject*)`, `OnTriggerEnter2D(GameObject*)`, `OnTriggerExit2D(GameObject*)`.

---

## 3. `PhysicsLayer` Collision Masks & Airborne Pass-Through (`PHY-04`)

`PhysicsLayer` ([PhysicsLayer.h](../../Engine/include/Engine/Physics/PhysicsLayer.h)) aligns 1:1 with `EntityLayer` (`1ULL << 0` .. `1ULL << 9`):

| Layer Bit | Constant | Typical Entities |
| :---: | :--- | :--- |
| `1 << 0` | `Default` | Uncategorized geometry |
| `1 << 1` | `Environment` | Tall trees, cliffs, shrines, unvaultable walls |
| `1 << 2` | `LowObstacle` | Fences, bone piles, barricades (vaultable) |
| `1 << 3` | `Player` | Hero standee body |
| `1 << 4` | `Enemy` | Ghouls, Thralls, Jiangshi, Wisps, Wendigos |
| `1 << 5` | `Companion` | Friendly escort / tamed entities |
| `1 << 6` | `PlayerHitbox` | Weapon cleave arcs & player hitboxes |
| `1 << 7` | `EnemyHitbox` | Enemy melee hitboxes |
| `1 << 8` | `Projectile` | Shrapnel, bone spears, arrows |
| `1 << 9` | `Pickup` | Wood logs, ritual ash, soul hearts |

- **Airborne Pass-Through:** When an entity's elevation exceeds `Rigidbody2D::AirborneClearanceHeight` (`0.75m`), `PhysicsWorld2D` dynamically excludes `DefaultAirborneExcluded` (`LowObstacle | Enemy | Pickup`) from its Box2D shape filter mask so dodge-rolling hops and leaping Jiangshi pass cleanly over low obstacles and ground units, restoring the full mask upon landing.

---

## 4. `PhysicsQueries` & Chronos Stasis (`PHY-05`)

### 4.1 Spatial Queries ([PhysicsQueries.h](../../Engine/include/Engine/Physics/PhysicsQueries.h))

| Query | Signature | Use Case |
| :--- | :--- | :--- |
| `OverlapCircleXZ` | `(scene, centerXZ, radius, maskBits, outHits)` | AoE rune blasts, deployable clearance checks, pack-density camera zoom. |
| `OverlapArcXZ` | `(scene, originXZ, forwardXZ, radius, halfAngleDeg, maskBits, outHits)` | Directional melee cleaves (`Maul`, `Halberd`, `Sickle`) and forward cone aim-assist. |
| `RaycastClosestXZ` | `(scene, startXZ, endXZ, maskBits, outHit, checkOriginContainment)` | Line-of-sight checks, light occlusion queries, projectile intercepts. |

### 4.2 Selective Chronos Stasis (`Rigidbody2D::SetStasisFrozen`)

Calling `Rigidbody2D::SetStasisFrozen(true)` locks the entity's Box2D velocity/simulation in place (`Rune of Chronos`) while accumulating incoming `ApplyImpulseXZ()` hits into a queued impulse vector. Calling `SetStasisFrozen(false)` releases all queued impulses simultaneously for explosive kinetic bowling chains.

---

## 5. `ParticleSystem` (`VFX-01`) & `DecalManager` (`VFX-02`)

### 5.1 `ParticleSystem` ([ParticleSystem.h](../../Engine/include/Engine/Particles/ParticleSystem.h))
- **Orientations (`ParticleOrientation`):**
  - `CameraBillboard` — torch flames, embers, wisps, dust puffs.
  - `FlatGroundXZ` — ground-plane shockwave rings and weapon cleave arcs.
  - `VelocityAligned` — flying wood splinters, sparks, directional streaks.
- **Flipbook & Ground Bounce:** `FlipbookConfig` steps grid UV sheets (`Columns`, `Rows`, `TotalFrames`, `CyclesOverLifetime`, `RandomStartFrame`). Particles with `CollideGroundY = true` bounce against `GroundPlaneY` (`0.02f`) using `GroundBounceRestitution` and `GravityY`.
- **Pooling:** Implements `OnPoolAcquire()` / `OnPoolRelease()` and supports `JobSystem::ParallelForBatched` updates when `>= 128` active systems exist.

### 5.2 `DecalManager` ([DecalManager.h](../../Engine/include/Engine/Particles/DecalManager.h))
- **Ring Buffer:** Preallocated `maxDecals = 512` `GroundDecal` slots; `SpawnDecal()` overwrites the oldest slot in $O(1)$ when full.
- **Anti-Z-Fighting:** Lifts each decal by `kBaseLiftY = 0.005f` plus a monotonic `kMicroOffsetStepY = 0.00001f` per spawn sequence.
- **Frustum Culling & Chunk Cleanup:** `DecalManager::Render(camFrustum)` culls against each decal's precomputed `BoundingRadius` inside `SceneRenderer::RenderPassGroundPlane()`, and `ClearInChunk()` purges decals when terrain chunks stream out.
