# Scalable UI Canvas, 9-Slice/Radial Widgets, BMFont, Minimap & Drop Wheel Manual (`DOC-07`)

> **Scope:** Resolution-independent anchored UI, portrait/mobile adaptation, 9-slice/fill/radial widgets, directional focus graphs, BMFont UTF-8 typography, tactical slow-mo drop wheel, and toroidal fog-of-war minimap.  
> **Key Headers:** [UICanvas.h](../../Engine/include/Engine/UI/Widgets/UICanvas.h) · [UIPanel.h](../../Engine/include/Engine/UI/Widgets/UIPanel.h) · [UILabel.h](../../Engine/include/Engine/UI/Widgets/UILabel.h) · [UIButtonComponent.h](../../Engine/include/Engine/UI/Widgets/UIButtonComponent.h) · [Font.h](../../Engine/include/Engine/UI/Font.h) · [UIRadialWheelComponent.h](../../Engine/include/Engine/UI/Widgets/UIRadialWheelComponent.h) · [MinimapFogSystem.h](../../Engine/include/Engine/UI/MinimapFogSystem.h) · [UIMinimapComponent.h](../../Engine/include/Engine/UI/Widgets/UIMinimapComponent.h) · [PerspectiveCamera.h](../../Engine/include/Engine/Renderer/Cameras/PerspectiveCamera.h)  
> **Verification Suites:** [UICanvasTests.cpp](../../Tests/src/UI/UICanvasTests.cpp) · [UIWidgetsTests.cpp](../../Tests/src/UI/UIWidgetsTests.cpp) · [UIHUDTests.cpp](../../Tests/src/UI/UIHUDTests.cpp) · [FontBMFontTests.cpp](../../Tests/src/UI/FontBMFontTests.cpp) · [ViewportAspectSimulatorTests.cpp](../../Tests/src/Renderer/ViewportAspectSimulatorTests.cpp)  
> **Back to:** [Master Architecture & Life of a Frame](../README.md)

---

## 1. `UICanvas` Scaling, Anchors, Safe-Area & `PerspectiveCamera` FOV (`UIX-01`, `CAM-01`)

### 1.1 DPI Scale & 9-Point Anchoring ([UICanvas.h](../../Engine/include/Engine/UI/Widgets/UICanvas.h))
- **Reference Resolutions:** `ReferenceLandscape = { 1920, 1080 }` and `ReferencePortrait = { 1080, 1920 }`.
- **Scale Factor:** `UICanvas::ComputeScaleFactor(viewportW, viewportH)` scales reference UI units proportionally without horizontal overflow across `16:9`, `4:3`, `9:16`, and `9:20` viewports.
- **Anchors & Portrait Reflow (`UIRectTransform`):**
  - Supports 9 `UIAnchor` presets (`BottomLeft`, `BottomCenter`, `BottomRight`, `MiddleLeft`, `Center`, `MiddleRight`, `TopLeft`, `TopCenter`, `TopRight`) with normalized `Pivot` (`{0, 1}` top-left default) and `ZOrder` sorting.
  - When `UsePortraitOverride == true` and aspect `< 1.0`, `ResolveScreenRect()` switches to `PortraitAnchorOverride`.
- **5% Safe-Area Inset:** `SafeAreaMarginRatio = 0.05f` insets anchored bounds on all 4 edges for mobile notches/bezels; full-screen overlays (e.g., Ash Frenzy crimson vignette) opt out via `IgnoreSafeArea = true`.
- **World Projection:** `WorldToScreenPixels()` and `WorldToCanvasPosition()` project 3D entity coordinates into canvas space for floating interaction prompts and health bars.

### 1.2 `PerspectiveCamera` Hor+ / Vert+ FOV (`CAM-01`)
`PerspectiveCamera` ([PerspectiveCamera.h](../../Engine/include/Engine/Renderer/Cameras/PerspectiveCamera.h)) exposes `FOVAdaptationMode::LandscapeVert_PortraitHorz`, locking vertical FOV in landscape (`16:9`) while locking horizontal FOV (`PortraitHorizontalFOVDegrees`) in portrait (`9:16` / `10:16`) so surrounding enemies remain visible on narrow screens.

---

## 2. `UIPanel` Render Modes (`UIX-02`) & `UIButtonComponent` Focus Graph

### 2.1 `UIPanel` (`UIRenderMode` in [UIPanel.h](../../Engine/include/Engine/UI/Widgets/UIPanel.h))

| Mode | Geometry Output | Primary Use Case |
| :--- | :--- | :--- |
| `StretchQuad` | Single textured or solid quad | Backgrounds, icons, screen fades |
| `NineSlice` | 9 quads preserving unscaled pixel borders (`nineSliceBordersPx`) | Dialog frames, cards, buttons |
| `HorizontalFill` | Clipped width & `UV.x` by `fillAmount` (`[0..1]`) | Health & XP bars |
| `VerticalFill` | Clipped height & `UV.y` by `fillAmount` (`[0..1]`) | Liquid fire Torch Vessel gauge |
| `RadialSweepCW` | Clockwise triangle-fan polar clip (`[0..2π * fillAmount]`) | Rune cooldown sockets |

### 2.2 `UIButtonComponent` Focus Navigation ([UIButtonComponent.h](../../Engine/include/Engine/UI/Widgets/UIButtonComponent.h))
- Tracks `ButtonState` (`Normal`, `Hovered`, `Pressed`, `Disabled`) and modulates sibling `UIPanel::color` when `AutoTintPanel == true` (including warm amber `FocusedTint`).
- Supports explicit 4-way UUID links (`Up/Down/Left/RightNeighborUUID`) traversed via `NavigateFocus(UIFocusDirection, scene)` and activated via `SubmitActiveFocus()` (with single-frame cascade guards and `Prefab` UUID remapping).
- Consumes `SDL_BUTTON_LEFT` via `Input::ConsumeMouseButton()` on press so HUD clicks never bleed into melee swings.

---

## 3. `Font` BMFont Parser & `UILabel` (`UIX-03`)

`Font` ([Font.h](../../Engine/include/Engine/UI/Font.h)) and `UILabel` ([UILabel.h](../../Engine/include/Engine/UI/Widgets/UILabel.h)) render crisp bitmap typography:
- **AngelCode `.fnt` Loader:** Parses `info`, `common` (`lineHeight`, `base`), `page`, `char id=...`, and `kerning first=...` records.
- **UTF-8, Kerning & Word Wrap:** Decodes multi-byte UTF-8 strings into `uint32_t` codepoints, applies pairwise `GetKerning(prev, curr)`, and computes aligned/wrapped glyph quads via `ComputeLayout(utf8Text, startPos, scale, maxWrapWidth, TextAlignH)`.
- **Styling:** `UILabel` caches layout results and supports drop-shadow/outline offsets rendered deterministically in `RenderPassScreenUI()`.

---

## 4. `UIRadialWheelComponent` & `MinimapFogSystem` (`UIX-04`)

### 4.1 `UIRadialWheelComponent` ([UIRadialWheelComponent.h](../../Engine/include/Engine/UI/Widgets/UIRadialWheelComponent.h))
- **Tactical Slow-Mo & Modal Gate:** `Open()` saves `PreviousTimeScale`, sets `Time::SetTimeScale(SlowMoTimeScale)` (`0.15f`), and engages `Input::SetGameplayInputBlocked(true)`; `Close()` restores time and unblocks gameplay (also guaranteed on `OnDisable`, `OnPoolRelease`, `OnDestroy`, and destructor).
- **4-Quadrant Deployable Selector:** Maps Top (`0`: `SplinterBarricade`), Right (`1`: `FlarePeg`), Bottom (`2`: `Thumper`), and Left (`3`: `TarSiphon`) with affordability tinting against `AvailableWood`.
- **Multi-Scheme Selection:** Accepts `Input::GetGamepadStick()` (radial deadzone + stick-release confirm), D-Pad / `1–4` hotkeys, `WASD`/Arrows + `Space`/`Enter`, and mouse delta (`LMB` consumes click).

### 4.2 `MinimapFogSystem` & `UIMinimapComponent` ([MinimapFogSystem.h](../../Engine/include/Engine/UI/MinimapFogSystem.h), [UIMinimapComponent.h](../../Engine/include/Engine/UI/Widgets/UIMinimapComponent.h))

```mermaid
flowchart LR
    Scene["Scene Lights & Registered POIs"] -->|"UpdateFromScene(viewerWorldXZ)"| Fog["256x256 Toroidal Grid (1.5m/texel = 384m)"]
    Fog -->|"256x256 Vignette LUT + Discovered (89) + LiveLit"| Tex["RGBA Minimap Texture"]
    POIs["Braziers / Shrines / Flares"] -->|"Rim Clamp [-1..1]"| UIM["UIMinimapComponent::GenerateQuads()"]
    Tex --> UIM
```

- **Toroidal Rolling Window:** `256 × 256` texels at `TexelWorldSize = 1.5f` (`WorldDiameter = 384.0m`, `WorldRadius = 192.0m`). `GridToToroidalTexel()` wraps coordinates modulo `256` so scrolling across infinite terrain requires zero full-map reallocations.
- **Fog Channels & `OPT-01` LUT:** `ToroidalCell` tracks `BiomeColorID`, persistent `Discovered` (`kDiscoveredAlphaByte = 89` / `0.35` dim fog), and `LiveLit`, masked by a precomputed `256×256` circular vignette LUT.
- **POI Pin Rim Clamping:** `MinimapPOIPin` entries outside the circular radius clamp smoothly onto the minimap rim (`IsClampedToRim = true`) so distant Sanctuary braziers and shrines remain navigable.
