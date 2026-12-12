# Start Menu, Save System & Pause Menu — Architecture & Feature Specifications (`UIX-05..07`, `SAV-03..07`, `MNU-01..03`, `PAU-01..03`)

> **Target Project:** *Umbral Physics Brawler* (`GameEngineCPP` — 2.5D Paper-Cutout Roguelite Physics Brawler)  
> **Scope:** Complete analysis, recommended specifications, domain-aligned feature breakdown (continuing `UIX-*` and `SAV-*` from [features.md](features.md) plus new `MNU-*` and `PAU-*` tracks), dependency graph, and current implementation status for:
> 1. **Start Menu** (`MNU-01`–`MNU-03`)
> 2. **Save System** (*Start New Game*, *Continue*, *Load*, *Save*, *Exit* — `SAV-03`–`SAV-07`)
> 3. **Pause Menu** (`PAU-01`–`PAU-03`)
> 4. **Shared UI & Modal Infrastructure** (`UIX-05`–`UIX-07`)
>
> **Status Legend:** `DONE` | `PARTIAL` | `TODO`  
> **Related Docs:** [Engine Features](features.md) · [Master Architecture](README.md) · [Scalable UI Manual](architecture/06_scalable_ui_and_minimap.md) · [Movement & Controls](movement_and_controls_features.md) · [Alpha Game Features](alpha_game_features.md)

---

## 1. Current Codebase Audit: What Exists vs. Critical Gaps

A direct inspection of `Engine/` and `Sandbox/` shows a strong low-level foundation (`SaveManager`, `UICanvas`, `UIButtonComponent`, `SimulationPauseStack`, `Input::SetGameplayInputBlocked`), alongside several critical integration blockers that prevent a playable Start Menu, full Save/Load workflow, and Pause Menu today.

### 1.1 Existing Foundations (Already Built)
- **Atomic Slot Persistence (`Engine/src/Data/SaveManager.cpp`):** Multi-slot `profile_<N>.json` storage with CRC32 integrity envelopes, atomic temp-file + `.bak` rotation (`MoveFileExW` / `fs::rename`), automatic `.bak` recovery without clobbering healthy backups, `HasProfile(slot)`, `DeleteProfile(slot)`, and `ApplyAudioAndVideoSettings` / `CaptureAudioAndVideoSettings`.
- **Session & Scene Transitions (`Sandbox/src/Scripts/Progression/`):** [RunSessionManager.h](../Sandbox/src/Scripts/Progression/RunSessionManager.h) tracks `Profile`, `SlotIndex`, `SelectedWeaponId`, `SelectedRuneId`, `NextRunSeed`, `ActiveRunSeed`, and banks run summaries; [RunTransitionService.cpp](../Sandbox/src/Scripts/Progression/RunTransitionService.cpp) handles faded scene swaps via `SceneManager::TransitionToScene()`.
- **Ref-Counted Pause Stack (`Sandbox/src/Scripts/UI/Overlays/SimulationPauseStack.cpp`):** `SimulationPauseStack::Acquire()` / `Release()` / `Reset()` safely nests `Time::SetTimeScale(0.0f)` across overlapping overlays (`BranchDraftOverlay`, `RunSummaryOverlay`).
- **UI Primitives & Input Gate:** `UICanvas` (9-point anchors, portrait reflow, 5% safe-area), `UIPanel` (9-slice, fills), `UIButtonComponent` (4-way UUID focus graph + `LMB` consumption), `UILabel` (BMFont UTF-8 + drop-shadow), and `Input::SetGameplayInputBlocked(bool)` (`MOV-04`).

### 1.2 Critical Blockers Identified
1. **Menu Text Is Currently Invisible (`UIWidgetBuilder` + Missing Font Asset):**  
   [SceneRenderer.cpp#L958](../Engine/src/Renderer/SceneRenderer.cpp#L958) skips any `UILabel` whose `font == nullptr`. [UIWidgetBuilder.cpp#L33-L40](../Sandbox/src/Scripts/UI/UIWidgetBuilder.cpp#L33-L40) never assigns `label->font`, leaves `useRectTransform = false`, and leaves `ZOrder = 0`—and **no `.fnt` font asset exists anywhere in `Sandbox/assets/`** (`Font` also has no built-in fallback). Every button and title label in `TitleMenuOverlay`, `BranchDraftOverlay`, and `RunSummaryOverlay` renders blank until fixed.
2. **Prototype `TitleMenuOverlay` Does Not Pause, Block Gameplay, or Support Save/Load:**  
   [TitleMenuOverlay.cpp](../Sandbox/src/Scripts/UI/Overlays/TitleMenuOverlay.cpp) spawns inside an already-running `SanctuaryHub` without calling `SimulationPauseStack::Acquire()` or `Input::SetGameplayInputBlocked(true)` (the hero can walk and swing behind the menu). It has only 3 buttons (`Play / Continue` which merely hides the panel, an empty `340×70` `TitleSettingsPanel` with zero controls, and `Quit`), no vertical focus wiring (`WireVerticalFocus`), and no initial focus for keyboard/gamepad.
3. **Wrong Standalone Entry Scene:**  
   [Sandbox/src/main.cpp#L40](../Sandbox/src/main.cpp#L40) boots `RuntimeLayer` into `"Village.scene"` instead of a dedicated Start Menu, and [AlphaRunScene.cpp#L302](../Sandbox/src/Scene/AlphaRunScene.cpp#L302) immediately auto-loads `slot 0` before the player chooses *New Game*, *Continue*, or *Load*.
4. **Settings Are Coupled to Profile Slots & Mid-Run State Cannot Be Saved:**  
   `BusVolumes`, `Fullscreen`, `VSync`, and `CustomActionBindings` live inside `profile_0.json` ([SaveManager.h#L15-L28](../Engine/include/Engine/Data/SaveManager.h#L15-L28)) rather than a global `user_settings.json`, causing settings to desync across slots; `ControlSchemePreference` and `KeyboardLayoutPreset` (`MOV-08`/`MOV-09`) are not serialized; there is no `SaveSlotMetadata` preview API or `LastPlayedSlotIndex`; and `PlayerProfileData` has no `ActiveRunSnapshot` to save/resume a run in progress.
5. **No Pause Menu or Pause Input Handling:**  
   Neither `InputActionMap::RegisterDefaults()` nor Sandbox binds `"Pause"` (`Esc` / `Gamepad Start`) or `"UICancel"` (`Esc` / `Gamepad East/B`). `SimulationPauseStack` does not engage `Input::SetGameplayInputBlocked(true)` or pause `AudioBus::SFX` / `Ambience`, and no `PauseMenuOverlay` or `PauseControllerComponent` exists.

---

## 2. Recommended Specifications Summary

### 2.1 Start Menu Specification
- **Entry Experience:** Dedicated atmospheric `StartMenuScene` (or locked diorama backdrop with live campfire/torch lighting, wind sway, and `mus_sanctuary_hub.ogg` — zero active player input until entering a save slot).
- **Menu Actions (Top-to-Bottom Vertical Focus Graph):**
  1. **Continue** *(shown & auto-focused only if `LastPlayedSlotIndex` points to a valid save; displays slot subtitle such as `Slot 1 · 420 Ashes · In Run (Wave 3)` or `Slot 1 · Sanctuary Hub`)*
  2. **New Game** *(opens Slot Picker in `NewGame` mode; auto-highlights first empty slot; triggers Overwrite Confirmation if choosing an occupied slot)*
  3. **Load Game** *(enabled only if `>= 1` valid save slot exists; opens Slot Picker in `Load` mode with slot metadata & `[Delete]` option)*
  4. **Settings** *(opens shared Settings modal: Audio bus volumes, Video Fullscreen/VSync, Control Scheme `Auto / Mouse+KB / Keyboard-Only / Gamepad`, Keyboard Preset `Twin-Stick / Classic`)*
  5. **Exit** *(flushes global `user_settings.json` and calls `OnQuitRequested` / `Application::Get().Close()`, or stops Play-In-Editor when `ENGINE_BUILD_EDITOR=ON`)*
- **Multi-Scheme Navigation:** Full parity across Mouse (hover + Z-order click), Keyboard (`W/S` or `Up/Down`, `Enter`/`Space` submit, `Esc` back), and Gamepad (`D-Pad` + debounced `Left Stick`, `A`/`South` submit, `B`/`East` back), plus dynamic prompt footer reflecting `Input::GetActiveDeviceMode()`.

### 2.2 Save System Specification (Start New Game, Continue, Load, Save, Exit)
- **Two-Tier Persistence Architecture:**
  1. **Global User Config (`user_settings.json` + `.bak`, CRC32):** `BusVolumes[5]`, `Fullscreen`, `VSync`, `ControlSchemePreference`, `KeyboardLayoutPreset`, `CustomActionBindings`, and `LastPlayedSlotIndex`. Loaded once at boot before Start Menu renders; shared across all save slots.
  2. **Multi-Slot Game Saves (`profile_<0..2>.json` + `.bak`, CRC32, `SchemaVersion = 2`):**
     - **Slot Header / Metadata:** `ProfileName`, `LastSavedUnixSec`, `TotalPlaytimeSec`, `SelectedWeaponId`, `SelectedRuneId`, `NextRunSeed`.
     - **Persistent Meta-Progression:** `BankedAshes`, `TotalRuns`, `BestSurvivalSeconds`, `UnlockedRootRanks`, `DiscoveredRunes`, `RescuedCompanions`.
     - **Mid-Run Snapshot (`ActiveRunSnapshot`):** `HasActiveRun`, `ActiveRunSeed`, `ElapsedRunSeconds`, `WaveIndex`, `PlayerPositionXZ`, `PlayerHP`, `PlayerMaxHP`, `TorchFuel`, `Wood`, `RunAshes`, `PlayerLevel`, `CurrentXP`, `AcquiredBranchIds[]`, `PlacedDeployables[]` (`Kind`, `PositionXZ`, `Health`).
- **Operation Semantics:**
  - **Start New Game:** Clears/initializes chosen slot (`SchemaVersion = 2`, fresh `PlayerProfileData`, `HasActiveRun = false`), sets `LastPlayedSlotIndex`, saves atomically, and transitions to `SanctuaryHub`.
  - **Continue:** Loads `LastPlayedSlotIndex` (falling back to most recently saved valid slot); if `HasActiveRun == true`, transitions into `AlphaRunScene` and restores `ActiveRunSnapshot`; otherwise enters `SanctuaryHub` with saved loadout and roots.
  - **Load:** Allows picking any populated slot (from Start Menu or Pause Menu with unsaved-progress confirmation) and transitions cleanly into that slot's Hub or active Run.
  - **Save:** From Pause Menu or Sanctuary Hub, captures current loadout + `ActiveRunSnapshot` (if in a run), updates `LastSavedUnixSec` & `TotalPlaytimeSec`, writes atomically via `SaveManager::SaveProfileAtomic()`, and displays a non-blocking toast (`"Game Saved — Slot N"` or error banner).
  - **Exit:** Offers `"Save & Exit to Main Menu"` and `"Save & Exit to Desktop"` (with confirmation if unsaved); guarantees `SimulationPauseStack::Reset()`, `Input::SetGameplayInputBlocked(false)`, audio resume, and settings/profile flush before exit.

### 2.3 Pause Menu Specification
- **Trigger & Precedence:** Toggled by `"Pause"` (`Esc` / `Gamepad Start`) in both `SanctuaryHub` and `AlphaRunScene`.
  - Precedence rules: If `UIRadialWheelComponent` is open, `Esc` closes the wheel instead of opening Pause. If `BranchDraftOverlay`, `RunSummaryOverlay`, or a `SceneManager` fade transition is active, `Pause` is ignored. Inside Pause submenus (`Settings`, `Load`, `ConfirmModal`), `Esc`/`B` pops one overlay level instead of resuming gameplay immediately.
- **Freeze Contract:** Acquires `SimulationPauseStack` (`TimeScale = 0.0f`), sets `Input::SetGameplayInputBlocked(true)`, pauses `AudioBus::SFX` & `AudioBus::Ambience`, and ducks `AudioBus::Music` (e.g., `0.45x` multiplier) while keeping `AudioBus::UI` active.
- **Pause Actions:**
  1. **Resume** (`Esc` / `Start` / `B`)
  2. **Save Game** (instant atomic save to active slot + toast; optional slot picker in Hub)
  3. **Load Game** (opens `SaveLoadMenuOverlay(Load)` with unsaved-progress confirmation)
  4. **Settings** (opens shared `SettingsMenuOverlay`)
  5. **Return to Sanctuary** *(in active Run only — prompts Save vs Abandon confirmation)*
  6. **Return to Main Menu** *(prompts Save & Return vs Discard confirmation -> transitions to `StartMenuScene`)*
  7. **Exit to Desktop** *(prompts Save & Exit confirmation -> clean app shutdown or PIE stop)*

---

## 3. Feature Matrix (`UIX-05..07`, `SAV-03..07`, `MNU-01..03`, `PAU-01..03`)

| ID | Feature Name | Track | Priority | Current Status | Primary Files |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **`UIX-05`** | **Default BMFont, Centered Label Layout & Menu Widget Toolkit** | Shared UI | **P0** | `DONE` | `Font.h/.cpp`, `SceneRenderer.cpp`, `UIWidgetBuilder.h/.cpp`, `Sandbox/assets/fonts/` |
| **`UIX-06`** | **Pause/Cancel Actions, Stick Focus Navigation & `MenuOverlayStack`** | Shared UI | **P0** | `DONE` | `InputActionMap.cpp`, `UIButtonComponent.cpp`, `MenuOverlayStack.h/.cpp`, `SimulationPauseStack.cpp` |
| **`UIX-07`** | **Confirmation Modal, Save Toast & Shared `SettingsMenuOverlay`** | Shared UI | **P1** | `DONE` | `ConfirmModalOverlay.h/.cpp`, `ToastNotificationOverlay.h/.cpp`, `SettingsMenuOverlay.h/.cpp`, `SaveManager.h/.cpp` |
| **`SAV-03`** | **Global `user_settings.json` Split & `SaveSlotMetadata` API** | Save System | **P0** | `DONE` | `SaveManager.h/.cpp`, `RunSessionManager.cpp`, `RuntimeLayer.cpp`, `Input.h/.cpp` |
| **`SAV-04`** | **Mid-Run `ActiveRunSnapshot` Serialization (Schema v2)** | Save System | **P0** | `DONE` | `SaveManager.h/.cpp`, `RunSessionManager.h/.cpp`, `RunProgressionComponent.cpp`, `WaveDirectorComponent.cpp`, `StructurePlacerComponent.cpp` |
| **`SAV-05`** | **Slot Lifecycle API (`NewGame`, `Continue`, `Load`, `Save`, `Delete`)** | Save System | **P0** | `DONE` | `RunSessionManager.h/.cpp`, `RunTransitionService.h/.cpp`, `AlphaRunScene.cpp` |
| **`SAV-06`** | **Multi-Slot Save/Load Browser UI (`SaveLoadMenuOverlay`)** | Save System | **P0** | `DONE` | `SaveLoadMenuOverlay.h/.cpp`, `ConfirmModalOverlay.h/.cpp`, `ToastNotificationOverlay.h/.cpp` |
| **`SAV-07`** | **Autosave Milestones & Clean Exit / PIE-Safe Shutdown** | Save System | **P1** | `DONE` | `RunSessionManager.cpp`, `RunTransitionService.cpp`, `AlphaRunScene.cpp`, `WaveDirectorComponent.cpp`, `EditorLayer.cpp`, `RuntimeLayer.cpp` |
| **`MNU-01`** | **Standalone `StartMenuScene` & Distribution Boot Entrypoint** | Start Menu | **P0** | `DONE` | `StartMenuScene.h/.cpp`, `AlphaRunScene.cpp`, `RuntimeLayer.cpp`, `Sandbox/src/main.cpp` |
| **`MNU-02`** | **Full `StartMenuOverlay` (*Continue*, *New Game*, *Load*, *Settings*, *Exit*)** | Start Menu | **P0** | `DONE` | `TitleMenuOverlay.h/.cpp`, `IUIOverlay.h`, `MenuOverlayStack.cpp`, `SanctuaryStationComponent.cpp` |
| **`MNU-03`** | **Start Menu Diorama Drift, Dynamic Device Footer & UI Foley** | Start Menu | **P2** | `DONE` | `StartMenuScene.cpp`, `SanctuaryStationComponent.h/.cpp`, `TitleMenuOverlay.h/.cpp`, `AudioCueHelper.h/.cpp`, `UIButtonComponent.h/.cpp`, `MenuOverlayStack.cpp` |
| **`PAU-01`** | **Unified `PauseControllerComponent` & Time/Input/Audio Freeze** | Pause Menu | **P0** | `DONE` | `PauseControllerComponent.h/.cpp`, `PauseMenuOverlay.h/.cpp`, `SimulationPauseStack.h/.cpp`, `AlphaRunScene.cpp`, `UIRadialWheelComponent.cpp` |
| **`PAU-02`** | **In-Game `PauseMenuOverlay` & Submenu Routing** | Pause Menu | **P0** | `DONE` | `PauseMenuOverlay.h/.cpp`, `PauseControllerComponent.h/.cpp`, `ConfirmModalOverlay.h/.cpp`, `SimulationPauseStack.cpp` |
| **`PAU-03`** | **Focus-Loss Auto-Pause, Transition Safety & Menu/Save GTest Suite** | Pause / QA | **P1** | `DONE` | `Window.h/.cpp`, `Input.h/.cpp`, `SaveManager.h/.cpp`, `SceneManager.h/.cpp`, `MenuOverlayStack.h/.cpp`, `PauseControllerComponent.h/.cpp`, `SettingsMenuOverlay.h/.cpp`, `Tests/src/Data/SaveManagerTests.cpp`, `Tests/src/Sandbox/MenuAndSaveLifecycleTests.cpp` |

---

## 4. Feature Dependency Graph

Arrows (`A --> B`) indicate a **hard prerequisite** (`A` must land before `B`). Existing prerequisites from [features.md](features.md) (`UIX-01..04`, `SAV-01..02`, `INP-01..02`) are already `DONE`.

```mermaid
flowchart TD
    subgraph Track_UI["Track 1: Shared UI, Input & Modal Core (UIX-05..07)"]
        UIX05["UIX-05: Default BMFont, Label Layout & Widget Toolkit"]
        UIX06["UIX-06: Pause/Cancel Actions, Stick Nav & MenuOverlayStack"]
        UIX07["UIX-07: ConfirmModal, Toast & SettingsMenuOverlay"]
    end

    subgraph Track_Save["Track 2: Save System (SAV-03..07)"]
        SAV03["SAV-03: Global user_settings.json & SaveSlotMetadata"]
        SAV04["SAV-04: Mid-Run ActiveRunSnapshot (Schema v2)"]
        SAV05["SAV-05: NewGame / Continue / Load / Save / Delete API"]
        SAV06["SAV-06: SaveLoadMenuOverlay Slot Browser UI"]
        SAV07["SAV-07: Autosave Triggers & Clean Exit / PIE Guard"]
    end

    subgraph Track_Start["Track 3: Start Menu (MNU-01..03)"]
        MNU01["MNU-01: Standalone StartMenuScene & Boot Flow"]
        MNU02["MNU-02: Full StartMenuOverlay"]
        MNU03["MNU-03: Diorama Drift, Prompt Footer & UI Foley"]
    end

    subgraph Track_Pause["Track 4: Pause Menu & QA (PAU-01..03)"]
        PAU01["PAU-01: PauseController & Time/Input/Audio Freeze"]
        PAU02["PAU-02: In-Game PauseMenuOverlay"]
        PAU03["PAU-03: Focus-Loss Auto-Pause & GTest Suite"]
    end

    UIX05 --> UIX07
    UIX06 --> UIX07
    SAV03 --> UIX07

    SAV03 --> SAV04
    SAV04 --> SAV05
    UIX05 --> SAV06
    UIX06 --> SAV06
    UIX07 --> SAV06
    SAV05 --> SAV06
    SAV05 --> SAV07

    SAV03 --> MNU01
    SAV05 --> MNU01
    UIX05 --> MNU02
    UIX06 --> MNU02
    UIX07 --> MNU02
    SAV06 --> MNU02
    MNU01 --> MNU02
    MNU02 --> MNU03

    UIX06 --> PAU01
    UIX07 --> PAU02
    SAV06 --> PAU02
    SAV07 --> PAU02
    PAU01 --> PAU02

    MNU02 --> PAU03
    PAU02 --> PAU03
```

---

## 5. Detailed Feature Specifications

### Track 1: Shared UI, Font, Input & Modal Infrastructure (`UIX-05` – `UIX-07`)

#### `UIX-05` — Default BMFont, Centered Label Layout & Menu Widget Toolkit
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** None
- **Current State:** `Font::LoadBMFont()` and `UILabel` rendering exist ([Font.h](../Engine/include/Engine/UI/Font.h), [SceneRenderer.cpp#L957-L1060](../Engine/src/Renderer/SceneRenderer.cpp#L957-L1060)), and [UIWidgetBuilder.cpp](../Sandbox/src/Scripts/UI/UIWidgetBuilder.cpp) builds `UIPanel` + `UILabel` + `UIButtonComponent`, **but** no font asset exists and `MakeLabel()` leaves `font = nullptr`, `useRectTransform = false`, and `ZOrder = 0`—making all button text invisible.
- **Specification:**
  1. Ship a default readable AngelCode BMFont (`Sandbox/assets/fonts/ui_default.fnt` + `ui_default_0.png`) and add `Font::GetDefault()` (with an embedded minimal 8×8/16×16 ASCII fallback bitmap atlas so headless tests and fallback builds never render blank text).
  2. Update `WidgetBuilder::MakeLabel()` to assign `Font::GetDefault()`, enable `useRectTransform = true`, inherit parent `Anchor`/`AnchoredOffset`/`Size`, set `ZOrder = parentZOrder + 1`, and support `TextAlignH::Center` + vertical centering inside button bounds.
  3. Extend `WidgetBuilder` with:
     - `WireVerticalFocus(buttons, wrapAround = true)` and `WireGridFocus(rows)`
     - `MakeToggleButton(...)` (`[ON]` / `[OFF]` state label updater)
     - `MakeStepperRow(...)` (`< Label: Value >` with Left/Right focus & click buttons for volume/options)
- **Acceptance Criteria:**
  - Every button and header label renders visibly at `16:9`, `4:3`, and `9:16` with crisp drop shadows and zero clipping.
  - `WidgetBuilder::WireVerticalFocus` connects `Up`/`Down` neighbor UUIDs with optional wrap-around.

#### `UIX-06` — Pause/Cancel Actions, Stick Focus Navigation & `MenuOverlayStack`
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** None
- **Current State:** `UIButtonComponent` handles `W/S/A/D`, `Arrows`, `D-Pad`, `Enter/Space/South`, and mouse hover/click ([UIButtonComponent.cpp#L221-L275](../Engine/src/UI/Widgets/UIButtonComponent.cpp#L221-L275)), and `IUIOverlay` exists. Missing: `"Pause"` / `"UICancel"` actions, gamepad Left Stick menu navigation, initial focus assignment, and a coordinated modal overlay stack.
- **Specification:**
  1. Register `"Pause"` (`SDL_SCANCODE_ESCAPE`, `SDL_GAMEPAD_BUTTON_START`) and `"UICancel"` (`SDL_SCANCODE_ESCAPE`, `SDL_GAMEPAD_BUTTON_EAST`) in `InputActionMap::RegisterDefaults()`.
  2. Add Left Stick vertical/horizontal axis navigation with `0.22s` initial repeat debounce in `UIButtonComponent::Update()` (using `Input::GetGamepadStick()`), and allow menus to auto-focus their default button on open when in Keyboard/Gamepad mode.
  3. Create `Sandbox::UI::MenuOverlayStack` (LIFO stack of `IUIOverlay*`):
     - `Push(overlay, scene)`: saves previously focused button UUID, disables interaction on underlying menu buttons, opens the new overlay, and claims initial focus.
     - `Pop(scene)`: closes top overlay, re-enables the underlying overlay, and restores its previously focused button UUID.
     - `HandleCancel(scene)`: pops top overlay on `"UICancel"` (`Esc` / `B`) unless marked non-cancellable (e.g., root Start Menu).
     - `Clear(scene)`: closes all overlays cleanly on scene transition or teardown.
- **Acceptance Criteria:**
  - Navigating Start Menu → Settings → Back (`Esc` or `B`) restores focus to the `Settings` button without losing focus or firing underlying buttons.
  - Gamepad Left Stick and D-Pad step smoothly through vertical and grid menus at 1 step per press / debounced repeat.

#### `UIX-07` — Confirmation Modal, Save Toast & Shared `SettingsMenuOverlay`
- **Status:** `DONE` | **Priority:** `P1` | **Dependencies:** `UIX-05`, `UIX-06`, `SAV-03` (`UserSettingsData`)
- **Current State:** `TitleMenuOverlay::ApplySettings()` applies 3 volumes + Fullscreen + VSync programmatically ([TitleMenuOverlay.cpp#L94-L103](../Sandbox/src/Scripts/UI/Overlays/TitleMenuOverlay.cpp#L94-L103)), but its `TitleSettingsPanel` is an empty box with no controls. No confirmation dialog or toast banner exists.
- **Specification:**
  1. **`ConfirmModalOverlay`:** Reusable modal (`ZOrder = 260`) displaying title, body message, primary button (`Confirm` / `Overwrite` / `Delete` / `Exit`), and secondary button (`Cancel`, default-focused for destructive actions).
  2. **`ToastNotificationOverlay`:** Non-blocking corner banner (`ZOrder = 270`, fades out over `2.5s` unscaled time) for `"Game Saved — Slot 1"`, `"Save Loaded"`, or `"Save Failed — Check Disk Permissions"`.
  3. **`SettingsMenuOverlay`:** Reusable across both Start Menu and Pause Menu, reading/writing `UserSettingsData` (`SAV-03`) live:
     - **Audio:** Master, Music, SFX, Ambience, UI volume steppers (`0%..100%` in `10%` steps, live preview).
     - **Video:** Fullscreen toggle, VSync toggle.
     - **Controls:** Control Scheme (`Auto`, `Mouse + KB`, `Keyboard-Only`, `Gamepad`), Keyboard Layout Preset (`Twin-Stick`, `Classic Single`), and `"Reset Default Controls"` button.
     - **Footer:** `Apply & Back` (persists `user_settings.json`) and `Cancel / Back` (reverts unsaved changes).
- **Acceptance Criteria:**
  - Changing Master Volume or Fullscreen in Settings immediately updates audio/window state and persists across restarts independent of save slots.
  - Destructive confirmations default focus to `Cancel` and accept `Esc`/`B` to abort safely.

---

### Track 2: Save System (`SAV-03` – `SAV-07`)

#### `SAV-03` — Global `user_settings.json` Split & `SaveSlotMetadata` API
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** None
- **Current State:** `SaveManager` persists `profile_<N>.json` with CRC32 + atomic `.bak` ([SaveManager.cpp](../Engine/src/Data/SaveManager.cpp)), but embeds global settings inside each profile slot and lacks slot summary/timestamp metadata.
- **Specification:**
  1. Add `Engine::UserSettingsData` (`user_settings.json` + `.bak`, CRC32-checked via `SaveManager::SaveUserSettingsAtomic()` / `LoadUserSettings()`):
     - `SchemaVersion = 1`, `BusVolumes[5]`, `Fullscreen`, `VSync`, `ControlSchemePreference`, `KeyboardLayoutPreset`, `CustomActionBindings`, `LastPlayedSlotIndex` (`int32_t`, `-1` if none).
  2. Extend `PlayerProfileData` with metadata fields (backward-compatible with existing `SchemaVersion = 1` saves):
     - `ProfileName` (`"Slot 1"` default), `LastSavedUnixSec` (`uint64_t`), `TotalPlaytimeSec` (`uint64_t`), `SelectedWeaponId`, `SelectedRuneId`, `NextRunSeed`.
  3. Add `SaveSlotMetadata` struct & `SaveManager::ReadSlotMetadata(slot)` / `SaveManager::ListSlots(uint32_t maxSlots = 3)` returning lightweight card summaries (`Exists`, `RecoveredFromBackup`, `Corrupt`, `ProfileName`, `LastSavedUnixSec`, `TotalPlaytimeSec`, `BankedAshes`, `TotalRuns`, `BestSurvivalSeconds`, `HasActiveRun`, `ActiveRunElapsedSec`, `ActiveRunWave`) without mutating live session state.
- **Acceptance Criteria:**
  - Global audio, video, and control settings persist across all 3 save slots and survive deleting all game save slots.
  - `SaveManager::ListSlots(3)` accurately reports empty, populated, `.bak`-recoverable, and corrupt slots.

#### `SAV-04` — Mid-Run `ActiveRunSnapshot` Serialization (Schema v2)
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `SAV-03`
- **Current State:** `PlayerProfileData` only stores meta-progression; quitting or saving during an `AlphaRunScene` run loses all in-run progress.
- **Specification:**
  1. Define `Engine::DeployedStructureSnapshot` (`Kind`, `PositionXZ`, `Health`) and `Engine::ActiveRunSnapshot` inside `SaveManager.h`:
     ```cpp
     struct ActiveRunSnapshot {
         bool HasActiveRun = false;
         uint64_t RunSeed = 42ULL;
         float ElapsedSeconds = 0.0f;
         uint32_t WaveIndex = 0;
         glm::vec2 PlayerPositionXZ{ 0.0f, 0.0f };
         float PlayerHP = 100.0f;
         float PlayerMaxHP = 100.0f;
         float TorchFuel = 100.0f;
         int32_t Wood = 0;
         uint64_t RunAshes = 0;
         uint32_t PlayerLevel = 1;
         float CurrentXP = 0.0f;
         uint32_t EnemiesSlain = 0;
         uint32_t DominoKills = 0;
         std::string EquippedWeaponId = "weapon_maul_t1";
         std::string EquippedRuneId = "rune_ignite";
         std::vector<std::string> AcquiredBranchIds;
         std::vector<DeployedStructureSnapshot> PlacedDeployables;
     };
     ```
  2. Embed `ActiveRunSnapshot ActiveRun;` in `PlayerProfileData` (`SchemaVersion = 2`; v1 files deserialize cleanly with `HasActiveRun = false`).
  3. Add `RunSessionManager::CaptureActiveRunSnapshot(Engine::Scene& runScene)` and `RunSessionManager::RestoreActiveRunSnapshot(Engine::Scene& runScene)`:
     - On capture: reads player transform, `HealthComponent`, `PlayerStatsComponent`, `TorchComponent`, `WeaponController`, `RuneCasterComponent`, `RunProgressionComponent`, `WaveDirectorComponent`, and active `DeployableStructureComponent` entities.
     - On restore: creates `AlphaRunScene(RunSeed)`, repositions player (`SnapshotPrevious()` + `SetDirty()`), reapplies `UnlockedRootRanks` + `AcquiredBranchIds`, restores HP/Fuel/Wood/XP/Wave clock, and spawns `PlacedDeployables`.
     - On Run Completion (`BankRunSummary` — Dawn Victory or Death): clears `Profile.ActiveRun = {}` before saving so `Continue` returns to `SanctuaryHub`.
- **Acceptance Criteria:**
  - Saving mid-run at `01:45` with 2 drafted branches, 65% torch fuel, 14 wood, and 1 Splinter Barricade, exiting, and pressing **Continue** restores the exact seed, position, stats, branches, and barricade.
  - Finishing or dying in a run clears `HasActiveRun` so the next **Continue** loads into `SanctuaryHub`.

#### `SAV-05` — Slot Lifecycle API (`NewGame`, `Continue`, `Load`, `Save`, `Delete`)
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `SAV-04`
- **Current State:** `RunSessionManager` has `LoadOrCreateProfile(slot)` and `SaveProfile()`; `RunTransitionService` has `StartNewRun()` and `ReturnToSanctuary()` ([RunTransitionService.cpp](../Sandbox/src/Scripts/Progression/RunTransitionService.cpp)). Missing: clean slot reset, `ContinueMostRecent()`, `LoadSlotAndTransition()`, `SaveCurrentState(scene)`, and `ReturnToStartMenu()`.
- **Specification:**
  1. Extend `RunSessionManager`:
     - `StartNewGame(uint32_t slotIndex, std::string_view profileName = "")`: resets `Profile` (`BankedAshes = 0`, empty roots, `HasActiveRun = false`), sets default weapon/rune (`weapon_maul_t1`, `rune_ignite`), saves slot atomically, updates `UserSettingsData::LastPlayedSlotIndex`, and transitions to `SanctuaryHub`.
     - `CanContinue()` / `ResolveContinueSlot()`: checks `LastPlayedSlotIndex` (falling back to most recent `LastSavedUnixSec` valid slot).
     - `ContinueGame()`: calls `LoadSlotAndEnter(ResolveContinueSlot())`.
     - `LoadSlotAndEnter(uint32_t slotIndex)`: loads profile from `SaveManager::LoadProfile`, restores `SelectedWeaponId`/`SelectedRuneId`/`NextRunSeed`, updates `LastPlayedSlotIndex`, and transitions to `AlphaRunScene` (if `ActiveRun.HasActiveRun`) or `SanctuaryHub`.
     - `SaveCurrentGame(Engine::Scene* activeScene)`: syncs loadout + `TotalPlaytimeSec` + `LastSavedUnixSec`, calls `CaptureActiveRunSnapshot(*activeScene)` if inside a run (or clears `HasActiveRun` if inside `SanctuaryHub`), and writes atomically via `SaveManager::SaveProfileAtomic()`.
     - `DeleteSlot(uint32_t slotIndex)`: deletes profile via `SaveManager::DeleteProfile()` and updates `LastPlayedSlotIndex` if needed.
  2. Extend `RunTransitionService` with `RegisterStartMenuFactory(StartMenuFactory)` and `ReturnToStartMenu(float fadeSeconds = 0.35f)`.
- **Acceptance Criteria:**
  - All 5 flows (*New Game*, *Continue*, *Load*, *Save*, *Delete*) execute cleanly and deterministically with zero stale scene/session state.

#### `SAV-06` — Multi-Slot Save/Load Browser UI (`SaveLoadMenuOverlay`)
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `UIX-05`, `UIX-06`, `UIX-07`, `SAV-05`
- **Current State:** Does not exist.
- **Specification:**
  - Reusable overlay supporting 3 modes (`SaveLoadMode::NewGame`, `SaveLoadMode::Load`, `SaveLoadMode::Save`) over `3` save slots (`Slot 1`, `Slot 2`, `Slot 3`):
    - Each slot card displays: **Slot Title**, **Status** (`Empty Slot` vs `Sanctuary Hub` vs `Active Run — Wave N (MM:SS)`), **Stats** (`Banked Ashes`, `Runs`, `Best Time`, `Playtime`), and **Last Saved Date/Time**.
    - Corrupt slots display a warning badge (`Corrupt Save — Delete to Reuse`).
    - **New Game Mode:** Clicking an empty slot starts immediately; clicking an occupied slot opens `ConfirmModalOverlay("Overwrite Slot N?")`.
    - **Load Mode:** Empty slots are non-interactable; selecting a populated slot loads immediately from Start Menu, or opens `ConfirmModalOverlay("Load Slot N? Unsaved progress will be lost.")` from Pause Menu.
    - **Save Mode:** Writes to chosen slot (prompting overwrite confirmation if saving over a different slot than `RunSessionManager::SlotIndex`) and displays a Toast notification.
    - **Delete Button:** Secondary action per occupied slot opening `ConfirmModalOverlay("Permanently delete Slot N?")`.
- **Acceptance Criteria:**
  - Full mouse, keyboard, and gamepad navigation across slot cards, Delete buttons, and Back button.

#### `SAV-07` — Autosave Milestones & Clean Exit / PIE-Safe Shutdown
- **Status:** `DONE` | **Priority:** `P1` | **Dependencies:** `SAV-05`
- **Current State:** [`RunSessionManager::AutosaveMilestone`](../Sandbox/src/Scripts/Progression/RunSessionManager.cpp) performs atomic saves with a non-blocking corner `"Saving..."` toast pulse on Weapon Rack / Rune Pedestal swaps, `BranchDraftOverlay` selections, `WaveDirectorComponent` night-phase advancements, and returning to `SanctuaryHub`; [`RunSessionManager::SaveAndExitToMenu`](../Sandbox/src/Scripts/Progression/RunSessionManager.cpp) / `SaveAndExitToDesktop` unify settings/save flush + pause/input/audio reset; [`RuntimeLayer`](../Sandbox/src/Runtime/RuntimeLayer.cpp) and [`EditorLayer`](../Sandbox/src/Editor/EditorLayer.cpp) handle clean standalone shutdown and deferred Play-In-Editor quit interception via [`RunTransitionService::RegisterQuitHandler`](../Sandbox/src/Scripts/Progression/RunTransitionService.cpp).
- **Specification:**
  1. Trigger silent atomic autosaves (plus subtle corner `"Saving..."` pulse) on:
     - Weapon Rack / Rune Pedestal loadout swap in `SanctuaryHub`
     - Completing a `BranchDraftOverlay` upgrade selection during a run
     - Clearing a night/wave phase in `WaveDirectorComponent`
     - Returning to `SanctuaryHub`
  2. **Clean Exit Flow (`SaveAndExitToMenu` / `SaveAndExitToDesktop`):**
     - Flushes `UserSettingsData` (`user_settings.json`) and calls `SaveCurrentGame(activeScene)` if user chose Save & Exit.
     - Resets `SimulationPauseStack::Reset()`, `Input::SetGameplayInputBlocked(false)`, and resumes paused audio buses before tearing down.
     - When `ENGINE_BUILD_EDITOR=ON` (Play-In-Editor), hooks `OnQuitRequested` to stop Play Mode and return to the Editor rather than killing the Editor process (`Application::Get().Close()`).
- **Acceptance Criteria:**
  - Exiting via Pause Menu in Standalone saves cleanly and closes with exit code `0`.
  - Clicking Exit in Editor Play-Mode stops simulation cleanly without closing the Editor window.

---

### Track 3: Start Menu (`MNU-01` – `MNU-03`)

#### `MNU-01` — Standalone `StartMenuScene` & Distribution Boot Entrypoint
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `SAV-03`, `SAV-05`
- **Current State:** Standalone `StartMenuScene` (`Sandbox/src/Scene/StartMenuScene.h/.cpp`) renders the atmospheric 2.5D Sanctuary diorama (brazier lighting, wind-swaying foliage, ash ember particles, twilight dusk post-processing, `mus_sanctuary_hub.ogg`), pre-applies `UserSettingsData` before frame 1, hosts `TitleMenuOverlay` via `MenuOverlayStack` with zero `PlayerController`, registers `StartMenuScene::Create` with `RunTransitionService::RegisterStartMenuFactory()`, and boots automatically in `ENGINE_BUILD_EDITOR=OFF` when no CLI scene argument is passed.
- **Specification:**
  1. Create `StartMenuScene` (`Sandbox/src/Scene/StartMenuScene.h/.cpp`):
     - Loads `UserSettingsData` (`SaveManager::LoadUserSettings()` + `ApplyAudioAndVideoSettings()`) at startup before rendering frame 1.
     - Renders an atmospheric 2.5D diorama backdrop (Sanctuary clearing with flickering brazier `PointLightComponent`, swaying pines via `WindComponent`, ambient embers via `ParticleSystem`, and `MusicDirector::PlaySingleTrack("assets/audio/mus_sanctuary_hub.ogg")`) with **no controllable `PlayerController`** so gameplay input cannot fire behind the menu.
     - Registers `StartMenuScene` in `RunTransitionService::RegisterStartMenuFactory()`.
  2. Update `Sandbox/src/main.cpp` and `RuntimeLayer`:
     - When launched with no CLI scene argument in standalone distribution mode (`ENGINE_BUILD_EDITOR=OFF`), boot directly into `StartMenuScene` (keep CLI `argv[1]` scene override for direct level testing).
- **Acceptance Criteria:**
  - Launching `EngineSandbox.exe` (dist) opens directly on the atmospheric Start Menu with applied user audio/video settings and zero stray player movement behind the UI.

#### `MNU-02` — Full `StartMenuOverlay` (*Continue*, *New Game*, *Load*, *Settings*, *Exit*)
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `UIX-05`, `UIX-06`, `UIX-07`, `SAV-06`, `MNU-01`
- **Current State:** [`TitleMenuOverlay.cpp`](../Sandbox/src/Scripts/UI/Overlays/TitleMenuOverlay.cpp) renders the `"Defend The Light"` header + drop shadow & subtitle, full 5-button stack (`Continue` with live active slot subtitle, `New Game`, `Load Game` gated on `>= 1` valid save slot, `Settings`, `Exit` with `user_settings.json` flush), portrait (`9:16` / `10:16`) adaptive anchors inside the 5% safe area, dynamic `OnResume()` refresh via `MenuOverlayStack::Pop`, and full vertical focus wrap-around.
- **Specification:**
  1. Upgrade `TitleMenuOverlay` (using `MenuOverlayStack` and `WidgetBuilder::WireVerticalFocus`):
     - **Game Title Header:** `"Defend The Light"` (styled `UILabel` with drop shadow) + subtitle.
     - **`Continue`** — visible/enabled when `RunSessionManager::CanContinue()` is true; displays active slot subtitle (e.g., `"Slot 1 · Active Run (Wave 3)"` or `"Slot 1 · Sanctuary Hub"`); receives initial focus when available.
     - **`New Game`** — opens `SaveLoadMenuOverlay(NewGame)`; receives initial focus when no saves exist.
     - **`Load Game`** — enabled when `>= 1` valid save slot exists; opens `SaveLoadMenuOverlay(Load)`.
     - **`Settings`** — pushes `SettingsMenuOverlay` onto `MenuOverlayStack`.
     - **`Exit`** — flushes `user_settings.json` and invokes `OnQuitRequested` / `Application::Get().Close()`.
  2. Portrait (`9:16` / `10:16`) adaptive anchors via `UIRectTransform::UsePortraitOverride` so the menu stays centered and readable inside the 5% safe area.
- **Acceptance Criteria:**
  - Fresh install (0 saves) hides/disables `Continue` & `Load Game` and focuses `New Game`.
  - After saving a slot and returning to Start Menu, `Continue` appears at the top with accurate slot metadata and immediately resumes the slot on click/`Enter`/`A`.

#### `MNU-03` — Start Menu Diorama Drift, Dynamic Device Footer & UI Foley
- **Status:** `DONE` | **Priority:** `P2` | **Dependencies:** `MNU-02`
- **Current State:** `StartMenuScene` renders `"v0.1 Alpha"` in the bottom-right safe area and gently orbits `MenuCamera` via `SanctuaryStationComponent::Update()`; `TitleMenuOverlay` maintains a bottom-bar `ControlPromptFooter` synced live to `Input::GetActiveDeviceMode()`; and `AudioCueHelper` + `UIButtonComponent::SoundHooks` + `MenuOverlayStack` dispatch cached/override `AudioBus::UI` (priority `255`) foley on focus shifts, confirms, cancels, and blocked actions.
- **Specification:**
  1. Add slow sinusoidal diorama camera drift (`PerspectiveCamera` yaw/focal micro-orbit) on `StartMenuScene` and a subtle version badge (`v0.1 Alpha`).
  2. Add a bottom-bar **Control Prompt Footer** querying `Input::GetActiveDeviceMode()` live:
     - `KeyboardMouse`: `Click Select · Esc Back`
     - `KeyboardOnly`: `W/S or Arrows Navigate · Enter Select · Esc Back`
     - `Gamepad`: `D-Pad / LS Navigate · [A] Select · [B] Back`
  3. Trigger subtle UI SFX on `AudioBus::UI` (priority `255`) for focus change, button confirm, cancel/back, and blocked action.
- **Acceptance Criteria:**
  - Switching between keyboard, mouse, and controller on the Start Menu updates the footer prompts in real time and plays crisp UI audio cues.

---

### Track 4: Pause Menu & Hardening (`PAU-01` – `PAU-03`)

#### `PAU-01` — Unified `PauseControllerComponent` & Time/Input/Audio Freeze
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `UIX-06`
- **Current State:** [`SimulationPauseStack`](../Sandbox/src/Scripts/UI/Overlays/SimulationPauseStack.cpp) coordinates `Time::SetTimeScale(0.0f)`, `Input::SetGameplayInputBlocked(true/false)`, `AudioBus::SFX`/`Ambience` pause & resume, and `0.45x` `MusicDirector` ducking; [`PauseControllerComponent`](../Sandbox/src/Scripts/UI/PauseControllerComponent.h) is attached to both `AlphaRunScene` and `SanctuaryHub` with full precedence guards (`SceneManager::IsTransitioning()`, `BranchDraftOverlay`, `RunSummaryOverlay`, `TitleOverlay`, and order-independent `UIRadialWheelComponent` `Esc` isolation).
- **Specification:**
  1. Upgrade `SimulationPauseStack` ([SimulationPauseStack.cpp](../Sandbox/src/Scripts/UI/Overlays/SimulationPauseStack.cpp)):
     - On `0 -> 1` (`Acquire`): saves `BaseTimeScale`, sets `Time::SetTimeScale(0.0f)`, calls `Engine::Input::SetGameplayInputBlocked(true)`, pauses `AudioBus::SFX` & `AudioBus::Ambience`, and ducks `MusicDirector` master music multiplier (`0.45f`).
     - On `1 -> 0` (`Release` / `Reset`): restores `BaseTimeScale`, calls `Engine::Input::SetGameplayInputBlocked(false)`, resumes `AudioBus::SFX` & `AudioBus::Ambience`, and restores music volume (`1.0f`).
  2. Create `PauseControllerComponent` attached to both `SanctuaryHub` and `AlphaRunScene`:
     - Polls `Input::IsActionJustPressed("Pause")` (`Esc` / `Gamepad Start`) each frame.
     - **Precedence Guard:**
       1. Ignore if `SceneManager::IsTransitioning()`, `BranchDraftOverlay::IsOpen()`, or `RunSummaryOverlay::IsOpen()`.
       2. If `UIRadialWheelComponent::IsOpen`, let `Esc` close the wheel only (do not also open Pause on the same frame).
       3. If `MenuOverlayStack` has a Pause submenu open (`Settings`, `Load`, `ConfirmModal`), pop that submenu on `Esc`/`B`; if `PauseMenuOverlay` is top, close & resume; if no overlay is open, open `PauseMenuOverlay`.
- **Acceptance Criteria:**
  - While paused, physics (`FixedUpdate`), animations, timers, enemy AI, torch fuel burn, and player movement/attacks/runes are 100% frozen, SFX/Ambience pause cleanly, and UI clicks/navigation remain responsive.

#### `PAU-02` — In-Game `PauseMenuOverlay` & Submenu Routing
- **Status:** `DONE` | **Priority:** `P0` | **Dependencies:** `UIX-07`, `SAV-06`, `SAV-07`, `PAU-01`
- **Current State:** [`PauseMenuOverlay`](../Sandbox/src/Scripts/UI/Overlays/PauseMenuOverlay.cpp) implements the full dimmed backdrop + portrait-adaptive card (`"PAUSED"`, live context subtitle `"Sanctuary Hub | Slot N"` or `"Night Survival | Wave X | MM:SS"`), vertical focus wrap-around across `Resume`, `Save Game`, `Load Game`, `Settings`, `Return to Sanctuary` (`AlphaRunScene`-only with 3-button `Save & Return` / `Abandon Run` / `Cancel` [`ConfirmModalOverlay`](../Sandbox/src/Scripts/UI/Overlays/ConfirmModalOverlay.cpp)), `Return to Main Menu`, and `Exit to Desktop`, plus leak-free resume trigger clearing via `Input::ConsumePendingActionTriggersThisFrame()`.
- **Specification:**
  - Full-screen dimmed backdrop (`IgnoreSafeArea = true`, `ZOrder = 240`, alpha `0.72`) + centered card (`ZOrder = 241`) displaying `"PAUSED"` and context subtitle (`"Sanctuary Hub · Slot N"` or `"Night Survival · Wave X · MM:SS"`), wired with vertical focus wrap-around:
    1. **Resume** — pops `PauseMenuOverlay`, resuming simulation, input, and audio.
    2. **Save Game** — calls `RunSessionManager::Get().SaveCurrentGame(scene)` (or opens `SaveLoadMenuOverlay(Save)` when choosing slots in Hub) and shows `ToastNotificationOverlay`.
    3. **Load Game** — pushes `SaveLoadMenuOverlay(Load)` onto `MenuOverlayStack` (prompts confirmation if unsaved progress exists).
    4. **Settings** — pushes shared `SettingsMenuOverlay` onto `MenuOverlayStack`.
    5. **Return to Sanctuary** *(shown only when inside `AlphaRunScene`)* — opens `ConfirmModalOverlay` with `"Save & Return"` / `"Abandon Run"` / `"Cancel"` flow.
    6. **Return to Main Menu** — opens `ConfirmModalOverlay("Save before returning to Main Menu?")` → resets pause stack & transitions to `StartMenuScene`.
    7. **Exit to Desktop** — opens `ConfirmModalOverlay("Save and exit game?")` → flushes settings/save & invokes `OnQuitRequested` / `Application::Get().Close()`.
- **Acceptance Criteria:**
  - Every Pause Menu button works identically via Mouse, Keyboard-Only, and Gamepad, and resuming never leaks a spurious melee swing or dodge on the resume frame.

#### `PAU-03` — Focus-Loss Auto-Pause, Transition Safety & Menu/Save GTest Suite
- **Status:** `DONE` | **Priority:** `P1` | **Dependencies:** `MNU-02`, `PAU-02`
- **Current State:** `Window.cpp` tracks focus & minimize transitions (`SDL_EVENT_WINDOW_FOCUS_LOST`/`GAINED`, `SDL_EVENT_WINDOW_MINIMIZED`) via `Input::NotifyWindowFocusLost()`, `UserSettingsData::PauseOnFocusLoss` + `SettingsMenuOverlay` toggle persist global focus-loss policy, `SceneManager` unload hooks guarantee `MenuOverlayStack::ClearAllForScene()` & `SimulationPauseStack::Reset()` on transitions/unloads, and `MenuAndSaveLifecycleTests.cpp` + `SaveManagerTests.cpp` verify the full lifecycle across `Debug`/`Release` and `ENGINE_BUILD_EDITOR=ON`/`OFF`.
- **Specification:**
  1. **Window Focus-Loss Auto-Pause:** Optionally open `PauseMenuOverlay` automatically when `SDL_EVENT_WINDOW_FOCUS_LOST` or `SDL_EVENT_WINDOW_MINIMIZED` fires during active gameplay (non-editor runtime), preventing unfair deaths when alt-tabbing.
  2. **Transition Safety:** Guarantee `MenuOverlayStack::Clear()` and `SimulationPauseStack::Reset()` run on scene unload/transition so `TimeScale` and `Input::IsGameplayInputBlocked()` can never get stuck.
  3. **Automated GoogleTest Suites (`Tests/src/Sandbox/MenuAndSaveLifecycleTests.cpp` & `Tests/src/Data/SaveManagerTests.cpp`):**
     - `UserSettings` separation & JSON/CRC32 round-trip across slots.
     - `SaveSlotMetadata` listing (empty, valid, `.bak` recovery, corrupt).
     - `ActiveRunSnapshot` Schema v2 capture → save → reload → restore parity (seed, HP, fuel, wood, branches, deployables) + v1 backward compatibility.
     - Start Menu button state matrix (`0` saves vs `>= 1` saves), `Continue` routing (Hub vs Active Run), `New Game` overwrite confirmation, and `Delete` slot.
     - Pause Menu precedence (`RadialWheel` vs `Pause` vs `BranchDraft`), ref-counted `SimulationPauseStack` + `Input::IsGameplayInputBlocked()` + audio bus pause/resume symmetry, and zero stuck pause across `ReturnToStartMenu()`.
- **Acceptance Criteria:**
  - `EngineTests` builds with `0` warnings and passes 100% of new and existing tests in Debug and Release (`ENGINE_BUILD_EDITOR=ON` and `OFF`).

---

## 6. Recommended Implementation Order (4 Waves)

| Wave | Features | Milestone Deliverable |
| :---: | :--- | :--- |
| **Wave 1 — Foundations** | `UIX-05`, `UIX-06`, `SAV-03` | Visible BMFont UI labels, vertical/stick focus nav, `MenuOverlayStack`, global `user_settings.json`, and `SaveSlotMetadata` API. |
| **Wave 2 — Full Save System** | `SAV-04`, `SAV-05`, `UIX-07`, `SAV-06` | Mid-run `ActiveRunSnapshot`, complete `NewGame`/`Continue`/`Load`/`Save`/`Delete` API, shared `SettingsMenuOverlay`, `ConfirmModalOverlay`, `Toast`, and `SaveLoadMenuOverlay`. |
| **Wave 3 — Start Menu & Pause Menu** | `MNU-01`, `MNU-02`, `PAU-01`, `PAU-02`, `SAV-07` | Standalone `StartMenuScene`, full Start Menu, in-game `PauseMenuOverlay` with Time/Input/Audio freeze, autosaves, and clean PIE-safe exit. |
| **Wave 4 — Polish & Verification** | `MNU-03`, `PAU-03` | Diorama backdrop polish, dynamic device prompt footer, UI foley, focus-loss auto-pause, and full GTest regression suite. |
