# Character Movement & Multi-Scheme Control Features — *Umbral Physics Brawler*

> **Scope:** Locomotion feel, aiming, combat/UI input coupling, and input ergonomics across **Mouse + Keyboard**, **Keyboard-Only**, and **Controller (Gamepad)**.  
> **Baseline:** Current `GAM-01` / `INP-01` / `INP-02` implementation in `Engine/src/Core/Input/` and `Sandbox/src/Scripts/Player/`.  
> **Status Legend:** `TODO` | `IN PROGRESS` | `DONE`

---

## 1. Current Architecture Baseline

1. **Raw Input & Move Vector (`Engine/src/Core/Input/Input.cpp`)**
   - `Input::GetMoveVector(0.20f)` combines hardcoded `W/A/S/D` (additive cancellation) and Left Stick (`ApplyRadialDeadzone(..., 0.20f)`), returning whichever vector has the larger squared length.
   - `InputDeviceMode` only supports two states: `KeyboardMouse` and `Gamepad`. Any key press, mouse click, or mouse delta `> 2.0 px` activates `KeyboardMouse`; any gamepad button or axis `> 0.25` activates `Gamepad`.
2. **Camera-Relative Locomotion & Physics (`Sandbox/src/Scripts/Player/PlayerController.cpp`)**
   - `GetMovementInput()` projects the 2D move vector onto the active camera's horizontal `rightXZ` / `forwardXZ` basis and preserves analog magnitude (`min(1.0f, length(moveInput))`).
   - `FixedUpdate()` samples terrain surface `MaxSpeedMultiplier` / `LinearDamping`, multiplies by `PlayerStatsComponent::GetEffectiveMoveSpeedMultiplier()`, and accelerates Box2D velocity toward `targetVel` with a uniform cap (`28.0 m/s²` moving, `35.0 m/s²` braking).
   - `TriggerDodgeRoll()` locks velocity to a constant `m_DodgeDirXZ * dodgeSpeed` (`11.5 m/s`) for `0.22s` (`0.65s` cooldown, `4.2 m/s` hop, full i-frames) with no input buffer or ease-out curve.
3. **Aim Resolution, Combat & UI Coupling**
   - `Input::ResolveAimDirectionXZ()` raycasts the mouse onto the ground plane in `KeyboardMouse` mode, or resolves `Right Stick -> Left Stick -> m_LastFacingXZ` in `Gamepad` mode.
   - `m_AimDirectionXZ` drives `SpriteRenderer::FlipX`, `TorchSocket` / `WeaponSocket`, melee cleave arcs (`WeaponController`), structure placement (`StructurePlacerComponent`), and full-magnitude camera look-ahead (`CameraComponent`).

---

## 2. Feature Matrix (`MOV-01` – `MOV-15`)

| ID | Feature Name | Control Scheme | Priority | Status | Primary Files |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **`MOV-01`** | **Counter-Steering Acceleration & SOCD (Last-Key-Wins)** | All | **P0** | `DONE` | `Input.cpp`, `PlayerController.cpp` |
| **`MOV-02`** | **Dodge Input Buffering, Velocity Curve & Wall-Slide** | All | **P0** | `DONE` | `PlayerController.h/.cpp`, `WeaponController.cpp` |
| **`MOV-03`** | **Attack–Movement Coupling & Facing Lock Windows** | All | **P1** | `DONE` | `WeaponController.h/.cpp`, `PlayerController.cpp` |
| **`MOV-04`** | **Input Binding Hygiene, Action Isolation & Radial Wheel Gate** | All | **P0** | `DONE` | `InputActionMap.cpp`, `UIRadialWheelComponent.cpp`, `StructurePlacerComponent.cpp`, `TorchComponent.cpp`, `SanctuaryStationComponent.cpp` |
| **`MOV-05`** | **Cursor Foot-Deadzone & Anti-Spin Aim Hysteresis** | Mouse + KB | **P0** | `TODO` | `Input.cpp`, `PlayerController.cpp` |
| **`MOV-06`** | **Distance-Weighted Cursor Camera Look-Ahead** | Mouse + KB | **P1** | `TODO` | `PlayerController.cpp`, `CameraComponent.cpp` |
| **`MOV-07`** | **UI / Radial Wheel Pointer Input Consumption** | Mouse + KB | **P0** | `TODO` | `Input.h/.cpp`, `UIRadialWheelComponent.cpp`, `WeaponController.cpp` |
| **`MOV-08`** | **`KeyboardOnly` Device Mode & Mouse-Idle Aim Fallback** | Keyboard-Only | **P0** | `TODO` | `Input.h/.cpp`, `PlayerController.cpp` |
| **`MOV-09`** | **Rebindable Movement, Arrow-Key / Twin-Stick Keyboard Layouts** | Keyboard-Only | **P0** | `TODO` | `Input.h/.cpp`, `InputActionMap.cpp`, `RuneCasterComponent.cpp`, `TorchComponent.cpp`, `SanctuaryStationComponent.cpp` |
| **`MOV-10`** | **8-Way Aim Smoothing, Strafe-Lock & Forward Cone Aim-Assist** | Keyboard-Only | **P1** | `TODO` | `PlayerController.cpp`, `WeaponController.cpp`, `UIRadialWheelComponent.cpp` |
| **`MOV-11`** | **Right-Stick Sticky Aim Hold (Anti-Snap-Back Kiting)** | Controller | **P0** | `TODO` | `Input.h/.cpp`, `PlayerController.cpp` |
| **`MOV-12`** | **Twin-Stick Trigger/Bumper Combat Layout (`RT` / `RB`)** | Controller | **P0** | `TODO` | `InputActionMap.cpp`, `WeaponController.cpp`, `PlayerController.cpp` |
| **`MOV-13`** | **Outer Deadzone, Non-Linear Stick Curve & Radial Wheel Stick Fix** | Controller | **P1** | `TODO` | `Input.cpp`, `UIRadialWheelComponent.cpp` |
| **`MOV-14`** | **Trigger Hysteresis & Rumble-Proof Device Switching** | Controller | **P0** | `TODO` | `Input.cpp` |
| **`MOV-15`** | **Stick-Scaled Look-Ahead, Subtle Target Magnetism & Movement Haptics** | Controller | **P2** | `TODO` | `PlayerController.cpp`, `WeaponController.cpp`, `StructurePlacerComponent.cpp` |

---

## 3. Feature Dependency Graph

```mermaid
flowchart TD
    MOV04["MOV-04: Binding Hygiene & Radial Wheel Gate"]
    MOV01["MOV-01: Counter-Steering & SOCD"]
    MOV02["MOV-02: Dodge Buffer, Curve & Cancel"]
    MOV03["MOV-03: Attack-Movement Coupling"]

    MOV05["MOV-05: Cursor Foot-Deadzone"]
    MOV06["MOV-06: Distance-Weighted Look-Ahead"]
    MOV07["MOV-07: UI Pointer Consumption"]

    MOV08["MOV-08: KeyboardOnly Mode & Idle Fallback"]
    MOV09["MOV-09: Rebindable Move & Dual KB Layouts"]
    MOV10["MOV-10: 8-Way Smoothing, Strafe-Lock & Assist"]

    MOV11["MOV-11: Right-Stick Sticky Aim Hold"]
    MOV12["MOV-12: RT/RB Twin-Stick Layout"]
    MOV13["MOV-13: Outer Deadzone & Stick Curve"]
    MOV14["MOV-14: Trigger Hysteresis & Rumble-Proof Switch"]
    MOV15["MOV-15: Stick Look-Ahead, Magnetism & Haptics"]

    MOV04 --> MOV07
    MOV04 --> MOV09
    MOV04 --> MOV12
    MOV02 --> MOV03
    MOV05 --> MOV06
    MOV08 --> MOV09
    MOV09 --> MOV10
    MOV14 --> MOV11
    MOV14 --> MOV12
    MOV11 --> MOV15
    MOV13 --> MOV15
```

---

## 4. Detailed Feature Specifications

### A. Core Locomotion, Combat Coupling & Input Infrastructure (`MOV-01` – `MOV-04`)

#### `MOV-01` — Counter-Steering Acceleration & SOCD (Last-Key-Wins)
- **Status:** `DONE` | **Priority:** `P0`
- **Problem:**
  - `PlayerController::FixedUpdate()` uses a flat `28.0 m/s²` acceleration cap both when accelerating from rest and when reversing 180°, making sharp direction reversals feel heavier than idle braking (`35.0 m/s²`).
  - `Input::GetMoveVector()` sums opposing keys (`D + A = 0`, `W + S = 0`), causing brief zero-velocity stalls during rapid strafing reversals.
- **Feature Requirements:**
  1. Detect counter-steering in `PlayerController::FixedUpdate()` when `dot(curVel, targetVel) < 0` and apply a higher turn-around acceleration (e.g. `55–65 m/s²`) while preserving knockback impulses above `m_EffectiveMoveSpeed`.
  2. Track per-key press timestamps in `Input` so opposing directional keys resolve via **SOCD Last-Input-Priority** (most recently pressed key wins until released, then falls back to the still-held key).
- **Acceptance Criteria:**
  - Holding `D` then pressing `A` immediately moves left without a dead stop; releasing `A` resumes moving right.
  - Reversing 180° reaches opposite max speed noticeably faster than starting from rest, without erasing knockback impulses.

#### `MOV-02` — Dodge Input Buffering, Velocity Curve & Wall-Slide
- **Status:** `DONE` | **Priority:** `P0`
- **Problem:**
  - Pressing `Dodge` slightly before `m_DodgeCooldownTimer` expires drops the input completely (unlike `WeaponController::m_AttackBuffered`).
  - During dodge, `FixedUpdate()` unconditionally overwrites `rb->SetVelocityXZ(m_DodgeDirXZ * dodgeSpeed)` every tick for `0.22s`, creating an abrupt stop and slamming dead-on into corners instead of sliding.
- **Feature Requirements:**
  1. Add a `~0.12s` dodge input buffer (`m_DodgeBufferTimer`) in `PlayerController` that auto-triggers on the first frame cooldown reaches `0`.
  2. Replace the flat velocity overwrite with a smooth launch-to-ease-out speed curve (e.g. `1.15x` burst tapering to `0.65x` into normal run momentum) and preserve wall-contact sliding instead of re-forcing full velocity into static walls.
  3. Allow `Dodge` to cancel `WeaponController::SwingPhase::Recovery` (and optionally early `Windup`).
- **Acceptance Criteria:**
  - Pressing `Dodge` up to `120 ms` before cooldown expiry reliably executes a dodge immediately upon readiness.
  - Dodging diagonally into a wall slides along the wall tangent instead of pinning in place.
  - Dodging during weapon recovery immediately aborts recovery and launches the roll.

#### `MOV-03` — Attack–Movement Coupling & Facing Lock Windows
- **Status:** `DONE` | **Priority:** `P1`
- **Problem:**
  - `WeaponController` has no movement feel modifiers (no subtle forward lunge step, no speed modulation during heavy windups, and no facing/flip lock during active swing or dodge).
  - Players can trigger attacks mid-dodge or visually flip backward mid-swing if the aim vector crosses behind them.
- **Feature Requirements:**
  1. Expose weapon movement multipliers (e.g. light windup slow `0.65–0.85x` and optional small forward step impulse on `ActiveCleave` driven by weapon archetype config).
  2. Lock `SpriteRenderer::FlipX` and aim commitment during `Dodge` and `ActiveCleave` windows (preventing mid-roll or mid-swing backwards snapping), while still allowing free aim on the next swing.
  3. Prevent initiating a new weapon swing during active `Dodge` i-frames, while buffering an attack pressed late in a roll to fire cleanly on roll exit.
- **Acceptance Criteria:**
  - Heavy weapons (Maul) feel grounded with a subtle forward commitment step; fast weapons (Sickle) preserve high mobility.
  - Sprite `FlipX` never jitters backward mid-dodge or mid-cleave.

#### `MOV-04` — Input Binding Hygiene, Action Isolation & Radial Wheel Gate
- **Status:** `DONE` | **Priority:** `P0`
- **Problem:**
  - `PlayerController::Awake()`, `TorchComponent::Awake()`, and `SanctuaryStationComponent::Awake()` unconditionally call `Input::BindAction(...)`, overwriting defaults from `InputActionMap::RegisterDefaults()` and any user-saved JSON bindings.
  - `StokeTorch` and `Interact` are both bound to `E` and `F` on keyboard, causing accidental torch stoking (burning wood) when interacting with sanctuary stations.
  - `UIRadialWheelComponent::Update()` toggles on `Tab` / `LB` while `StructurePlacerComponent::Update()` uses `DropWheel` (`Tab` / `LB`) as hold-and-release in the same frame, and movement/attacks remain active while the wheel is open.
- **Feature Requirements:**
  1. Add `Input::BindActionIfUnbound()` and centralize default bindings in `InputActionMap::RegisterDefaults()` so saved user configs are never clobbered on scene load.
  2. Split keyboard defaults: `Interact = E`, `StokeTorch = F` (or `R`).
  3. Unify `DropWheel` input ownership in a single component (supporting both hold-to-release and tap-to-toggle cleanly without double-handling) and expose an `Input::IsGameplayInputBlocked()` / modal-UI gate so movement, dodge, and attacks pause while the radial wheel or overlays are open.
- **Acceptance Criteria:**
  - Custom saved bindings persist across scene transitions and restarts.
  - Pressing `E` near a station interacts without stoking the torch.
  - Opening the radial wheel with `Tab` or `LB` never immediately closes on the same frame and never fires attacks behind the wheel.

---

### B. Mouse + Keyboard Features (`MOV-05` – `MOV-07`)

#### `MOV-05` — Cursor Foot-Deadzone & Anti-Spin Aim Hysteresis
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - `Input::ResolveAimDirectionXZ()` only checks `lenSq <= 1e-6f`. When the cursor hovers near the character's feet, tiny camera follow adjustments or character motion cause `m_AimDirectionXZ` to flip 180° rapidly, oscillating `FlipX`, sockets, and look-ahead.
- **Feature Requirements:**
  1. Add a world-space radial deadzone (`~0.35m` around `characterWorldXZ`) in mouse aim resolution: inside the deadzone, retain the previous valid `m_AimDirectionXZ` instead of re-normalizing near-zero deltas.
  2. Add small horizontal hysteresis (`|x| > 0.08f`) for `SpriteRenderer::FlipX` transitions.
- **Acceptance Criteria:**
  - Holding the mouse cursor directly over the player while walking or standing produces zero sprite flipping or socket jitter.

#### `MOV-06` — Distance-Weighted Cursor Camera Look-Ahead
- **Status:** `TODO` | **Priority:** `P1`
- **Problem:**
  - `PlayerController` passes unit-length `m_AimDirectionXZ` to `CameraComponent::SetAimDirectionXZ()`, so the camera shifts by the full `AimLookAheadDistance` even when the cursor is only a few pixels away from the character.
- **Feature Requirements:**
  1. Compute a normalized look-ahead weight `w` from cursor-to-player ground distance (e.g. `0` inside `1.0m`, smoothly ramping via smoothstep to `1.0` at `~6.0–8.0m`).
  2. Pass `m_AimDirectionXZ * w` into `CameraComponent::SetAimDirectionXZ()` (which already accepts vectors with `length <= 1.0f`).
- **Acceptance Criteria:**
  - Close-range kiting around the player keeps the camera calm and centered; moving the cursor toward screen edges smoothly pans ahead in the aim direction.

#### `MOV-07` — UI / Radial Wheel Pointer Input Consumption
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - Clicking `LMB` to confirm a radial wheel wedge (`UIRadialWheelComponent.cpp:192`) or interact with HUD/overlay buttons also fires `WeaponController`'s `"Attack"` (`SDL_BUTTON_LEFT`) in the same frame.
- **Feature Requirements:**
  1. Add frame-scoped pointer consumption flags (`Input::ConsumeMouseButton(int)` / `Input::IsMouseButtonConsumed(int)`) checked by `EvaluateBinding()` or gameplay consumers.
  2. Have `UIRadialWheelComponent` and clickable UI widgets consume `LMB` on press when handled.
- **Acceptance Criteria:**
  - Confirming a deployable with `LMB` on the radial wheel places the structure without triggering a melee swing.

---

### C. Keyboard-Only Features (`MOV-08` – `MOV-10`)

#### `MOV-08` — `KeyboardOnly` Device Mode & Mouse-Idle Aim Fallback
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - `InputDeviceMode` only has `KeyboardMouse` and `Gamepad`. Any keyboard input forces `KeyboardMouse`, causing `ResolveAimDirectionXZ()` to permanently aim toward the stationary parked mouse cursor even if the user never touches the mouse.
- **Feature Requirements:**
  1. Add `InputDeviceMode::KeyboardOnly` to `Input.h`.
  2. Support both an explicit user setting ("Control Scheme: Auto / Mouse+KB / Keyboard-Only / Gamepad") and automatic fallback: in `Auto`, if keyboard movement/actions occur with no mouse movement or clicks for `> 1.25s`, transition aim resolution to `KeyboardOnly` (mouse motion `> 25px` or any mouse click switches back to `KeyboardMouse`).
  3. In `KeyboardOnly`, `ResolveAimDirectionXZ()` ignores the mouse cursor and resolves `DedicatedAimKeys -> m_LastFacingXZ`.
- **Acceptance Criteria:**
  - Playing with keyboard only without touching the mouse aims attacks, runes, torch sockets, structure placement, and look-ahead cleanly along the player's facing/aim keys, regardless of where the cursor sits on screen.

#### `MOV-09` — Rebindable Movement & Dual Keyboard Layouts
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - `WASD` is hardcoded in `Input::GetMoveVector()`; Arrow keys are unused for movement or aiming; `CastRune` (`Q`) conflicts with `W`/`A` movement and has no right-hand alternative.
- **Feature Requirements:**
  1. Bind `MoveUp`, `MoveDown`, `MoveLeft`, `MoveRight` and optional `AimUp`, `AimDown`, `AimLeft`, `AimRight` through `InputActionMap` (persisted in JSON).
  2. Support two ergonomic built-in presets for Keyboard-Only:
     - **Twin-Stick Keyboard:** `WASD` Move + `Arrow Keys` (or `IJKL`) 8-way Aim, `Space`/`LShift` Dodge, `J`/`Enter` Attack, `K`/`Q` CastRune, `E` Interact, `F` StokeTorch.
     - **Classic Single-Vector Keyboard:** `WASD` or `Arrow Keys` Move (aim follows facing) + right-hand action cluster (`J` Attack, `K` CastRune, `L` Interact, `O`/`F` StokeTorch, `Space` Dodge).
  3. Enable `WASD` / Arrow-key wedge highlighting + `Space`/`Enter` confirm inside `UIRadialWheelComponent` (in addition to existing `1–4` hotkeys).
- **Acceptance Criteria:**
  - Full run loop (move, aim, melee, dodge, rune, stoke, interact, drop wheel) is playable comfortably with zero mouse input in either preset.
  - All directional bindings serialize and deserialize through `Input::SaveBindingsToFile()` / `LoadBindingsFromFile()`.

#### `MOV-10` — 8-Way Aim Smoothing, Strafe-Lock & Forward Cone Aim-Assist
- **Status:** `TODO` | **Priority:** `P1`
- **Problem:**
  - Digital 8-way input snaps 45°–180° in one frame (jerking sockets and look-ahead), cannot backpedal while facing an enemy without dedicated aim keys, and misses targets sitting between 45° diagonals.
- **Feature Requirements:**
  1. Apply short angular smoothing to camera look-ahead and socket orientation when aim changes discontinuously in `KeyboardOnly` mode.
  2. Add a **Strafe / Lock-Facing** hold modifier (e.g. `LAlt` or while holding `Attack`) that freezes `m_AimDirectionXZ` so keyboard-only players can backpedal while fighting.
  3. Add subtle melee/rune forward cone aim-assist (`±20°` within weapon/rune range) in `KeyboardOnly` mode when no explicit target override is set.
- **Acceptance Criteria:**
  - Holding Strafe-Lock lets a keyboard-only player retreat while keeping their torch and melee arc aimed at pursuing enemies.
  - Attacking toward an enemy slightly off a 45° diagonal reliably connects without jarring camera snaps.

---

### D. Controller (Gamepad) Features (`MOV-11` – `MOV-15`)

#### `MOV-11` — Right-Stick Sticky Aim Hold (Anti-Snap-Back Kiting)
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - In `Input::ResolveAimDirectionXZ()`, the instant the Right Stick returns inside `kAimStickDeadzone` (`0.20f`), aim immediately snaps to the Left Stick (movement direction). Releasing RS briefly to press `X` or `A` whips aim 180° away from enemies while kiting backward.
- **Feature Requirements:**
  1. Track `m_RightStickAimHoldTimer` (e.g. `0.40s`) and last valid camera-projected Right Stick direction.
  2. When RS returns to neutral, hold the last RS aim direction until either the timer expires *and* LS is actively moved, or RS is deflected again.
- **Acceptance Criteria:**
  - Running left (LS left) while aiming right (RS right) and releasing RS to tap Attack or Dodge keeps aim pointing right instead of snapping left.

#### `MOV-12` — Twin-Stick Trigger/Bumper Combat Layout (`RT` / `RB`)
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - `Attack` (`West/X`) and `Dodge` (`South/A`) require lifting the right thumb off the Right Stick, while `Right Trigger (RT)` and `Right Bumper (RB)` are completely unbound.
- **Feature Requirements:**
  1. Expand `ActionBinding` (or primary + alt gamepad bindings) so actions can bind both a button and trigger/bumper cleanly.
  2. Default gamepad layout:
     - `Attack`: `Right Trigger (RT)` + alt `West (X)`
     - `Dodge`: `Right Bumper (RB)` + alt `South (A)`
     - `CastRune`: `Left Trigger (LT)`
     - `DropWheel`: `Left Bumper (LB)`
     - `Interact`: `East (B)`
     - `StokeTorch`: `North (Y)`
- **Acceptance Criteria:**
  - Players can continuously move (`LS`), aim (`RS`), attack (`RT`), dodge (`RB`), and cast runes (`LT`) without taking either thumb off the sticks, while face-button users retain `X`/`A` muscle memory.

#### `MOV-13` — Outer Deadzone, Non-Linear Stick Curve & Radial Wheel Stick Fix
- **Status:** `TODO` | **Priority:** `P1`
- **Problem:**
  - `Input::ApplyRadialDeadzone()` uses a linear ramp with no outer deadzone (controllers that saturate at `0.90–0.95` on diagonals never reach 100% movement speed).
  - `UIRadialWheelComponent::Update()` reads sticks via legacy `Input::GetGamepadAxis()`, which applies a per-axis square deadzone (`8000 / 32767 ≈ 0.244`) instead of radial deadzone, causing sticky cardinal snapping.
- **Feature Requirements:**
  1. Upgrade `ApplyRadialDeadzone(rawStick, innerDeadzone, outerDeadzone, responseExponent)` to remap `[inner=0.15, outer=0.92]` → `[0, 1]` and apply a tunable non-linear power curve (default exponent `1.5–1.7`) for fine slow-walk precision plus reliable 100% diagonal sprint.
  2. Update `UIRadialWheelComponent` to read stick vectors through `ApplyRadialDeadzone()` instead of `GetGamepadAxis()`.
- **Acceptance Criteria:**
  - Diagonal stick deflection of `0.92` achieves `1.0` normalized move speed.
  - Light stick tilt gives smooth, controllable walk speed; radial wheel selection rotates smoothly across all 4 quadrants.

#### `MOV-14` — Trigger Hysteresis & Rumble-Proof Device Switching
- **Status:** `TODO` | **Priority:** `P0`
- **Problem:**
  - `EvaluateBinding()` checks `padAxes[...] > 0.5f` with no hysteresis, allowing accidental double-triggers when hovering near halfway on `LT`/`RT`.
  - `kDeviceSwitchMouseMotionThreshold = 2.0f px` is easily tripped by desk vibrations from controller rumble or high-DPI sensor jitter, abruptly switching `ActiveDeviceMode` to `KeyboardMouse` and yanking aim to the parked cursor.
- **Feature Requirements:**
  1. Add Schmitt-trigger latched state per trigger axis (`press > 0.50`, `release < 0.35`) in `InputState`.
  2. Require sustained mouse travel (`>= 25 px` accumulated within `0.25s`) or an explicit mouse button click to switch out of `Gamepad` mode into `KeyboardMouse`.
- **Acceptance Criteria:**
  - Hovering an analog trigger around `0.48–0.52` fires `IsActionJustPressed()` at most once until released below `0.35`.
  - Controller rumble never causes a parked mouse to steal `ActiveDeviceMode`.

#### `MOV-15` — Stick-Scaled Look-Ahead, Subtle Target Magnetism & Movement Haptics
- **Status:** `TODO` | **Priority:** `P2`
- **Problem:**
  - Full-strength `AimLookAheadDistance` pulls the camera aggressively even on gentle left-stick micro-walks, single-stick melee misses narrow arcs, and `Input::TriggerGamepadRumble()` is underutilized for locomotion feedback.
- **Feature Requirements:**
  1. Scale `CameraComponent` look-ahead weight by stick deflection magnitude (e.g. `1.0x` weight when aiming with RS, `0.45x` weight when moving with LS only).
  2. Add subtle angular aim-assist (`±12–15°`) toward the nearest enemy in reach when executing melee cleaves or directional runes on gamepad.
  3. Trigger light haptics via `Input::TriggerGamepadRumble()` on dodge launch (`low=0.18, high=0.10, 45ms`), heavy melee hit, and blocked deployable placement (`high=0.25, 60ms`).
- **Acceptance Criteria:**
  - Slow left-stick walking keeps camera framing steady while full right-stick aiming reveals threats ahead.
  - Rumble cues fire cleanly when gamepad mode is active and remain silent in keyboard/mouse modes.

---

## 5. Recommended Implementation Phases

1. **Phase 1 — Input Foundation & Bug Fixes (`P0`):** `MOV-04`, `MOV-05`, `MOV-07`, `MOV-08`, `MOV-14`
2. **Phase 2 — Core Movement Feel & Multi-Scheme Ergonomics (`P0`):** `MOV-01`, `MOV-02`, `MOV-09`, `MOV-11`, `MOV-12`
3. **Phase 3 — Aim Polish, Curves & Tactile Feedback (`P1`–`P2`):** `MOV-03`, `MOV-06`, `MOV-10`, `MOV-13`, `MOV-15`
