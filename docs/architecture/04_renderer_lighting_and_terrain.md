# 2.5D Cutout Renderer, Torch Shadows, Shaders & Infinite Terrain/Fire Manual (`DOC-05`)

> **Scope:** Paper-cutout standee batching, directional & 360° torch shadow mapping, CPU illumination queries, combat shaders, HDR bloom/tonemapping, infinite biome terrain, and 10 Hz systemic fire propagation.  
> **Key Headers:** [SceneRenderer.h](../../Engine/include/Engine/Renderer/SceneRenderer.h) · [Renderer2D.h](../../Engine/include/Engine/Renderer/Renderer2D.h) · [StandeeCommand.h](../../Engine/include/Engine/Renderer/StandeeCommand.h) · [SceneLighting.h](../../Engine/include/Engine/Renderer/SceneLighting.h) · [ShadowMap.h](../../Engine/include/Engine/Renderer/Shadows/ShadowMap.h) · [TorchShadowMap.h](../../Engine/include/Engine/Renderer/Shadows/TorchShadowMap.h) · [LightQuerySystem.h](../../Engine/include/Engine/Scene/LightQuerySystem.h) · [PostProcessor.h](../../Engine/include/Engine/Renderer/PostProcessor.h) · [TerrainRenderer.h](../../Engine/include/Engine/Renderer/Terrain/TerrainRenderer.h) · [TerrainChunkManager.h](../../Engine/include/Engine/Terrain/Streaming/TerrainChunkManager.h) · [WorldBiomeGenerator.h](../../Engine/include/Engine/Terrain/Streaming/WorldBiomeGenerator.h) · [TerrainFireGrid.h](../../Engine/include/Engine/Terrain/TerrainFireGrid.h)  
> **Shaders:** [Batch2D.glsl](../../Sandbox/assets/shaders/Batch2D.glsl) · [Batch2D_Cutout.glsl](../../Sandbox/assets/shaders/Batch2D_Cutout.glsl) · [TerrainSplatmap.glsl](../../Sandbox/assets/shaders/TerrainSplatmap.glsl) · [PostProcess_Composite.glsl](../../Sandbox/assets/shaders/PostProcess_Composite.glsl)  
> **Verification Suites:** [ParallelRenderTests.cpp](../../Tests/src/Renderer/ParallelRenderTests.cpp) · [LightingTests.cpp](../../Tests/src/Renderer/LightingTests.cpp) · [CutoutShaderFXTests.cpp](../../Tests/src/Renderer/CutoutShaderFXTests.cpp) · [PostProcessTests.cpp](../../Tests/src/Renderer/PostProcessTests.cpp) · [TerrainChunkStreamingTests.cpp](../../Tests/src/Terrain/TerrainChunkStreamingTests.cpp) · [TerrainFireGridTests.cpp](../../Tests/src/Terrain/TerrainFireGridTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. 2.5D Paper-Cutout Standee Renderer

`SceneRenderer` ([SceneRenderer.h](../../Engine/include/Engine/Renderer/SceneRenderer.h)) and `Renderer2D` ([Renderer2D.h](../../Engine/include/Engine/Renderer/Renderer2D.h)) render 2D illustrated sprites as 3D paper standees with hardware depth testing:

- **Billboard Modes (`BillboardMode`):**
  - `ViewPlane` — aligns quads parallel to the camera view plane (characters, props, grass).
  - `CylindricalY` — rotates around world $+Y$ toward the camera while staying upright.
  - `FlatGround` — lays quads flat on the $(X, Z)$ ground plane (rugs, decals, floor markers).
- **Bottom-Center Ground Pivot:** Every upright standee anchors `UV.y = 0.0` (`0.5, 0.0`) directly on `Transform::position` ($Y = 0$). `CutoutProcessor` bottom-flushes sprites and applies 4-pass 8-connected RGB alpha bleed to prevent mipmap halos ([DIORAMA_ART_WORKFLOW.md](../DIORAMA_ART_WORKFLOW.md)).
- **Culling, Sorting & Parallel Vertex Generation:**
  1. `Gribb-Hartmann` frustum plane extraction culls off-screen standees (`StandeeCommand.h`).
  2. `RenderPassCutoutStandees()` (and `RenderPassShadowMap()`) sorts indirectly using a **Schwartzian transform** (cache-friendly `(sortKey, index)` pairs) rather than swapping full `StandeeCommand` structs.
  3. `JobSystem::ParallelFor` generates vertex attributes across worker threads before uploading into ring-buffered VBOs on the main thread.

---

## 2. Lighting Architecture (`LGT-01` – `LGT-03`)

```mermaid
flowchart LR
    Scene["Scene::RebuildLightSnapshot()"] -->|"Top 32 by LightPriority"| UBO["PointLightUBOBlock (binding=0) & SceneUBOBlock (binding=1)"]
    Scene -->|"Sun Matrix (2048x2048)"| Sun["ShadowMap (9-tap PCF)"]
    Scene -->|"4x 90 deg Matrices (512x512 each)"| Torch["TorchShadowMap Atlas (2048x512)"]
    Scene -->|"PackedPointLight[]"| LQS["CPU LightQuerySystem (SafeLifeline, SearingRim, Occlusion)"]
```

### 2.1 GPU UBO Layouts ([SceneLighting.h](../../Engine/include/Engine/Renderer/SceneLighting.h))
- **`PointLightUBOBlock` (`binding = 0`):** Holds up to `MaxPointLights = 32` priority-sorted `PointLightUniform` entries (48-byte `std140` stride: `PositionAndRadius`, `ColorAndIntensity`, `Params`).
- **`SceneUBOBlock` (`binding = 1`):** 448-byte `std140` block containing `LightSpaceMatrix`, 4 `TorchLightMatrices`, directional sun parameters, ambient fill, shadow bias/softness, and synchronized wind parameters (`WindParamsA` / `WindParamsB`).

### 2.2 `ShadowMap` & 360° `TorchShadowMap` ([TorchShadowMap.h](../../Engine/include/Engine/Renderer/Shadows/TorchShadowMap.h))
- **Directional `ShadowMap`:** `2048×2048` 24-bit depth map with texel-snapped light-space projection and 9-tap PCF soft filtering.
- **360° Radial `TorchShadowMap`:** Uses a **4-quadrant 90° horizontal depth atlas** (`North`, `East`, `South`, `West`, `512×512` each → `2048×512`, `NearPlane = 0.45f`, `MaxShadowRadius = 18.0f`). Standees billboard radially toward the torch via `ComputeRadialBillboardRightXZ()` during the torch shadow pass so cutout silhouettes cast accurate 360° shadows behind trees and barricades.

### 2.3 CPU `LightQuerySystem` ([LightQuerySystem.h](../../Engine/include/Engine/Scene/LightQuerySystem.h))
- `EvaluateIlluminationAtXZ(scene, worldXZ)` and `EvaluateIlluminationDetailedXZ(scene, worldXZ, options)` scan `Scene::m_PointLightEntities` ($O(N_{\text{lights}})$) and return `IlluminationSample`:
  - `SafeIntensity` (`SafeLifeline` lights), `HazardIntensity` (`DeceptiveHazard`), `NeutralIntensity` (`NeutralShrine`), `PrimaryTorchNormalizedDist`, and `DominantSafeSource`.
  - `IsInSafeLight(threshold = 0.05f)` and `IsInSearingRim(innerRatio = 0.82f)` drive player Dread damage and enemy radiant burn.
  - Setting `IlluminationQueryOptions::CheckLineOfLight = true` casts `PhysicsQueries::RaycastClosestXZ` against `PhysicsLayer::Environment` for shadow-aware AI/gameplay checks.

---

## 3. Combat Shaders (`RND-01`) & HDR `PostProcessor`

### 3.1 Cutout Combat Effects ([Batch2D_Cutout.glsl](../../Sandbox/assets/shaders/Batch2D_Cutout.glsl))
- **Alpha Cutoff:** Discards fragments below `AlphaCutoff` (`0.18`).
- **Hit-Stun Flash:** Supports solid white damage flashes and spectral blue Chronos Stasis tinting (`FlashMode`).
- **Ash Ember Dissolve:** Procedural noise dissolve threshold with glowing ember rim for defeated monsters.
- **Occluded Silhouette & Wind Sway:** Bottom-anchored (`UV.y`) vertex displacement driven by `SceneUBOBlock` wind waves + interactive player proximity rustle (`WindComponent`).

### 3.2 HDR `PostProcessor` ([PostProcessor.h](../../Engine/include/Engine/Renderer/PostProcessor.h))
1. **`BeginHDRScene()`:** Renders ground plane, cutout standees, and particles into a `GL_RGBA16F` floating-point FBO.
2. **5-Mip Karis Bloom:** [PostProcess_BloomDownsample.glsl](../../Sandbox/assets/shaders/PostProcess_BloomDownsample.glsl) performs energy-conserving Karis averaging on mip 0; [PostProcess_BloomUpsample.glsl](../../Sandbox/assets/shaders/PostProcess_BloomUpsample.glsl) blends with a 3×3 tent filter.
3. **Tonemap & Grade ([PostProcess_Composite.glsl](../../Sandbox/assets/shaders/PostProcess_Composite.glsl)):** Composites HDR + Bloom using `StorybookNeutral` or `ACESFilmic` tonemapping, split-toning shadows/highlights, and a subtle diorama vignette using a bufferless fullscreen triangle.

---

## 4. Infinite Terrain (`TER-01` – `TER-03`) & 10 Hz `TerrainFireGrid` (`TER-04`)

### 4.1 Procedural Chunk Streaming & Biomes
- `TerrainChunkManager` ([TerrainChunkManager.h](../../Engine/include/Engine/Terrain/Streaming/TerrainChunkManager.h)) streams chunks around the camera (`TerrainChunk.h`).
- `WorldBiomeGenerator` ([WorldBiomeGenerator.h](../../Engine/include/Engine/Terrain/Streaming/WorldBiomeGenerator.h)) evaluates seeded Perlin noise to blend biomes (`DarkForest`, `TarBogs`, `ChalkHighlands`, `SanctuaryCobble`) and runs cross-chunk deterministic Poisson scatter (`ProceduralPropFactory`) for trees, shrines, and props.
- `Scene::SampleSurfaceAtXZ(x, z)` returns `SurfaceSample` (`MaxSpeedMultiplier`, `LinearDamping`, `Flammability`).

### 4.2 8-Layer `Texture2DArray` Splatmap ([TerrainRenderer.h](../../Engine/include/Engine/Renderer/Terrain/TerrainRenderer.h), [TerrainSplatmap.glsl](../../Sandbox/assets/shaders/TerrainSplatmap.glsl))
- Packs up to **8** albedo + normal/gloss layers into `Texture2DArray` slices (`1024×1024×8`), caching layer-set hashes (`OPT-01`) and updating scalar glossiness via `uniform float u_LayerGlossiness[8]` without re-uploading texture arrays.
- Uses `textureGrad` height-modulated blending across channels (`Layer 2` = `TarBogs`, `Layer 4` = `SanctuaryCobble`, etc.) and evaluates both directional sun and 360° torch shadows.

### 4.3 10 Hz `TerrainFireGrid` Cellular Automaton ([TerrainFireGrid.h](../../Engine/include/Engine/Terrain/TerrainFireGrid.h))
- Ticks at **`10 Hz`** (`TickInterval = 0.10s`, capped at `MaxTicksPerFrame = 5`) over a **`0.5m` world cell grid**:
  - Ignites cells where `Flammability >= MinFlammability` (`0.35f`).
  - After `SpreadDelay = 0.18s`, attempts ignition on 8 neighbors (allowing spreading across Tar Bogs and via burning bowled enemies).
  - Burns for `MaxBurnDuration = 4.5s`, then paints Scorched Ash onto the terrain splatmap.
  - Groups `4×4` simulation cells (`2.0m × 2.0m` `VisualSuperCellSize`) into pooled firewall entities (`EntityPoolManager`).
