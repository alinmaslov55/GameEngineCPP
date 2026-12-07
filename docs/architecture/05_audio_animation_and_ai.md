# Polyphonic Audio Mixer, Adaptive Stems, AI Context Steering, FSM & Ballistics (`DOC-06`)

> **Scope:** SDL3 polyphonic mixing, 3D `XZ` spatial audio, phase-locked Vorbis music stems, directional `Animator` state machines & events, 12-slot AI context steering, reentrant `StateMachine<TContext>`, and ballistic hop solving.  
> **Key Headers:** [AudioClip.h](../../Engine/include/Engine/Audio/AudioClip.h) · [AudioManager.h](../../Engine/include/Engine/Audio/AudioManager.h) · [AudioSource.h](../../Engine/include/Engine/Audio/AudioSource.h) · [AudioStreamTrack.h](../../Engine/include/Engine/Audio/AudioStreamTrack.h) · [MusicDirector.h](../../Engine/include/Engine/Audio/MusicDirector.h) · [AnimationClip.h](../../Engine/include/Engine/Animation/AnimationClip.h) · [Animator.h](../../Engine/include/Engine/Animation/Animator.h) · [SteeringSystem.h](../../Engine/include/Engine/AI/SteeringSystem.h) · [StateMachine.h](../../Engine/include/Engine/AI/StateMachine.h) · [Ballistics.h](../../Engine/include/Engine/AI/Ballistics.h)  
> **Verification Suites:** [AudioTests.cpp](../../Tests/src/Audio/AudioTests.cpp) · [AnimatorStateMachineTests.cpp](../../Tests/src/Animation/AnimatorStateMachineTests.cpp) · [AnimationEventTests.cpp](../../Tests/src/Animation/AnimationEventTests.cpp) · [SteeringSystemTests.cpp](../../Tests/src/AI/SteeringSystemTests.cpp) · [StateMachineTests.cpp](../../Tests/src/AI/StateMachineTests.cpp) · [BallisticsTests.cpp](../../Tests/src/AI/BallisticsTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. Polyphonic Audio Mixer & Adaptive Stems (`AUD-01` – `AUD-03`)

### 1.1 `AudioClip` & 48-Voice `AudioManager` ([AudioManager.h](../../Engine/include/Engine/Audio/AudioManager.h))
- **Decoders ([AudioClip.h](../../Engine/include/Engine/Audio/AudioClip.h)):** Loads `.wav` (PCM normalized to float32) and `.ogg` (`stb_vorbis`).
- **Mixer & Bus Hierarchy:** Manages up to **`48`** simultaneous voices across 5 buses (`AudioBus::Master`, `Music`, `SFX`, `Ambience`, `UI`), supporting `SetBusVolume`, `PauseBus`, `ResumeBus`, and `StopBus` without freezing the shared SDL3 playback device.
- **Priority Voice Stealing & Pitch Variance:** `SoundPlayParams` specifies `Priority` (`SFX = 128`, `UI = 255`), `PitchMin`–`PitchMax` (`0.94–1.06` via `SDL_SetAudioStreamFrequencyRatio`), `Loop`, and `PlayRandomVariation()` for non-repetitive foley.

### 1.2 3D `XZ` Spatial Attenuation & Constant-Power Panning (`SpatialAudio`)
For `SpatializedXZ = true`, `AudioManager::Update(listenerWorldPos, listenerRightXZ)` computes:

$$\text{atten} = \left(\text{clamp}\!\left(1 - \frac{d_{XZ} - d_{\min}}{d_{\max} - d_{\min}},\, 0,\, 1\right)\right)^2$$

$$\text{pan} = \text{clamp}\!\left(\frac{\mathbf{v}_{\text{toSource},XZ} \cdot \mathbf{r}_{\text{listener},XZ}}{10.0},\, -0.85,\, +0.85\right), \quad (L, R) = \left(\cos\!\left(\frac{(\text{pan}+1)\pi}{4}\right),\, \sin\!\left(\frac{(\text{pan}+1)\pi}{4}\right)\right)$$

### 1.3 `MusicDirector` Phase-Locked 3-Stem Crossfader ([MusicDirector.h](../../Engine/include/Engine/Audio/MusicDirector.h))
- Streams **3** sample-aligned `.ogg` stems ([AudioStreamTrack.h](../../Engine/include/Engine/Audio/AudioStreamTrack.h)) decoded on background streaming threads:
  - `Stem 0`: `PitchBlackAmbience`
  - `Stem 1`: `MediumTorchExploration`
  - `Stem 2`: `AshFrenzyCombat`
- `MusicDirector::UpdateCombatState(torchFuel01, nearbyEnemyCount, unscaledDt)` transitions between tiers and slews stem gains smoothly at `kDefaultSlewRate = 0.8f / sec`, while `PlaySingleTrack()` crossfades standalone hub/menu tracks.

---

## 2. Directional `Animator` & `AnimationEvent` Sockets (`ANI-01` – `ANI-02`)

`Animator` ([Animator.h](../../Engine/include/Engine/Animation/Animator.h)) drives frame-based sprite sheets (`AnimationClip.h`) with directional facing, one-shot interrupts, and socket-mirrored frame events:

- **Directional Schemes (`DirectionalScheme`):**
  - `Omni_1Way` — single clip regardless of facing.
  - `Horizontal_2Way` — flips `SpriteRenderer::SetFlipX()` cleanly when crossing horizontal threshold.
  - `Cardinal_4Way` — resolves `Up`, `Down`, `Left`, `Right` clips with **`7°` angular hysteresis** (`SetHysteresisDegrees`) to prevent rapid flicker on 45° diagonals.
- **State vs. Priority One-Shots:** `PlayState(stateName, facingXZ)` loops locomotion (`Idle` / `Walk`) with early-out protection against identical restarts; `PlayOneShot(stateName, facingXZ, fallbackLoopState, priority)` interrupts lower-priority clips and automatically returns to `fallbackLoopState` on completion.
- **Frame-Accurate `AnimationEvent` & Parallelism:** Listeners registered via `AddEventListener()` receive frame-exact triggers (e.g., melee active frames, footstep dust/SFX). `GetEventSocketOffset(ev)` automatically mirrors local `X` offsets when `FlipX` is active. When `>= 128` active `Animator` components exist, `Scene::Update()` advances pure time steps in parallel (`UpdateTimeStepParallel()`) and defers event/clip switches to the main thread.

---

## 3. AI Context Steering, `StateMachine<TContext>` & Ballistics (`AIX-01` – `AIX-02`)

### 3.1 12-Slot Polar Context Steering ([SteeringSystem.h](../../Engine/include/Engine/AI/SteeringSystem.h))

```mermaid
flowchart LR
    Target["Target Seek / Wisp Orbit Ring"] -->|"Interest Map (12 slots, 30 deg)"| Combine["Context = max(0, Interest - Danger)"]
    Whiskers["PhysicsQueries Obstacle Whiskers"] -->|"Danger Map"| Combine
    Fire["TerrainFireGrid Hazards"] -->|"Danger Map"| Combine
    Neighbors["Quadratic Neighbor Separation"] -->|"Danger Map"| Combine
    Combine -->|"Weighted Best Direction"| Vel["Output Velocity XZ"]
```

`SteeringSystem::ComputeContextSteeringXZ()` evaluates `SlotCount = 12` unit directions (`30°` increments on `XZ`) using `SteeringParams`:
- **Seek & Wisp Orbit:** Approaches `targetXZ` with `ArrivalRadius`, or orbits at `TargetOrbitRadius > 0` (e.g. `OrbitClockwise` Wisps circling outside the hero's Torch Searing Rim).
- **Danger Avoidance:** Casts obstacle whiskers (`ObstacleWhiskerLength`, `AvoidanceWeight`), avoids active `TerrainFireGrid` cells (`FireAvoidanceWeight`), and applies quadratic neighbor separation (`SeparationRadius`, `SeparationWeight`).

### 3.2 Reentrancy-Safe `StateMachine<TContext>` ([StateMachine.h](../../Engine/include/Engine/AI/StateMachine.h))
- Supports per-instance `StateMap` or shared flyweight state tables (`m_SharedStates`), each defining `OnEnter`, `OnUpdate(ctx, dt)`, and `OnExit`.
- Transitions requested inside `OnEnter` / `OnUpdate` / `OnExit` queue safely into `m_PendingTransitions` (`m_IsTransitioning` guard) and drain deterministically without iterator invalidation or stack overflow.

### 3.3 Closed-Form Jiangshi Intercept Hop (`Ballistics::SolveInterceptHopArc`)
`Ballistics::SolveInterceptHopArc(jumperXZ, targetXZ, targetVelXZ, maxHopRange, flightDuration, gravityY, leadFactor)` ([Ballistics.h](../../Engine/include/Engine/AI/Ballistics.h)) computes a 2.5D leaping intercept over flight duration $T$:

$$\mathbf{p}_{\text{lead}} = \mathbf{p}_{\text{target}} + \mathbf{v}_{\text{target}} \cdot T \cdot \text{leadFactor}, \qquad \Delta\mathbf{p}_{XZ} = \text{clampLength}(\mathbf{p}_{\text{lead}} - \mathbf{p}_{\text{jumper}},\, R_{\max})$$

$$\mathbf{v}_{XZ} = \frac{\Delta\mathbf{p}_{XZ}}{T}, \qquad v_{Y,0} = -\frac{1}{2} g_Y T \quad (g_Y < 0), \qquad h_{\text{peak}} = \frac{v_{Y,0}^2}{2 |g_Y|}$$
