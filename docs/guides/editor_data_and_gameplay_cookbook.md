# Editor Tooling Workflow, JSON Data Schema Reference & Gameplay Cookbook (`DOC-08`)

> **Scope:** Dear ImGui Editor panels, debug gizmos, `.prefab` authoring, JSON data registry & `PlayerProfileData` schemas, and copy-pasteable C++20 / CLI gameplay recipes.  
> **Key Files:** [EditorLayer.h](../../Sandbox/src/Editor/EditorLayer.h) · [SceneViewportPanel.h](../../Sandbox/src/Panels/SceneViewportPanel.h) · [SceneHierarchyPanel.h](../../Sandbox/src/Panels/SceneHierarchyPanel.h) · [InspectorPanel.h](../../Sandbox/src/Panels/Inspector/InspectorPanel.h) · [ContentBrowserPanel.h](../../Sandbox/src/Panels/ContentBrowserPanel.h) · [TilePalettePanel.h](../../Sandbox/src/Panels/TilePalettePanel.h) · [GameplayDefinitions.h](../../Engine/include/Engine/Data/GameplayDefinitions.h) · [SaveManager.h](../../Engine/include/Engine/Data/SaveManager.h) · [WeaponController.h](../../Sandbox/src/Scripts/Weapons/WeaponController.h) · [EnemyAIController.h](../../Sandbox/src/Scripts/Enemies/EnemyAIController.h)  
> **Data & Test Suites:** [roots.json](../../Sandbox/assets/data/roots.json) · [branches.json](../../Sandbox/assets/data/branches.json) · [runes.json](../../Sandbox/assets/data/runes.json) · [weapons.json](../../Sandbox/assets/data/weapons.json) · [drops.json](../../Sandbox/assets/data/drops.json) · [enemies.json](../../Sandbox/assets/data/enemies.json) · [DataRegistryTests.cpp](../../Tests/src/Data/DataRegistryTests.cpp) · [SaveManagerTests.cpp](../../Tests/src/Data/SaveManagerTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. Editor Tooling Workflow (`EDT-01` – `EDT-03`)

Launch the Editor build (`cmake --preset editor` / `EngineSandbox.exe`) to access the 7 dockable panels managed by `EditorLayer` ([EditorLayer.h](../../Sandbox/src/Editor/EditorLayer.h)):

| Panel / Tool | Source | Key Capabilities |
| :--- | :--- | :--- |
| **Scene Viewport & Aspect Simulator (`EDT-01`)** | [SceneViewportPanel.h](../../Sandbox/src/Panels/SceneViewportPanel.h) | Interactive 3D diorama camera, Play/Stop runtime toggle, `ViewportAspectSimulator` (`16:9`, `4:3`, `9:16`, `10:16`) with `5%` mobile safe-area overlay, and `F5` shader/asset hot-reload. |
| **2.5D Debug Gizmos (`EDT-02`)** | [SceneRenderer.h](../../Engine/include/Engine/Renderer/SceneRenderer.h) | `RenderPassDebugGizmos()` draws Box2D `(X, Z)` collider shapes, `PointLightComponent` `SafeLifeline` / `SearingRim` circles, and timed weapon cleave hitbox arcs. |
| **Hierarchy & `.prefab` Authoring (`EDT-03`)** | [SceneHierarchyPanel.h](../../Sandbox/src/Panels/SceneHierarchyPanel.h), [ContentBrowserPanel.h](../../Sandbox/src/Panels/ContentBrowserPanel.h) | Drag any entity tree from Hierarchy into the Content Browser to snapshot a `.prefab` (`Prefab::CreateFromGameObject`); drag thumbnails onto the 3D Viewport to spawn at cursor $Y = 0$. |
| **Inspector & `Animator` Scrubber (`EDT-03`)** | [InspectorPanel.h](../../Sandbox/src/Panels/Inspector/InspectorPanel.h), [InspectorPhysicsDrawers.cpp](../../Sandbox/src/Panels/Inspector/InspectorPhysicsDrawers.cpp), [InspectorRenderDrawers.cpp](../../Sandbox/src/Panels/Inspector/InspectorRenderDrawers.cpp) | Edit components safely via `GameObject` UUID selection; scrub `Animator` frames (`Animator::ScrubToFrame`) and author frame `AnimationEvent` socket offsets live. |
| **Terrain Splat & Tile Palette** | [InspectorTerrainDrawers.cpp](../../Sandbox/src/Panels/Inspector/InspectorTerrainDrawers.cpp), [TilePalettePanel.h](../../Sandbox/src/Panels/TilePalettePanel.h) | Paint 8-layer terrain splatmaps (`Layer 2` = `TarBogs`, `Layer 4` = `SanctuaryCobble`) with radial brush falloff and stamp `Tilemap` tilesets. |

---

## 2. Complete JSON Data Schema Reference (`SAV-01`, `SAV-02`)

All gameplay tables live under `Sandbox/assets/data/*.json` and are parsed defensively via `Engine::JsonHelper::Get<T>()` in [GameplayDefinitions.h](../../Engine/include/Engine/Data/GameplayDefinitions.h). Invalid or missing fields fall back to struct defaults without crashing.

### 2.1 `roots.json` (16 Permanent Hub Roots — `RootDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id` | `string` | `""` | Unique root identifier (e.g., `"root_iron_bones"`) |
| `Name`, `Description`, `Icon` | `string` | `""` | UI display text & icon texture key |
| `Category` | `string` | `"Physical"` | `"Physical"` or `"Spiritual"` |
| `MaxRank` | `uint32` | `5` | Maximum purchasable rank in Sanctuary Root Altar |
| `BaseCostAshes` | `uint32` | `100` | Rank 1 cost in Banked Ashes |
| `CostMultiplier` | `float` | `1.5f` | Exponential cost scaling per rank |
| `StatModifier`, `ModifierPerRank` | `string`, `float` | `""`, `0.1f` | Stat key & per-rank delta |

### 2.2 `branches.json` (24 In-Run Draft Branches — `BranchDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id`, `Name`, `Description`, `Icon` | `string` | `""` | Unique branch ID & draft card metadata |
| `Rarity` | `string` | `"Common"` | `"Common"`, `"Rare"`, `"Epic"`, `"Legendary"` |
| `Tags` | `string[]` | `[]` | Synergy filter tags |
| `StatModifier`, `Value` | `string`, `float` | `""`, `0.0f` | Applied modifier key & magnitude |

### 2.3 `runes.json` (4 Active Torch Runes — `RuneDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id`, `Name`, `Description`, `Icon` | `string` | `""` | E.g., `"rune_ignite"`, `"rune_chronos"`, `"rune_shockwave"`, `"rune_consecrate"` |
| `FuelCost` | `float` | `10.0f` | Torch fuel consumed on cast |
| `CooldownSec` | `float` | `5.0f` | Base cooldown (scaled by `RuneCooldownMultiplier`) |
| `Radius`, `DurationSec` | `float` | `6.0f`, `3.0f` | AoE radius (m) & active spell duration (s) |

### 2.4 `weapons.json` (9 Weapons: 3 Archetypes × 3 Tiers — `WeaponDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id`, `Name`, `Sprite` | `string` | `""` | E.g., `"weapon_maul_t1"`, `"tex_maul_t1"` |
| `WeaponType` | `string` | `"Maul"` | `"Maul"`, `"Halberd"`, or `"Sickle"` |
| `Tier` | `uint32` | `1` | `1`, `2`, or `3` |
| `Damage`, `SwingArcDeg`, `Reach` | `float` | `25.0`, `120.0`, `2.5` | Base cleave damage, arc width (deg), and reach (m) |
| `KnockbackImpulse`, `AttackRate` | `float` | `18.0`, `1.2` | Box2D impulse magnitude & swings/sec |

### 2.5 `drops.json` (4 Tactical Deployables — `DropDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id`, `Name`, `Description`, `Icon` | `string` | `""` | E.g., `"drop_barricade"`, `"drop_beacon"`, `"drop_siphon"`, `"drop_springboard"` |
| `WoodCost` | `uint32` | `4` | Wood consumed from `PlayerStatsComponent::Wood` |
| `BuildTimeSec`, `Health` | `float` | `0.5f`, `100.0f` | Placement build time & structure HP |
| `PrefabPath` | `string` | `""` | Relative prefab path under `Sandbox/assets/` (verified by `DataRegistryTests`) |

### 2.6 `enemies.json` (5 Enemy Archetypes — `EnemyDefinition`)

| Field | Type | Default | Notes / Validation |
| :--- | :---: | :---: | :--- |
| `Id`, `Name`, `SpriteSheet` | `string` | `""` | Archetype ID, display name, and cutout sprite sheet |
| `Archetype` | `string` | `"Swarm"` | `"Swarm"` (Ghoul/Thrall), `"Jumper"` (Jiangshi), `"EliteStalker"` (Wendigo/Wisp) |
| `Health`, `MoveSpeed`, `Damage` | `float` | `40.0`, `3.5`, `10.0` | Base HP, XZ movement speed (m/s), and contact/attack damage |
| `Mass`, `LightVulnerability` | `float` | `30.0`, `1.0` | Physics mass (kg, affects bowling momentum) & Searing Rim burn multiplier |

### 2.7 `PlayerProfileData` (`SaveManager`, `SAV-02`)

`SaveManager` ([SaveManager.h](../../Engine/include/Engine/Data/SaveManager.h)) writes `slot_<N>.json` atomically (`tmp` → `.bak` rotation → rename) and automatically recovers from `.bak` on parse failure without overwriting the valid backup:
- **Progression:** `SchemaVersion` (`1`), `BankedAshes`, `TotalRuns`, `BestSurvivalSeconds`, `UnlockedRootRanks` (`map<string, uint32>`), `DiscoveredRunes`, `RescuedCompanions`.
- **Settings:** `BusVolumes` (`[Master, Music, SFX, Ambience, UI]`), `Fullscreen`, `VSync`, and `CustomActionBindings` (JSON from `Input::SerializeBindingsToString()`).

---

## 3. Step-by-Step Gameplay Scripting Cookbook

### Recipe 1: Authoring a Melee Weapon Swing with Frame Events, Cleave, Knockback, Hit-Stop & Trauma

See [WeaponController.cpp](../../Sandbox/src/Scripts/Weapons/WeaponController.cpp) and [Animator.h](../../Engine/include/Engine/Animation/Animator.h):

```cpp
// 1. Register an Animator frame event listener in Awake() / Start()
if (auto* anim = go->GetComponent<Engine::Animator>()) {
    anim->AddEventListener([this](std::string_view eventId, const Engine::AnimationEvent& ev) {
        if (eventId != "ActiveCleave") return;
        const glm::vec2 socketOffset = anim->GetEventSocketOffset(ev); // Mirrors X on FlipX
        ExecuteCleaveArc(socketOffset);
    });
}

// 2. Execute PhysicsQueries::OverlapArcXZ + Knockback + Hit-Stop + Camera Trauma
std::vector<Engine::GameObject*> hits;
Engine::PhysicsQueries::OverlapArcXZ(
    *scene, originXZ, aimXZ, weapon.Reach, weapon.SwingArcDeg * 0.5f,
    Engine::PhysicsLayer::Enemy | Engine::PhysicsLayer::Environment, hits);

for (Engine::GameObject* target : hits) {
    if (auto* rb = target->GetComponent<Engine::Rigidbody2D>()) {
        rb->ApplyImpulseXZ(pushDir * weapon.KnockbackImpulse);
    }
}
if (!hits.empty()) {
    Engine::Time::TriggerHitStop(cfg.HitStopSec, 0.02f);
    if (auto* cam = player->GetComponent<Engine::CameraComponent>()) {
        cam->AddTrauma(cfg.Trauma, -aimXZ * 0.18f);
    }
}
```

### Recipe 2: Building an Enemy AI Brain (`StateMachine` + `SteeringSystem` + `LightQuerySystem` + `Ballistics`)

See [EnemyAIController.cpp](../../Sandbox/src/Scripts/Enemies/EnemyAIController.cpp):

```cpp
// 1. Query CPU illumination at enemy XZ (for Searing Rim burn or Wisp orbit)
const Engine::IlluminationSample light = scene.EvaluateIlluminationAtXZ(enemyXZ);
if (light.IsInSearingRim(0.82f)) {
    statusEffects->ApplyBurn(light.SafeIntensity * def.LightVulnerability);
}

// 2. Compute 12-slot polar context steering (seek / orbit + fire & obstacle avoidance)
Engine::SteeringParams params;
params.MaxSpeed = def.MoveSpeed;
params.TargetOrbitRadius = isWisp ? 6.5f : 0.0f;
const glm::vec2 moveVel = Engine::SteeringSystem::ComputeContextSteeringXZ(
    scene, enemyGo, playerXZ, neighborPositionsXZ, params);

// 3. Closed-form intercept hop for Jumper archetypes (Jiangshi)
if (shouldLeap) {
    const auto arc = Engine::Ballistics::SolveInterceptHopArc(
        enemyXZ, playerXZ, playerVelXZ, /*maxHopRange=*/6.5f, /*flightSec=*/0.65f, -22.0f, 0.75f);
    rb->SetVelocityXZ(arc.VelocityXZ);
    rb->LaunchVertical(arc.InitialVelocityY);
}
```

### Recipe 3: Processing a Character Sprite Strip via `--process-cutout` & Wiring Clips

1. **Paint & Export:** Paint frames on a `512×512` (or `1024×1024`) grid with `#00FF00` Chroma-Green (or transparent PNG) and **no baked ground shadow** ([DIORAMA_ART_WORKFLOW.md](../DIORAMA_ART_WORKFLOW.md)).
2. **Process Cutout:** Right-click in the Editor **Content Browser** (*Process Cutout*), or run the headless CLI:
   ```powershell
   .\build\Sandbox\Release\EngineSandbox.exe --process-cutout raw_hero_walk.png Sandbox/assets/diorama/hero_walk_cutout.png
   ```
   `CutoutProcessor` removes chroma key/spill, bottom-flushes feet to `UV.y = 0`, and applies 4-pass RGB alpha bleed.
3. **Wire Directional Clips:** Set `Animator::SetDirectionalScheme(DirectionalScheme::Cardinal_4Way)` (or `Horizontal_2Way`), register `"Idle"` / `"Walk"` / `"Attack"` `AnimationClip` strips in the Inspector or component `Awake()`, and scrub frames with `Animator::ScrubToFrame()` to place `AnimationEvent` triggers.
