# Master Engine Architecture & *"Life of a Frame"* Execution Guide (`DOC-01`)

> **Target Project:** *Umbral Physics Brawler* (`GameEngineCPP` — 2.5D Paper-Cutout Roguelite Physics Brawler)  
> **Engine Stack:** C++20 · OpenGL 4.1 Core · SDL3 · Box2D v3 · GLM · `stb` · `nlohmann-json` · Dear ImGui (optional) · GoogleTest  
> **Primary Entrypoints:** [Application.cpp](../Engine/src/Core/Application.cpp) · [Scene.cpp](../Engine/src/Scene/Scene.cpp) · [PhysicsWorld2D.cpp](../Engine/src/Physics/PhysicsWorld2D.cpp) · [SceneRenderer.cpp](../Engine/src/Renderer/SceneRenderer.cpp) · [CMakeLists.txt](../CMakeLists.txt)

---

## 1. Documentation Sitemap

| Document | Audience & Scope | Status |
| :--- | :--- | :---: |
| **[docs/README.md](README.md)** (`DOC-01`) | Master Architecture Map, *"Life of a Frame"* Sequence, Build & Test Matrix | `DONE` |
| **[01_core_concurrency_and_time.md](architecture/01_core_concurrency_and_time.md)** (`DOC-02`) | Core, `JobSystem` Concurrency, `Time`, `Input` & `ResourceManager` Reference | `DONE` |
| **[02_ecs_hierarchy_and_pooling.md](architecture/02_ecs_hierarchy_and_pooling.md)** (`DOC-03`) | ECS Lifecycle, Transform Sockets, Prefabs, Pooling & Serialization Guide | `DONE` |
| **[03_25d_physics_and_particles.md](architecture/03_25d_physics_and_particles.md)** (`DOC-04`) | 2.5D Box2D Physics (`XZ` + `Y`-Arc), Spatial Queries & Particle/Decal Manual | `DONE` |
| **[04_renderer_lighting_and_terrain.md](architecture/04_renderer_lighting_and_terrain.md)** (`DOC-05`) | 2.5D Cutout Renderer, Torch Shadows, Shaders & Infinite Terrain/Fire Manual | `DONE` |
| **[05_audio_animation_and_ai.md](architecture/05_audio_animation_and_ai.md)** (`DOC-06`) | Polyphonic Audio Mixer, Adaptive Stems, AI Context Steering, FSM & Ballistics | `DONE` |
| **[06_scalable_ui_and_minimap.md](architecture/06_scalable_ui_and_minimap.md)** (`DOC-07`) | Scalable UI Canvas, 9-Slice/Radial Widgets, BMFont, Minimap & Drop Wheel Manual | `DONE` |
| **[editor_data_and_gameplay_cookbook.md](guides/editor_data_and_gameplay_cookbook.md)** (`DOC-08`) | Editor Tooling Workflow, JSON Data Schema Reference & Gameplay Cookbook | `DONE` |
| **[features.md](features.md)** | Pre-production 43-feature engine specification & dependency DAG | `DONE` |
| **[alpha_game_features.md](alpha_game_features.md)** | Alpha v0.1 game pillars & gameplay feature matrix (`GAM-01`–`GAM-16`) | `DONE` |
| **[movement_and_controls_features.md](movement_and_controls_features.md)** | Multi-scheme locomotion, aim & control specs (`MOV-01`–`MOV-15`) | `DONE` |
| **[DIORAMA_ART_WORKFLOW.md](DIORAMA_ART_WORKFLOW.md)** | Paper-cutout art authoring, chroma-keying, bottom-flush pivots & wind tuning | `DONE` |
| **[remediation_and_documentation_plan.md](remediation_and_documentation_plan.md)** | Full post-audit remediation & documentation roadmap (`DOC-01`–`DOC-08`) | Active |

---

## 2. System Architecture Map

The codebase splits cleanly into three CMake targets: **`Engine`** (reusable static library), **`SandboxGameplay`** / **`EngineSandbox`** (game client + optional Dear ImGui Editor), and **`EngineTests`** (GoogleTest verification suite).

```mermaid
flowchart TD
    subgraph Client["Sandbox & Editor Layer (Sandbox/)"]
        EDT["EditorLayer (ENGINE_BUILD_EDITOR=ON)"]
        RTM["RuntimeLayer (ENGINE_DIST / Play Mode)"]
        SCR["Gameplay Scripts (PlayerController, WeaponController, AI)"]
    end

    subgraph Core["Core Services (Engine/Core)"]
        APP["Application & FrameProfiler"]
        WIN["Window (SDL3 + GL 4.1 Context)"]
        CLK["Time (Scaled / Unscaled / Fixed)"]
        INP["Input & InputActionMap"]
        JOB["JobSystem (Work-Stealing Workers)"]
        RES["ResourceManager (Async Load + GL Upload)"]
    end

    subgraph Sim["Simulation & World (Engine/Scene, Physics, Terrain)"]
        SCM["SceneManager (Transitions & Active Scene)"]
        ECS["Scene, GameObject, Transform & EntityPoolManager"]
        PHY["PhysicsWorld2D (Box2D v3 XZ + Y Elevation)"]
        TER["TerrainChunkManager, TerrainComponent & TerrainFireGrid"]
    end

    subgraph AudioData["Audio & Data (Engine/Audio, Data)"]
        AUD["AudioManager (48-Voice SDL3 Mixer)"]
        MUS["MusicDirector (Phase-Locked Stems)"]
        DAT["GameplayData / DataRegistry (JSON)"]
        SAV["SaveManager (Atomic .bak Profiles)"]
    end

    subgraph RenderUI["Rendering & UI (Engine/Renderer, UI)"]
        SNR["SceneRenderer (Multi-Pass Pipeline)"]
        SHD["ShadowMap & TorchShadowMap"]
        TRN["TerrainRenderer (8-Layer Splat Array)"]
        R2D["Renderer2D (Standee Batch + Particles)"]
        PST["PostProcessor (HDR GL_RGBA16F + Karis Bloom)"]
        UIC["UICanvas (9-Slice, BMFont, Minimap, RadialWheel)"]
    end

    EDT --> SCM
    RTM --> SCM
    SCR --> INP
    SCR --> PHY
    SCR --> ECS
    SCR --> AUD
    SCR --> DAT

    APP --> WIN
    APP --> CLK
    APP --> RES
    APP --> AUD
    APP --> MUS
    APP --> EDT
    APP --> RTM

    WIN --> INP
    SCM --> ECS
    ECS --> PHY
    ECS --> TER
    ECS --> SNR

    PHY --> JOB
    ECS --> JOB
    R2D --> JOB

    RES --> TRN
    RES --> R2D
    DAT --> SAV

    SNR --> SHD
    SNR --> TRN
    SNR --> R2D
    SNR --> PST
    SNR --> UIC
```

### Core Subsystem Ownership

| Layer | Key Headers | Primary Responsibilities |
| :--- | :--- | :--- |
| **Core** | [Application.h](../Engine/include/Engine/Core/Application.h), [Window.h](../Engine/include/Engine/Core/Window.h), [Time.h](../Engine/include/Engine/Core/Time.h), [Input.h](../Engine/include/Engine/Core/Input/Input.h), [JobSystem.h](../Engine/include/Engine/Core/Jobs/JobSystem.h), [ResourceManager.h](../Engine/include/Engine/Core/Assets/ResourceManager.h) | Main run loop, SDL3 event polling, dual-clock timing (`FixedDeltaTime`, hit-stop), SOCD/gamepad/mouse aim resolution, work-stealing thread pool, async asset decoding & bounded GL upload. |
| **Scene / ECS** | [SceneManager.h](../Engine/include/Engine/Scene/SceneManager.h), [Scene.h](../Engine/include/Engine/Scene/Scene.h), [Transform.h](../Engine/include/Engine/Scene/ECS/Transform.h) | Scene transitions, entity lifecycle queues (`PendingSpawn` / `PendingDestroy`), parent-child transform hierarchy (`UpdateWorldTransforms`), component phase buckets, prefabs & object pools. |
| **Physics 2.5D** | [PhysicsWorld2D.h](../Engine/include/Engine/Physics/PhysicsWorld2D.h) | Top-down Box2D v3 simulation mapped to the `(X, Z)` ground plane (`b2World_Step` via `JobSystem` with worker slots `<= 63`), analytical vertical `Y` integration, spatial overlap/arc/ray queries. |
| **Terrain** | [TerrainChunkManager.h](../Engine/include/Engine/Terrain/Streaming/TerrainChunkManager.h) | Procedural Perlin biome chunk streaming, surface friction/damping lookup (`SampleSurfaceAtXZ`), and `TerrainFireGrid` tar/firewall cellular automaton. |
| **Renderer** | [SceneRenderer.h](../Engine/include/Engine/Renderer/SceneRenderer.h), [Renderer.h](../Engine/include/Engine/Renderer/RHI/Renderer.h), [ShadowMap.h](../Engine/include/Engine/Renderer/Shadows/ShadowMap.h), [TorchShadowMap.h](../Engine/include/Engine/Renderer/Shadows/TorchShadowMap.h), [TerrainRenderer.h](../Engine/include/Engine/Renderer/Terrain/TerrainRenderer.h), [Renderer2D.h](../Engine/include/Engine/Renderer/Renderer2D.h), [PostProcessor.h](../Engine/include/Engine/Renderer/PostProcessor.h) | OpenGL 4.1 Core render graph: `2048×2048` directional PCF sun shadows, 360° torch radial shadows, 8-layer height-blended `Texture2DArray` terrain splatmap, depth-sorted paper-cutout standees, particles, and `GL_RGBA16F` bloom/tonemap composite. |
| **Audio** | [AudioManager.h](../Engine/include/Engine/Audio/AudioManager.h), [MusicDirector.h](../Engine/include/Engine/Audio/MusicDirector.h) | Background Vorbis streaming decode, 48-voice spatialized `XZ` playback over SDL3, and phase-locked 3-stem adaptive music crossfading. |
| **UI & Data** | [UICanvas.h](../Engine/include/Engine/UI/Widgets/UICanvas.h), [DataRegistry.h](../Engine/include/Engine/Data/DataRegistry.h), [SaveManager.h](../Engine/include/Engine/Data/SaveManager.h) | DPI-scaled anchored UI (`UIPanel`, `UILabel`, `UIButton`, `UIRadialWheel`, `UIMinimap`), JSON data tables (`Sandbox/assets/data/*.json`), and atomic `.bak` save/settings persistence. |
| **Sandbox / Editor** | [EditorLayer.h](../Sandbox/src/Editor/EditorLayer.h), [RuntimeLayer.h](../Sandbox/src/Runtime/RuntimeLayer.h) | Dockable ImGui authoring environment (`ENGINE_BUILD_EDITOR=ON`) or direct fullscreen runtime client (`ENGINE_BUILD_EDITOR=OFF`). |

---

## 3. The *"Life of a Frame"* Execution Sequence

Each iteration of `Application::Run()` ([Application.cpp#L120-L196](../Engine/src/Core/Application.cpp#L120-L196)) executes deterministically on the main thread (with `JobSystem` worker fan-outs synchronized before each stage finishes):

```mermaid
sequenceDiagram
    autonumber
    participant App as Application::Run
    participant Win as Window & Input
    participant Res as ResourceManager & Audio
    participant Scn as SceneManager & Scene
    participant Phy as PhysicsWorld2D (Box2D)
    participant Job as JobSystem Workers
    participant Rnd as SceneRenderer & GL 4.1

    App->>Win: Window::PollEvents() (Input::BeginFrame -> SDL Events -> Input::Update)
    alt Window Minimized or Zero Size
        App->>App: SDL_Delay(16) and skip frame
    end

    App->>Win: Time::Update() (Scaled & Unscaled dt, HitStop decay)
    App->>Res: ResourceManager::ProcessPendingUploads(4)
    App->>Res: AudioManager::Update() & MusicDirector::Update(unscaledDt)

    App->>Scn: Layer::OnUpdate(dt) -> SceneManager::UpdateRuntime(dt)
    Scn->>Scn: UpdateTransition(unscaledDt)

    rect rgb(35, 45, 65)
        Note over Scn,Phy: Fixed-Step Physics Loop (max 6 steps * fixedDt)
        Scn->>Phy: PhysicsWorld2D::UpdateRuntime(dt)
        Phy->>Phy: Flush m_PendingPhysicsSync (RegisterRuntimeBody)
        loop while m_PhysicsAccumulator >= fixedDt
            Phy->>Scn: Transform::SnapshotPrevious()
            Phy->>Scn: GameObject::FixedUpdate(fixedDt)
            Phy->>Job: b2World_Step(worldId, fixedDt, 4)
            Job-->>Phy: Worker step completion
            Phy->>Phy: SyncMovedBodyTransform() (b2World_GetBodyEvents)
            Phy->>Scn: ProcessPhysicsEvents() (Contact / Sensor / Hit)
            Phy->>Phy: IntegrateVerticalElevation(fixedDt)
        end
        Phy->>Phy: m_PhysicsAlpha = accumulator / fixedDt
    end

    rect rgb(40, 55, 45)
        Note over Scn,Job: Variable-Rate Scene Update & Deferred Lifecycle
        Scn->>Scn: Scene::Update(dt) [ScopedIterationGuard]
        Scn->>Scn: FlushPendingComponentStarts()
        Scn->>Scn: Start() & serial Component::Update(dt)
        opt Parallelizable batches >= 128
            Scn->>Scn: UpdateWorldTransforms() (flush dirty matrices)
            Scn->>Job: ParallelForBatched (SquashStretch, ParticleSystem, Animator)
            Job-->>Scn: Parallel updates complete
        end
        Scn->>Scn: Component::LateUpdate(dt)
        Scn->>Scn: ~ScopedIterationGuard() -> FlushEntityLifecycleQueues()
        Scn->>Scn: RebuildLightSnapshot(), DecalManager, FiniteFireGrid::Update(dt)
    end

    rect rgb(60, 40, 45)
        Note over App,Rnd: Multi-Pass Render Graph (SceneRenderer::Render)
        App->>Rnd: SceneRenderer::Render(scene, overrideCamera)
        Rnd->>Scn: GatherRenderContext() -> UpdateWorldTransforms() & Camera Sync (alpha)
        Rnd->>Rnd: RenderPassShadowMap() [2048x2048 Sun Shadow]
        Rnd->>Rnd: RenderPassTorchShadowMap() [360 deg Torch Shadow]
        Rnd->>Rnd: PostProcessor::BeginHDRScene() [GL_RGBA16F]
        Rnd->>Rnd: Renderer::UploadPointLights() & UploadSceneUBO() (Lights + Wind)
        Rnd->>Rnd: RenderPassGroundPlane() [8-Layer Terrain Splatmap + Ground Decals]
        Rnd->>Rnd: RenderPassCutoutStandees() [Frustum Cull + Schwartzian Sort]
        Rnd->>Rnd: RenderPassParticles() [Flipbook & Oriented Particles]
        Rnd->>Rnd: PostProcessor::EndHDRAndComposite() [5-Mip Bloom + Tonemap]
        opt ShowDebugGizmos
            Rnd->>Rnd: RenderPassDebugGizmos()
        end
        Rnd->>Rnd: RenderPassScreenUI() [UICanvas] & Transition Fade
    end

    opt ENGINE_BUILD_EDITOR=ON
        App->>App: ImGuiLayer Begin -> Render Dockspace Panels -> End
    end
    App->>Win: Window::SwapBuffers() & FrameProfiler::EndFrame()
```

### Chronological Stage Breakdown

1. **Event Polling & Minimized Guard ([Window.h](../Engine/include/Engine/Core/Window.h), [Input.cpp](../Engine/src/Core/Input/Input.cpp))**
   - `Input::BeginFrame()` snapshots previous-frame keys, mouse buttons, trigger latches, and clears frame-scoped mouse consumption flags.
   - `m_Window->PollEvents()` pumps SDL3 keyboard/mouse/gamepad/window events into `Input::On*Event()` and updates `Window::IsMinimized()`.
   - If minimized or framebuffer dimensions are `<= 0`, the loop yields (`SDL_Delay(16)`) and skips simulation and OpenGL rendering.
2. **Clock, Async Uploads & Audio ([Application.cpp#L139-L142](../Engine/src/Core/Application.cpp#L139-L142))**
   - `Time::Update()` advances scaled and unscaled delta times and decays hit-stop freeze timers.
   - `ResourceManager::ProcessPendingUploads(4)` finalizes up to 4 worker-decoded textures per frame on the main OpenGL context and retires expired GPU handles.
   - `AudioManager::Update()` and `MusicDirector::Update(unscaledDt)` manage 48-voice mixing and phase-locked stem crossfades.
3. **Fixed-Step Physics Loop ([PhysicsWorld2D.cpp#L1151-L1245](../Engine/src/Physics/PhysicsWorld2D.cpp#L1151-L1245))**
   - Registers any deferred runtime bodies in `m_PendingPhysicsSync`.
   - Clamps the accumulator to `6 * fixedDt` (preventing spiral-of-death) and iterates:
     - `Transform::SnapshotPrevious()` stores prior `(X, Y, Z)` positions for render interpolation.
     - `GameObject::FixedUpdate(fixedDt)` runs deterministic gameplay controllers (e.g., `PlayerController`) under `ScopedFixedUpdateIterationGuard`.
     - `b2World_Step(worldId, fixedDt, 4)` steps Box2D v3 across `JobSystem` tasks (capped at `<= 63` worker slots).
     - `SyncMovedBodyTransform()` pulls only moved bodies via `b2World_GetBodyEvents`, then `ProcessPhysicsEvents()` dispatches contacts, sensors, and hit impacts safely after step completion.
     - `IntegrateVerticalElevation(fixedDt)` updates 2.5D vertical jump/bounce arcs (`Y` axis).
   - Computes `m_PhysicsAlpha = accumulator / fixedDt` for smooth camera/transform interpolation.
4. **Variable-Rate Scene Update & Deferred Queues ([Scene.cpp#L959-L1176](../Engine/src/Scene/Scene.cpp#L959-L1176))**
   - Inside `ScopedIterationGuard`, flushes pending `Start()` hooks, runs `Component::Update(dt)` (fanning out `SquashStretchComponent`, `ParticleSystem`, and `Animator` across `JobSystem::ParallelForBatched` when counts reach `>= 128` after flushing `UpdateWorldTransforms()`), then runs `LateUpdate(dt)`.
   - Destroying `ScopedIterationGuard` invokes `FlushEntityLifecycleQueues()`, committing all queued spawns, destroys, and phase updates safely outside iteration.
   - Rebuilds the priority point-light snapshot (`RebuildLightSnapshot()`), decays decals (`DecalManager::Update`), and steps `FiniteFireGrid::Update(dt)`.
5. **Multi-Pass Scene Render Graph ([SceneRenderer.cpp#L1341-L1370](../Engine/src/Renderer/SceneRenderer.cpp#L1341-L1370))**
   - **Context & Transform Sync:** `GatherRenderContext()` executes the dirty-aware single-pass `UpdateWorldTransforms()` and syncs interpolated camera matrices.
   - **Pass 0 — Sun Shadow:** `RenderPassShadowMap()` renders `2048×2048` directional light depth for 9-tap soft PCF terrain/cutout shadows.
   - **Pass 1 — Torch Shadow:** `RenderPassTorchShadowMap()` captures 360° radial occlusion around the active hero torch light.
   - **Pass 2 — HDR Scene Begin & Global UBOs:** Binds `GL_RGBA16F` FBO via `PostProcessor::BeginHDRScene()`, then uploads lights (`UploadPointLights`) and synchronized wind (`UploadSceneUBO`).
   - **Pass 3 — Ground Plane:** `RenderPassGroundPlane()` renders infinite/finite 8-layer height-blended `Texture2DArray` terrain splatmaps and `FlatGround` decals.
   - **Pass 4 — Sorted Cutout Standees:** `RenderPassCutoutStandees()` applies Gribb-Hartmann frustum culling, `JobSystem` vertex generation, and Schwartzian depth sorting for `ViewPlane` / `CylindricalY` standees.
   - **Pass 5 — Particles:** `RenderPassParticles()` renders animated flipbook flames, sparks, and shockwaves.
   - **Pass 6 — HDR Post-Processing:** `PostProcessor::EndHDRAndComposite()` computes the 5-mip Karis bloom pyramid and applies `StorybookNeutral` or `ACESFilmic` tonemapping + vignette.
   - **Pass 7 — Debug Gizmos & Screen UI:** `RenderPassDebugGizmos()` (when toggled) followed by `RenderPassScreenUI()` (`UICanvas` widgets + scene fade).
6. **Editor Overlay & Present ([Application.cpp#L168-L195](../Engine/src/Core/Application.cpp#L168-L195))**
   - When `ENGINE_BUILD_EDITOR` is enabled, `ImGuiLayer` composites the dockspace panels around the rendered viewport texture, then `m_Window->SwapBuffers()` presents the frame and `FrameProfiler::EndFrame()` records timings.

---

## 4. Build, CMake Options, `vcpkg` & Test Matrix

### 4.1 CMake Options (`CMakeLists.txt`)

| Option | Default | Effect |
| :--- | :---: | :--- |
| `ENGINE_BUILD_EDITOR` | `ON` | Links Dear ImGui (`docking-experimental`), compiles `EditorLayer`, `ImGuiLayer`, and editor panels. When `OFF`, compiles standalone `RuntimeLayer` (`ENGINE_DIST`). |
| `ENGINE_BUILD_TESTS` | `ON` | Finds `GTest` and builds the `EngineTests` target under `Tests/` (`enable_testing()`). |
| `ENGINE_BUILD_BENCHMARKS` | `ON` | Builds micro-benchmarks under `Benchmarks/`. |

Compiler baseline ([CMakeLists.txt#L9-L46](../CMakeLists.txt#L9-L46)): C++20 required, `/utf-8 /permissive- /Zc:__cplusplus /W4 /external:W0` on MSVC, `/Z7` embedded debug info with shared `Engine` PCH (`REUSE_FROM`), and `/arch:AVX2` + IPO/LTO enabled in `Release`.

### 4.2 `vcpkg` Manifest Dependencies ([vcpkg.json](../vcpkg.json))

| Package | Usage | Notes |
| :--- | :--- | :--- |
| `sdl3` | Windowing, input events, gamepads, shared audio device | Core runtime & events |
| `glad` | OpenGL 4.1 Core function loader | Graphics RHI |
| `glm` | Vectors, matrices, quaternions (`GLM_FORCE_INTRINSICS`) | Camera, transforms, math |
| `box2d` | Box2D v3 2D rigid bodies, joints, spatial queries | Mapped to 3D `(X, Z)` ground plane |
| `stb` | `stb_image` image decode + `stb_vorbis` `.ogg` audio | Used on worker threads |
| `nlohmann-json` | Scene/prefab, bindings, save profiles & data tables | `Sandbox/assets/data/*.json` |
| `spdlog` | Fast structured engine/gameplay logging | `ENGINE_CORE_*` / `ENGINE_*` macros |
| `imgui` | Docking UI (`docking-experimental`, `sdl3-binding`, `opengl3-binding`) | Linked when `ENGINE_BUILD_EDITOR=ON` |
| `gtest` | Unit & integration tests (`EngineTests`) | Linked when `ENGINE_BUILD_TESTS=ON` |

### 4.3 Build Presets & Commands ([CMakePresets.json](../CMakePresets.json))

```powershell
# 1. Editor Build (ENGINE_BUILD_EDITOR=ON, ENGINE_BUILD_TESTS=ON) -> build/
cmake --preset editor
cmake --build --preset editor-debug
cmake --build build --config Release --target EngineSandbox EngineTests

# 2. Standalone Distribution Build (ENGINE_BUILD_EDITOR=OFF, ENGINE_BUILD_TESTS=ON) -> build-dist/
cmake --preset dist
cmake --build --preset dist-release

# 3. Manual Configure Example (Custom Flags)
cmake -B build -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
      -DENGINE_BUILD_EDITOR=OFF -DENGINE_BUILD_TESTS=ON
```

### 4.4 Running Automated Tests (`EngineTests` / `ctest`)

Tests live under `Tests/src/` (`AI`, `Animation`, `Audio`, `Core`, `Data`, `ImGui`, `Math`, `Particles`, `Physics`, `Renderer`, `Sandbox`, `Scene`, `Terrain`, `UI`, `Utils`).

```powershell
# Full CTest suite (Debug or Release)
ctest --test-dir build -C Release --output-on-failure

# Run filtered GTest suites directly
.\build\Tests\Release\EngineTests.exe --gtest_filter="InputTest.*:*PlayerController*"
.\build\Tests\Release\EngineTests.exe --gtest_filter="Scene*:*Transform*:*Prefab*"
.\build\Tests\Release\EngineTests.exe --gtest_filter="*Physics*:*Terrain*"
.\build\Tests\Release\EngineTests.exe --gtest_filter="*Renderer*:*Shader*:*Shadow*:*UI*"
.\build\Tests\Release\EngineTests.exe --gtest_filter="*Audio*:*MusicDirector*"
```
