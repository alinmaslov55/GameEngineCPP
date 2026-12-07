# Core, `JobSystem` Concurrency, `Time`, `Input` & `ResourceManager` Reference (`DOC-02`)

> **Scope:** Thread-pool concurrency, main-thread affinity, asynchronous texture streaming, dual-clock timing, and multi-scheme input/aim resolution.  
> **Key Headers:** [JobSystem.h](../../Engine/include/Engine/Core/Jobs/JobSystem.h) · [QueuedJob.h](../../Engine/include/Engine/Core/Jobs/QueuedJob.h) · [ThreadAffinity.h](../../Engine/include/Engine/Core/Jobs/ThreadAffinity.h) · [ResourceManager.h](../../Engine/include/Engine/Core/Assets/ResourceManager.h) · [Time.h](../../Engine/include/Engine/Core/Time.h) · [Input.h](../../Engine/include/Engine/Core/Input/Input.h) · [InputActionMap.h](../../Engine/include/Engine/Core/Input/InputActionMap.h)  
> **Verification Suites:** [JobSystemTests.cpp](../../Tests/src/Core/JobSystemTests.cpp) · [AsyncTextureLoadingTests.cpp](../../Tests/src/Core/AsyncTextureLoadingTests.cpp) · [ResourceManagerTests.cpp](../../Tests/src/Core/ResourceManagerTests.cpp) · [TimeAndInputTests.cpp](../../Tests/src/Core/TimeAndInputTests.cpp) · [TimeAndPhysicsStepTests.cpp](../../Tests/src/Core/TimeAndPhysicsStepTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. Work-Stealing `JobSystem` & Thread Affinity

The `JobSystem` ([JobSystem.h](../../Engine/include/Engine/Core/Jobs/JobSystem.h), [JobSystem.cpp](../../Engine/src/Core/Jobs/JobSystem.cpp)) provides a fixed-size pool of `std::jthread` workers backed by cache-line-aligned (`alignas(64)`) per-worker Chase-Lev work-stealing queues (`WorkerQueue` / `JobRingBuffer`) plus a global fallback queue.

```mermaid
flowchart LR
    Main["Main Thread / Caller"] -->|"Dispatch / ParallelFor / SubmitRawJobsBatch"| Global["Global Queue / WorkerQueue::Push"]
    W0["Worker 0 (alignas(64) WorkerQueue)"] -->|"LIFO PopLocal"| Exec["Execute QueuedJob"]
    W1["Worker 1..N"] -->|"FIFO Steal (when local empty)"| W0
    Main -->|"Wait(handle) / ExecuteOneJob()"| Exec
```

### 1.1 Scheduling Primitives

| API | Allocation Profile | Behavior |
| :--- | :--- | :--- |
| `JobSystem::Dispatch(fn)` | Shared `JobState` (pooled) | Enqueues a fire-and-waitable `std::function<void()>` and returns a `JobHandle`. |
| `JobSystem::DispatchAfter(dep, fn)` | Dependency-chained | Delays execution until `dep` (or `std::vector<JobHandle>`) completes. |
| `JobSystem::ParallelFor(start, end, fn, chunkSize)` | Zero per-chunk heap alloc | Splits `[start, end)` across workers and executes chunks cooperatively on the calling thread via a stack `std::latch`. |
| `JobSystem::ParallelForBatched(start, end, fn, chunkSize)` | Zero per-chunk heap alloc | Invokes `fn(batchStart, batchEnd)` so tight loops amortize setup/transform overhead. |
| `JobSystem::SubmitRawJob(cb, userData)` / `SubmitRawJobsBatch(span)` | Zero heap alloc | High-frequency raw callback path used by Box2D v3 (`PhysicsWorld2D`, capped at `<= 63` worker slots). |

### 1.2 Thread-Affinity Rules (`ThreadAffinity.h`)

- **OpenGL Context Rule:** All OpenGL resource creation, binding, VAO/VBO/UBO updates, and draw calls must run on the **main thread**. Calling GL functions from a `JobSystem` worker produces undefined driver behavior.
- **Owner-Thread Assertions:** Subsystems (`Scene`, `PhysicsWorld2D`, `ResourceManager` GL uploads) guard main-thread methods using `Detail::AssertThreadAffinity(ownerThreadId, op)` ([ThreadAffinity.h](../../Engine/include/Engine/Core/Jobs/ThreadAffinity.h)), which asserts in Debug and compiles to a zero-overhead no-op in Release (`NDEBUG`).
- **Safe Parallel Workloads:** Workers may decode image bytes (`stbi_load`, `DDSLoader`), decode Vorbis audio (`stb_vorbis`), compute `Transform::UpdateWorldMatrixFromParent()` (after main-thread hierarchy traversal), and run stateless `SquashStretchComponent`, `ParticleSystem`, and `Animator::UpdateTimeStepParallel()` batches (`>= 128` components).

---

## 2. Asynchronous `ResourceManager` Pipeline

`ResourceManager` ([ResourceManager.h](../../Engine/include/Engine/Core/Assets/ResourceManager.h), [ResourceManager.cpp](../../Engine/src/Core/Assets/ResourceManager.cpp)) decouples disk/CPU image decoding from main-thread OpenGL uploads so scene loading and chunk streaming never hitch the frame loop.

```mermaid
sequenceDiagram
    participant Caller as Scene / Component (Main Thread)
    participant RM as ResourceManager
    participant Job as JobSystem Worker
    participant GL as OpenGL 4.1 (Main Thread)

    Caller->>RM: LoadTextureAsync("assets/textures/hero.png")
    RM->>RM: ResolvePathInfo() [cached path & key]
    RM->>GL: Texture::CreatePlaceholder() [1x1 RGBA]
    RM->>Job: JobSystem::Dispatch([weakTex, path])
    RM-->>Caller: Return 1x1 placeholder immediately

    Job->>Job: Probe sibling ".dds" (BC7) -> DDSLoader
    alt .dds missing or invalid
        Job->>Job: Fallback to ".png" via stbi_load()
    end
    Job->>RM: Push decoded bytes + weakTex to Upload Queue

    Note over RM,GL: Next frames in Application::Run()
    RM->>GL: ProcessPendingUploads(4) [max 4/frame]
    GL->>GL: PopulateFromCompressedData() or PopulateFromRGBA8()
```

### 2.1 Key Guarantees

- **`.dds` BC7 Auto-Upgrade with `.png` Fallback (`RND-03`):** When loading a `.png` texture, worker threads probe for a sibling `.dds` file first; if valid, `DDSLoader` uploads block-compressed BC7 directly (`PopulateFromCompressedData`), otherwise it falls back seamlessly to `stbi_load` RGBA8.
- **Weak-Pointer Lifecycle Safety:** Upload queue entries store `std::weak_ptr<Texture>`. If the scene unloads before a worker finishes decoding, `placeholderWeak.expired()` discards the decoded buffer safely on the worker/upload queue without leaking GL textures.
- **Bounded Frame Time:** `Application::Run()` calls `ResourceManager::ProcessPendingUploads(4)` each frame; `WaitForPendingUploads()` drains all in-flight jobs synchronously (used by tests and explicit loading barriers).

---

## 3. `Time` Dual-Clock System & Hit-Stop

`Time` ([Time.h](../../Engine/include/Engine/Core/Time.h), [Time.cpp](../../Engine/src/Core/Time.cpp)) maintains independent **Scaled** and **Unscaled** clocks plus a fixed simulation step (`s_FixedDeltaTime = 1.0f / 60.0f`).

| Clock / Control | Affected by `TimeScale` / `HitStop`? | Typical Consumers |
| :--- | :---: | :--- |
| `Time::GetDeltaTime()` / `GetTotalTime()` | **Yes** | `Scene::UpdateRuntime()`, `Animator`, `ParticleSystem`, gameplay cooldowns. |
| `Time::GetUnscaledDeltaTime()` / `GetUnscaledTotalTime()` | **No** | `MusicDirector` crossfades, `SceneManager` fade transitions, UI animations, hit-stop decay. |
| `Time::GetFixedDeltaTime()` | Fixed (`16.67 ms`) | `PhysicsWorld2D::UpdateRuntime()` fixed accumulator (`kMaxFixedSteps = 6`, clamping spiral-of-death to `100 ms`). |

### Non-Destructive `TriggerHitStop` & Pause Interaction

- `Time::TriggerHitStop(unscaledDurationSeconds, hitScale)` records `s_PreHitStopTimeScale` and temporarily overrides `GetTimeScale()` with `hitScale` (default `0.02f`) for `unscaledDurationSeconds`.
- Overlapping hit-stops extend `s_HitStopTimer` via `std::max(...)` and keep the stronger freeze scale.
- If the game is paused (`Time::SetTimeScale(0.0f)`), `GetTimeScale()` always returns `0.0f` regardless of active hit-stop, and `GetBaseTimeScale()` returns the underlying scale (used by `UIRadialWheelComponent` to restore time cleanly).

---

## 4. `Input` & `InputActionMap`

The input system ([Input.h](../../Engine/include/Engine/Core/Input/Input.h), [Input.cpp](../../Engine/src/Core/Input/Input.cpp), [InputActionMap.h](../../Engine/include/Engine/Core/Input/InputActionMap.h)) handles sub-frame edge latching, multi-device switching, analog filtering, ground-plane aiming, and JSON action rebinding.

### 4.1 Frame Lifecycle & Consumption

1. `Input::BeginFrame()` copies `Curr*` → `Prev*` (keys, mouse buttons, pad buttons, trigger latches) and resets `ConsumedMouseButtons` and scroll deltas.
2. SDL events arrive via `Window::PollEvents()` → `OnKeyEvent`, `OnMouseButtonEvent`, `OnMouseMotionEvent`, `OnGamepadAxisEvent`, latching sub-frame down edges (`LatchedKeysDown`, `LatchedMouseButtonsDown`, `LatchedPadButtonsDown`) and recording monotonic `KeyPressOrder` timestamps for **SOCD Last-Key-Wins**.
3. `Input::Update()` merges hardware snapshots (`SDL_GetKeyboardState`, `SDL_GetMouseState`, gamepad axes) with latched edges so brief taps between frames are never dropped.
4. UI widgets call `Input::ConsumeMouseButton(SDL_BUTTON_LEFT)` to prevent click-through to gameplay `ActionBinding` queries on the same frame, and modal overlays (`UIRadialWheelComponent`) toggle `Input::SetGameplayInputBlocked()`.

### 4.2 Device Modes & Analog Filtering

| Feature | Constant / Formula | Purpose |
| :--- | :--- | :--- |
| **Control Schemes** | `InputDeviceMode`: `KeyboardMouse`, `Gamepad`, `KeyboardOnly` | In `ControlSchemePreference::Auto`, `>= 1.25s` of mouse idle during keyboard play switches aim to `KeyboardOnly`; clicks or `> 25 px` travel within `0.25s` return to `KeyboardMouse` (rumble-proof). |
| **Stick Curve** | `ApplyRadialDeadzone(raw, 0.15f, 0.92f, 1.6f)` | Remaps $[0.15, 0.92] \to [0, 1]$ with a $t^{1.6}$ curve for slow-walk control and guaranteed $1.0$ diagonal sprint. |
| **Trigger Hysteresis** | Press $> 0.50$, Release $< 0.35$ | Schmitt-trigger latch per analog axis (`LT` / `RT`) prevents double-firing near the threshold. |

### 4.3 Ground Aim Resolver ($Y = 0$) & Haptics

`Input::ResolveAimDirectionXZ(camera, characterWorldXZ, fallbackFacingXZ, planeY = 0.0f)`:
- **`KeyboardMouse`:** Raycasts screen NDC against $Y = \text{planeY}$ (`camera.RaycastGroundPlane`), retaining `fallbackFacingXZ` inside a **`0.35m` cursor foot-deadzone** to eliminate spin jitter.
- **`KeyboardOnly`:** Resolves `AimLeft/Right/Down/Up` bindings via SOCD projected onto the camera's `XZ` basis, falling back to movement facing.
- **`Gamepad`:** Projects Right Stick (`kAimStickDeadzone = 0.20f`) with a **`0.40s` sticky aim hold** (`LastRightStickAimXZ`) before falling back to Left Stick, preventing 180° snap-back while kiting.
- **Haptics:** `Input::TriggerGamepadRumble(lowFreq01, highFreq01, durationMs)` drives `SDL_RumbleGamepad` with $[0, 1]$ clamping and safe disconnected no-ops.

### 4.4 JSON Action Rebinding (`InputActionMap`)

- `InputActionMap` stores `ActionBinding` structs (`PrimaryKey`, `SecondaryKey`, `MouseButton`, `PadButton`, `SecondaryPadButton`, `PadTriggerAxis`).
- Gameplay scripts register defaults with `Input::BindActionIfUnbound()` so user-customized bindings loaded via `Input::LoadBindingsFromFile()` / `DeserializeFromString()` are preserved across scene loads.
