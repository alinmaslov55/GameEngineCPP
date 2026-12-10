#include <gtest/gtest.h>
#include "Engine/Core/Time.h"
#include "Engine/Core/Input/Input.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"

#include <cmath>
#include <filesystem>

namespace {

class ScopedInputSession {
public:
    ScopedInputSession() { Engine::Input::Init(); }
    ~ScopedInputSession() { Engine::Input::Shutdown(); }
};

TEST(TimeTest, InitializationAndUpdate) {
    Engine::Time::Init();
    EXPECT_GE(Engine::Time::GetDeltaTime(), 0.0f);
    EXPECT_GE(Engine::Time::GetTotalTime(), 0.0f);

    Engine::Time::Update();
    EXPECT_GE(Engine::Time::GetDeltaTime(), 0.0f);
    EXPECT_GE(Engine::Time::GetTotalTime(), 0.0f);
}

TEST(InputTest, DefaultStateQueries) {
    ScopedInputSession input;
    Engine::Input::Update();

    // Query keyboard, mouse, and gamepad without crashing
    bool keyState = Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE);
    (void)keyState;

    bool mouseState = Engine::Input::IsMouseButtonPressed(1);
    (void)mouseState;

    glm::vec2 mousePos = Engine::Input::GetMousePosition();
    (void)mousePos;

    bool gamepadConnected = Engine::Input::IsGamepadConnected();
    (void)gamepadConnected;

    bool btnState = Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH);
    (void)btnState;

    float axis = Engine::Input::GetGamepadAxis(SDL_GAMEPAD_AXIS_LEFTX);
    EXPECT_GE(axis, -1.0f);
    EXPECT_LE(axis, 1.0f);

    SUCCEED();
}

TEST(InputTest, EdgeTransitionsKeyMouseAndGamepad) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    // Frame 0: Held = false
    EXPECT_FALSE(Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustReleased(SDL_SCANCODE_SPACE));

    EXPECT_FALSE(Engine::Input::IsMouseButtonPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT));

    EXPECT_FALSE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));

    // Frame 1: Held = false -> JustPressed = true
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_SPACE, true);
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, true);
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, true);

    EXPECT_TRUE(Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE));
    EXPECT_TRUE(Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustReleased(SDL_SCANCODE_SPACE));

    EXPECT_TRUE(Engine::Input::IsMouseButtonPressed(SDL_BUTTON_LEFT));
    EXPECT_TRUE(Engine::Input::IsMouseButtonJustPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT));

    EXPECT_TRUE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_TRUE(Engine::Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));

    // Frame 2: Held = true (JustPressed clears, still pressed)
    Engine::Input::BeginFrame();

    EXPECT_TRUE(Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustReleased(SDL_SCANCODE_SPACE));

    EXPECT_TRUE(Engine::Input::IsMouseButtonPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT));

    EXPECT_TRUE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));

    // Frame 3: JustReleased = true
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_SPACE, false);
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, false);
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, false);

    EXPECT_FALSE(Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE));
    EXPECT_TRUE(Engine::Input::IsKeyJustReleased(SDL_SCANCODE_SPACE));

    EXPECT_FALSE(Engine::Input::IsMouseButtonPressed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsMouseButtonJustPressed(SDL_BUTTON_LEFT));
    EXPECT_TRUE(Engine::Input::IsMouseButtonJustReleased(SDL_BUTTON_LEFT));

    EXPECT_FALSE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_TRUE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));

    // Frame 4: Returned to idle
    Engine::Input::BeginFrame();
    EXPECT_FALSE(Engine::Input::IsKeyPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustPressed(SDL_SCANCODE_SPACE));
    EXPECT_FALSE(Engine::Input::IsKeyJustReleased(SDL_SCANCODE_SPACE));
}

TEST(InputTest, MouseScrollAccumulationAndReset) {
    ScopedInputSession input;

    Engine::Input::BeginFrame();
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaX(), 0.0f);
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaY(), 0.0f);

    Engine::Input::OnMouseWheel(0.25f, 1.0f);
    Engine::Input::OnMouseWheel(-0.50f, 1.5f);
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaX(), -0.25f);
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaY(), 2.5f);

    Engine::Input::BeginFrame();
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaX(), 0.0f);
    EXPECT_FLOAT_EQ(Engine::Input::GetMouseScrollDeltaY(), 0.0f);
}

TEST(InputTest, ActiveDeviceAutoSwitching) {
    ScopedInputSession input;
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);

    // Small axis drift should not steal focus from KeyboardMouse
    Engine::Input::OnGamepadAxisEvent(SDL_GAMEPAD_AXIS_LEFTX, 0.12f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);

    // Meaningful stick deflection switches to Gamepad
    Engine::Input::OnGamepadAxisEvent(SDL_GAMEPAD_AXIS_LEFTX, 0.60f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::Gamepad);

    // Tiny mouse jitter should not fight Gamepad mode
    Engine::Input::OnMouseMotionEvent(0.5f, 0.5f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::Gamepad);

    // Intentional mouse movement (> 25px) switches back to KeyboardMouse
    Engine::Input::OnMouseMotionEvent(20.0f, 10.0f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);

    // Gamepad button switches to Gamepad, wheel scroll switches back to KeyboardMouse
    Engine::Input::OnGamepadButtonEvent(true);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::Gamepad);

    Engine::Input::OnMouseWheel(0.0f, -1.0f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);
}

TEST(InputTest, RadialDeadzoneMathAndContinuity) {
    constexpr float kDeadzone = 0.20f;

    // Inside deadzone (including diagonal where m = sqrt(0.12^2 + 0.12^2) ~ 0.1697 < 0.20)
    const glm::vec2 zeroCenter = Engine::Input::ApplyRadialDeadzone({ 0.0f, 0.0f }, kDeadzone);
    EXPECT_FLOAT_EQ(zeroCenter.x, 0.0f);
    EXPECT_FLOAT_EQ(zeroCenter.y, 0.0f);

    const glm::vec2 insideDiag = Engine::Input::ApplyRadialDeadzone({ 0.12f, 0.12f }, kDeadzone);
    EXPECT_FLOAT_EQ(insideDiag.x, 0.0f);
    EXPECT_FLOAT_EQ(insideDiag.y, 0.0f);

    // C0 continuity right across deadzone boundary
    const glm::vec2 justOutside = Engine::Input::ApplyRadialDeadzone({ 0.2008f, 0.0f }, kDeadzone);
    EXPECT_NEAR(justOutside.x, 0.001f, 1e-4f);
    EXPECT_FLOAT_EQ(justOutside.y, 0.0f);

    // 45-degree diagonal preservation (no cardinal snapping!)
    const glm::vec2 midDiag = Engine::Input::ApplyRadialDeadzone({ 0.5f, 0.5f }, kDeadzone);
    const float rawMag = std::sqrt(0.5f * 0.5f + 0.5f * 0.5f);
    const float expectedMag = (rawMag - kDeadzone) / (1.0f - kDeadzone);
    const float actualMag = std::sqrt(midDiag.x * midDiag.x + midDiag.y * midDiag.y);
    EXPECT_NEAR(midDiag.x, midDiag.y, 1e-5f);
    EXPECT_NEAR(actualMag, expectedMag, 1e-5f);

    // Saturated corner clamps cleanly to unit circle
    const glm::vec2 corner = Engine::Input::ApplyRadialDeadzone({ 1.0f, 1.0f }, kDeadzone);
    const float cornerMag = std::sqrt(corner.x * corner.x + corner.y * corner.y);
    EXPECT_NEAR(cornerMag, 1.0f, 1e-5f);
    EXPECT_NEAR(corner.x, corner.y, 1e-5f);

    // Edge boundary guard deadzone >= 1.0f
    const glm::vec2 blocked = Engine::Input::ApplyRadialDeadzone({ 1.0f, 0.0f }, 1.0f);
    EXPECT_FLOAT_EQ(blocked.x, 0.0f);
    EXPECT_FLOAT_EQ(blocked.y, 0.0f);

    // GetMoveVector diagonal WASD normalization + radial stick locomotion
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_W, true);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, true);

    const glm::vec2 wasdDiag = Engine::Input::GetMoveVector(kDeadzone);
    EXPECT_NEAR(wasdDiag.x, std::sqrt(0.5f), 1e-5f);
    EXPECT_NEAR(wasdDiag.y, std::sqrt(0.5f), 1e-5f);

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_W, false);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, false);
    // In SDL gamepad coordinates, Left Stick up is negative Y
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTX, 0.5f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTY, -0.5f);

    const glm::vec2 stickDiag = Engine::Input::GetMoveVector(kDeadzone);
    const glm::vec2 expectedDiag = Engine::Input::ApplyRadialDeadzone({ 0.50f, 0.50f }, std::min(kDeadzone, 0.15f), 0.92f, 1.6f);
    EXPECT_NEAR(stickDiag.x, expectedDiag.x, 1e-5f);
    EXPECT_NEAR(stickDiag.y, expectedDiag.y, 1e-5f);
}

TEST(InputTest, ActionBindingsMultiInputAndTriggerEdges) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    Engine::ActionBinding heavyAttack;
    heavyAttack.PrimaryKey = SDL_SCANCODE_K;
    heavyAttack.SecondaryKey = SDL_SCANCODE_LCTRL;
    heavyAttack.MouseButton = SDL_BUTTON_RIGHT;
    heavyAttack.PadButton = SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
    heavyAttack.PadTriggerAxis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    Engine::Input::BindAction("HeavyAttack", heavyAttack);

    // Overlapping key hold transfer: press K -> press LCTRL -> release K -> release LCTRL
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_K, true);
    EXPECT_TRUE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_LCTRL, true);
    EXPECT_TRUE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("HeavyAttack"));
    EXPECT_FALSE(Engine::Input::IsActionJustReleased("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_K, false);
    EXPECT_TRUE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_FALSE(Engine::Input::IsActionJustReleased("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_LCTRL, false);
    EXPECT_FALSE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_TRUE(Engine::Input::IsActionJustReleased("HeavyAttack"));

    // Analog trigger threshold (> 0.5f)
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.40f);
    EXPECT_FALSE(Engine::Input::IsActionPressed("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.55f);
    EXPECT_TRUE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.90f);
    EXPECT_TRUE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("HeavyAttack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.30f);
    EXPECT_FALSE(Engine::Input::IsActionPressed("HeavyAttack"));
    EXPECT_TRUE(Engine::Input::IsActionJustReleased("HeavyAttack"));
}

TEST(InputTest, ActionBindingJsonRoundTrip) {
    ScopedInputSession input;
    Engine::Input::ClearActions();

    Engine::ActionBinding dodge;
    dodge.PrimaryKey = SDL_SCANCODE_LSHIFT;
    dodge.SecondaryKey = SDL_SCANCODE_SPACE;
    dodge.MouseButton = SDL_BUTTON_X1;
    dodge.PadButton = SDL_GAMEPAD_BUTTON_EAST;
    dodge.PadTriggerAxis = SDL_GAMEPAD_AXIS_LEFT_TRIGGER;

    Engine::ActionBinding heavy;
    heavy.PrimaryKey = SDL_SCANCODE_F;
    heavy.MouseButton = SDL_BUTTON_RIGHT;
    heavy.PadTriggerAxis = SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;

    Engine::Input::BindAction("Dodge", dodge);
    Engine::Input::BindAction("Heavy", heavy);

    const std::string jsonPayload = Engine::Input::SerializeBindingsToString();
    EXPECT_FALSE(jsonPayload.empty());

    // Malformed JSON must fail cleanly without erasing valid bindings
    EXPECT_FALSE(Engine::Input::DeserializeBindingsFromString("{ not valid json"));
    ASSERT_NE(Engine::Input::GetActionBinding("Dodge"), nullptr);

    // Full string round-trip
    Engine::Input::ClearActions();
    EXPECT_EQ(Engine::Input::GetActionBinding("Dodge"), nullptr);
    ASSERT_TRUE(Engine::Input::DeserializeBindingsFromString(jsonPayload));

    const Engine::ActionBinding* loadedDodge = Engine::Input::GetActionBinding("Dodge");
    const Engine::ActionBinding* loadedHeavy = Engine::Input::GetActionBinding("Heavy");
    ASSERT_NE(loadedDodge, nullptr);
    ASSERT_NE(loadedHeavy, nullptr);
    EXPECT_EQ(*loadedDodge, dodge);
    EXPECT_EQ(*loadedHeavy, heavy);

    // File round-trip in isolated OS temp directory
    const std::filesystem::path tempPath =
        std::filesystem::temp_directory_path() / "inp01_bindings_roundtrip_test.json";
    std::filesystem::remove(tempPath);

    ASSERT_TRUE(Engine::Input::SaveBindingsToFile(tempPath.string()));
    Engine::Input::ClearActions();
    ASSERT_TRUE(Engine::Input::LoadBindingsFromFile(tempPath.string()));

    ASSERT_NE(Engine::Input::GetActionBinding("Dodge"), nullptr);
    EXPECT_EQ(*Engine::Input::GetActionBinding("Dodge"), dodge);

    std::filesystem::remove(tempPath);
}

TEST(InputTest, MouseGroundHitXZViewportCenter16x9And9x16) {
    ScopedInputSession input;

    // 0. Uninitialized zero-sized viewport must return false safely
    glm::vec2 hitXZ{ 0.0f };
    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 6.5f, 0.0f, 7.0f });
    cam.SetDistance(15.0f);
    cam.SetPitchDegrees(40.0f);
    cam.SetYawDegrees(0.0f);

    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 0.0f, 0.0f });
    EXPECT_FALSE(Engine::Input::GetMouseGroundHitXZ(cam, 0.0f, hitXZ));

    // 1. 16:9 Landscape Standalone viewport center (1920/2, 1080/2) -> FocalPoint.xz within 1e-4m
    cam.SetAspectRatio(1920.0f / 1080.0f);
    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 1920.0f, 1080.0f });
    Engine::Input::SetMousePositionForTesting({ 960.0f, 540.0f });
    ASSERT_TRUE(Engine::Input::GetMouseGroundHitXZ(cam, 0.0f, hitXZ));
    EXPECT_NEAR(hitXZ.x, cam.GetFocalPoint().x, 1e-4f);
    EXPECT_NEAR(hitXZ.y, cam.GetFocalPoint().z, 1e-4f);

    // Offset right of center lands East (+X), top half lands North (-Z)
    Engine::Input::SetMousePositionForTesting({ 1440.0f, 270.0f });
    ASSERT_TRUE(Engine::Input::GetMouseGroundHitXZ(cam, 0.0f, hitXZ));
    EXPECT_GT(hitXZ.x, cam.GetFocalPoint().x);
    EXPECT_LT(hitXZ.y, cam.GetFocalPoint().z);

    // 2. 9:16 Portrait Docked Sub-Viewport center (topLeft + (W/2, H/2)) -> FocalPoint.xz within 1e-4m
    cam.SetAspectRatio(1080.0f / 1920.0f);
    const glm::vec2 dockedOrigin{ 284.0f, 48.0f };
    const glm::vec2 dockedSize{ 540.0f, 960.0f };
    Engine::Input::SetViewportRect(dockedOrigin, dockedSize);
    Engine::Input::SetMousePositionForTesting(dockedOrigin + dockedSize * 0.5f);
    ASSERT_TRUE(Engine::Input::GetMouseGroundHitXZ(cam, 0.0f, hitXZ));
    EXPECT_NEAR(hitXZ.x, cam.GetFocalPoint().x, 1e-4f);
    EXPECT_NEAR(hitXZ.y, cam.GetFocalPoint().z, 1e-4f);

    // ScreenToViewportNDC maps top-left to (-1, +1) and bottom-right to (+1, -1)
    glm::vec2 ndc{ 0.0f };
    ASSERT_TRUE(Engine::Input::ScreenToViewportNDC(dockedOrigin, ndc));
    EXPECT_NEAR(ndc.x, -1.0f, 1e-5f);
    EXPECT_NEAR(ndc.y,  1.0f, 1e-5f);

    ASSERT_TRUE(Engine::Input::ScreenToViewportNDC(dockedOrigin + dockedSize, ndc));
    EXPECT_NEAR(ndc.x,  1.0f, 1e-5f);
    EXPECT_NEAR(ndc.y, -1.0f, 1e-5f);
}

TEST(InputTest, ResolveAimDirectionXZKeyboardMouseAndGamepadParity) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 10.0f, 0.0f, 10.0f });
    cam.SetDistance(15.0f);
    cam.SetPitchDegrees(40.0f);
    cam.SetYawDegrees(0.0f);

    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 1920.0f, 1080.0f });
    const glm::vec2 charXZ{ 10.0f, 10.0f };
    const glm::vec2 fallback{ 0.0f, 1.0f };

    // 1. KeyboardMouse: mouse placed East of viewport center -> aim points (+X, 0)
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::KeyboardMouse);
    Engine::Input::SetMousePositionForTesting({ 1440.0f, 540.0f });
    glm::vec2 aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(glm::length(aimXZ), 1.0f, 1e-4f);
    EXPECT_GT(aimXZ.x, 0.99f);
    EXPECT_NEAR(aimXZ.y, 0.0f, 0.05f);

    // Cursor directly over character feet at center -> cleanly falls back to normalized fallback
    Engine::Input::SetMousePositionForTesting({ 960.0f, 540.0f });
    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(aimXZ.x, fallback.x, 1e-5f);
    EXPECT_NEAR(aimXZ.y, fallback.y, 1e-5f);

    // 2. Gamepad: Right Stick dominates Left Stick when pushed outside deadzone
    Engine::Input::BeginFrame();
    Engine::Input::SetActiveDeviceModeForTesting(Engine::InputDeviceMode::Gamepad);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTX, -1.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTY, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTY, -0.8f); // Stick UP -> camera ForwardXZ (-Z)

    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(aimXZ.x, 0.0f, 1e-4f);
    EXPECT_NEAR(aimXZ.y, -1.0f, 1e-4f);

    // Right Stick inside deadzone -> after hold expiry, falls back to Left Stick (-X West)
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 0.05f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTY, -0.05f);
    Engine::Input::AdvanceDeviceIdleTimers(0.45f);
    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(aimXZ.x, -1.0f, 1e-4f);
    EXPECT_NEAR(aimXZ.y, 0.0f, 1e-4f);

    // Orbiting camera Yaw to 90 deg projects Right Stick UP (+ForwardXZ) along +X world East
    cam.SetYawDegrees(90.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTY, -0.9f);
    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(aimXZ.x, 1.0f, 1e-4f);
    EXPECT_NEAR(aimXZ.y, 0.0f, 1e-4f);

    // Both sticks neutral -> after hold expiry, falls back to normalized fallback
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTX, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTY, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTY, 0.0f);
    Engine::Input::AdvanceDeviceIdleTimers(0.45f);
    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, fallback);
    EXPECT_NEAR(aimXZ.x, fallback.x, 1e-5f);
    EXPECT_NEAR(aimXZ.y, fallback.y, 1e-5f);

    // Disconnected gamepad in Gamepad mode falls back cleanly
    Engine::Input::SetGamepadConnectedForTesting(false);
    aimXZ = Engine::Input::ResolveAimDirectionXZ(cam, charXZ, { 2.0f, 0.0f });
    EXPECT_NEAR(aimXZ.x, 1.0f, 1e-5f);
    EXPECT_NEAR(aimXZ.y, 0.0f, 1e-5f);
}

TEST(InputTest, GamepadRumbleClampingAndDisconnectedNoOp) {
    ScopedInputSession input;

    float low = -1.0f;
    float high = -1.0f;
    uint32_t dur = 999u;
    uint32_t calls = 999u;

    // Disconnected gamepad: safe no-op
    Engine::Input::TriggerGamepadRumble(0.75f, 0.50f, 150u);
    Engine::Input::GetLastRumbleForTesting(low, high, dur, calls);
    EXPECT_EQ(calls, 0u);

    // Connected gamepad: values clamp cleanly to [0.0f, 1.0f]
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::TriggerGamepadRumble(-0.4f, 1.8f, 220u);
    Engine::Input::GetLastRumbleForTesting(low, high, dur, calls);
    EXPECT_EQ(calls, 1u);
    EXPECT_FLOAT_EQ(low, 0.0f);
    EXPECT_FLOAT_EQ(high, 1.0f);
    EXPECT_EQ(dur, 220u);

    // Zero stop call propagates cleanly
    Engine::Input::TriggerGamepadRumble(0.0f, 0.0f, 0u);
    Engine::Input::GetLastRumbleForTesting(low, high, dur, calls);
    EXPECT_EQ(calls, 2u);
    EXPECT_FLOAT_EQ(low, 0.0f);
    EXPECT_FLOAT_EQ(high, 0.0f);
    EXPECT_EQ(dur, 0u);
}

TEST(InputSystemTest, NormalizeGamepadAxisClampsExtremes) {
    EXPECT_FLOAT_EQ(Engine::Input::NormalizeGamepadAxis(-32768), -1.0f);
    EXPECT_FLOAT_EQ(Engine::Input::NormalizeGamepadAxis(-32767), -1.0f);
    EXPECT_FLOAT_EQ(Engine::Input::NormalizeGamepadAxis(0), 0.0f);
    EXPECT_NEAR(Engine::Input::NormalizeGamepadAxis(16384), 0.5f, 1e-3f);
    EXPECT_FLOAT_EQ(Engine::Input::NormalizeGamepadAxis(32767), 1.0f);
}

TEST(InputSystemTest, GamepadDisconnectFiresReleaseEdgeAndRevertsDeviceMode) {
    ScopedInputSession input;

    // 1. Connect gamepad and press South button
    Engine::Input::SetGamepadConnectedForTesting(true);
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, true);

    EXPECT_TRUE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::Gamepad);

    // 2. Disconnect gamepad on next frame while button is held
    Engine::Input::BeginFrame();
    Engine::Input::OnGamepadRemoved(9999); // Testing disconnect / unbind

    // Invariant: Button is no longer pressed, but release edge is preserved
    EXPECT_FALSE(Engine::Input::IsGamepadButtonPressed(SDL_GAMEPAD_BUTTON_SOUTH));
    EXPECT_TRUE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));
    // Invariant: Active device mode reverts to KeyboardMouse
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);

    // 3. Next frame: release edge has cleared
    Engine::Input::BeginFrame();
    EXPECT_FALSE(Engine::Input::IsGamepadButtonJustReleased(SDL_GAMEPAD_BUTTON_SOUTH));
}

TEST(InputActionMapTest, JsonScancodeFallbackAndOverflowSafety) {
    // 1. "primaryKey": 0 must NOT block "primaryKeyName": "Space"
    const std::string jsonWithZeroAndName = R"({
        "bindings": {
            "Jump": {
                "primaryKey": 0,
                "primaryKeyName": "Space",
                "secondaryKey": 0,
                "secondaryKeyName": "",
                "mouseButton": 0,
                "padButton": "South",
                "padTriggerAxis": ""
            }
        }
    })";

    Engine::InputActionMap map;
    ASSERT_TRUE(map.DeserializeFromString(jsonWithZeroAndName));
    const auto* jumpBinding = map.GetBinding("Jump");
    ASSERT_NE(jumpBinding, nullptr);
    EXPECT_EQ(jumpBinding->PrimaryKey, SDL_SCANCODE_SPACE);
    EXPECT_EQ(jumpBinding->PadButton, SDL_GAMEPAD_BUTTON_SOUTH);

    // 2. Overflow integer inputs (> 32-bit int) must not throw unhandled exception
    const std::string jsonWithOverflow = R"({
        "bindings": {
            "Attack": {
                "primaryKey": 999999999999999999,
                "primaryKeyName": "J",
                "secondaryKey": 0,
                "mouseButton": 999999999999999999,
                "padButton": 999999999999999999,
                "padTriggerAxis": 999999999999999999
            }
        }
    })";

    Engine::InputActionMap overflowMap;
    EXPECT_TRUE(overflowMap.DeserializeFromString(jsonWithOverflow));
    const auto* attackBinding = overflowMap.GetBinding("Attack");
    ASSERT_NE(attackBinding, nullptr);
    // Overflow numeric key fell back cleanly to primaryKeyName "J"
    EXPECT_EQ(attackBinding->PrimaryKey, SDL_SCANCODE_J);
    // Out-of-bounds mouse button and pad button sanitized to invalid / 0
    EXPECT_EQ(attackBinding->MouseButton, 0);
    EXPECT_EQ(attackBinding->PadButton, SDL_GAMEPAD_BUTTON_INVALID);
    EXPECT_EQ(attackBinding->PadTriggerAxis, SDL_GAMEPAD_AXIS_INVALID);
}

TEST(InputTest, GetMoveVectorSocdLastKeyWins) {
    ScopedInputSession input;

    // Hold D -> +1 on X
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, true);
    EXPECT_NEAR(Engine::Input::GetMoveVector().x, 1.0f, 1e-5f);

    // Press A while D is still held -> A wins (-1 on X)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_A, true);
    EXPECT_NEAR(Engine::Input::GetMoveVector().x, -1.0f, 1e-5f);

    // Release A while D is still held -> falls back to D (+1 on X)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_A, false);
    EXPECT_NEAR(Engine::Input::GetMoveVector().x, 1.0f, 1e-5f);

    // Vertical axis: Hold W (+1), press S (-1 wins), release S (+1 resumes)
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_D, false);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_W, true);
    EXPECT_NEAR(Engine::Input::GetMoveVector().y, 1.0f, 1e-5f);

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_S, true);
    EXPECT_NEAR(Engine::Input::GetMoveVector().y, -1.0f, 1e-5f);

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_S, false);
    EXPECT_NEAR(Engine::Input::GetMoveVector().y, 1.0f, 1e-5f);
}

TEST(InputTest, BindActionIfUnboundPreservesExistingAndGameplayGateToggles) {
    ScopedInputSession input;

    Engine::ActionBinding custom;
    custom.PrimaryKey = SDL_SCANCODE_V;
    Engine::Input::BindAction("Interact", custom);

    Engine::ActionBinding fallback;
    fallback.PrimaryKey = SDL_SCANCODE_E;
    Engine::Input::BindActionIfUnbound("Interact", fallback);

    const auto* bound = Engine::Input::GetActionBinding("Interact");
    ASSERT_NE(bound, nullptr);
    EXPECT_EQ(bound->PrimaryKey, SDL_SCANCODE_V);

    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
    Engine::Input::SetGameplayInputBlocked(true);
    EXPECT_TRUE(Engine::Input::IsGameplayInputBlocked());
    Engine::Input::SetGameplayInputBlocked(false);
    EXPECT_FALSE(Engine::Input::IsGameplayInputBlocked());
}

TEST(InputTest, ResolveAimDirectionXZCursorFootDeadzoneRetainsFallback) {
    ScopedInputSession input;

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 0.0f });
    cam.SetDistance(15.0f);
    cam.SetPitchDegrees(45.0f);
    cam.SetYawDegrees(0.0f);

    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 1280.0f, 720.0f });
    Engine::Input::SetMousePositionForTesting({ 640.0f, 360.0f }); // Hits (0, 0)

    const glm::vec2 fallback{ 0.0f, 1.0f };
    // Character at (0.1, 0.1) is within 0.35m of (0, 0) -> must return fallback
    const glm::vec2 inside = Engine::Input::ResolveAimDirectionXZ(cam, { 0.1f, 0.1f }, fallback);
    EXPECT_NEAR(inside.x, fallback.x, 1e-4f);
    EXPECT_NEAR(inside.y, fallback.y, 1e-4f);

    // Character at (2.0, 0.0) is outside 0.35m -> must aim toward (0, 0) = (-1, 0)
    const glm::vec2 outside = Engine::Input::ResolveAimDirectionXZ(cam, { 2.0f, 0.0f }, fallback);
    EXPECT_NEAR(outside.x, -1.0f, 1e-3f);
    EXPECT_NEAR(outside.y, 0.0f, 1e-3f);
}

TEST(InputTest, ConsumeMouseButtonBlocksActionAndResetsNextFrame) {
    ScopedInputSession input;

    Engine::Input::BindAction("Attack", {
        .MouseButton = SDL_BUTTON_LEFT
    });

    Engine::Input::BeginFrame();
    Engine::Input::SetMouseButtonStateForTesting(SDL_BUTTON_LEFT, true);
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("Attack"));
    EXPECT_FALSE(Engine::Input::IsMouseButtonConsumed(SDL_BUTTON_LEFT));

    Engine::Input::ConsumeMouseButton(SDL_BUTTON_LEFT);
    EXPECT_TRUE(Engine::Input::IsMouseButtonConsumed(SDL_BUTTON_LEFT));
    EXPECT_FALSE(Engine::Input::IsActionPressed("Attack"));
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("Attack"));

    Engine::Input::BeginFrame();
    EXPECT_FALSE(Engine::Input::IsMouseButtonConsumed(SDL_BUTTON_LEFT));
    EXPECT_TRUE(Engine::Input::IsActionPressed("Attack"));
}

TEST(InputTest, KeyboardOnlyModeAndMouseIdleFallback) {
    ScopedInputSession input;

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 0.0f });
    cam.SetDistance(15.0f);
    cam.SetPitchDegrees(45.0f);
    cam.SetYawDegrees(0.0f);
    Engine::Input::SetViewportRect({ 0.0f, 0.0f }, { 1280.0f, 720.0f });
    Engine::Input::SetMousePositionForTesting({ 1200.0f, 360.0f }); // Parked far right

    // Auto mode: keyboard activity + >1.25s idle transitions KeyboardMouse -> KeyboardOnly
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_W, true);
    Engine::Input::AdvanceDeviceIdleTimers(1.30f);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardOnly);

    // In KeyboardOnly, parked mouse is ignored and fallback (or arrow keys) is used
    const glm::vec2 fallback{ 0.0f, 1.0f };
    const glm::vec2 aim = Engine::Input::ResolveAimDirectionXZ(cam, { 0.0f, 0.0f }, fallback);
    EXPECT_NEAR(aim.x, fallback.x, 1e-4f);
    EXPECT_NEAR(aim.y, fallback.y, 1e-4f);

    // Mouse click switches back to KeyboardMouse
    Engine::Input::BeginFrame();
    Engine::Input::OnMouseButtonEvent(SDL_BUTTON_LEFT, true);
    EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::KeyboardMouse);
}

TEST(InputTest, RebindableMoveAimAndKeyboardPresetsRoundTrip) {
    ScopedInputSession input;

    Engine::Input::ApplyKeyboardLayoutPreset(Engine::KeyboardLayoutPreset::ClassicSingle);
    const auto* interact = Engine::Input::GetActionBinding("Interact");
    ASSERT_NE(interact, nullptr);
    EXPECT_EQ(interact->PrimaryKey, SDL_SCANCODE_L);

    // ClassicSingle binds both WASD and Arrow keys to Move*
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_RIGHT, true);
    EXPECT_NEAR(Engine::Input::GetMoveVector().x, 1.0f, 1e-5f);
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_RIGHT, false);

    // TwinStick binds Arrows to Aim*
    Engine::Input::ApplyKeyboardLayoutPreset(Engine::KeyboardLayoutPreset::TwinStick);
    const std::string json = Engine::Input::SerializeBindingsToString();
    Engine::Input::ClearActions();
    ASSERT_TRUE(Engine::Input::DeserializeBindingsFromString(json));

    const auto* aimUp = Engine::Input::GetActionBinding("AimUp");
    ASSERT_NE(aimUp, nullptr);
    EXPECT_EQ(aimUp->PrimaryKey, SDL_SCANCODE_UP);
}

TEST(InputTest, RightStickStickyAimHoldPreventsLeftStickSnapBack) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    Engine::PerspectiveCamera cam(32.0f, 16.0f / 9.0f, 0.1f, 250.0f);
    cam.SetFocalPoint({ 0.0f, 0.0f, 0.0f });
    cam.SetDistance(15.0f);
    cam.SetPitchDegrees(45.0f);
    cam.SetYawDegrees(0.0f);

    const glm::vec2 fallback{ 0.0f, 1.0f };

    // Kite left (LS = -1, 0) while aiming right (RS = +1, 0)
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_LEFTX, -1.0f);
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 1.0f);
    const glm::vec2 aimWhileRS = Engine::Input::ResolveAimDirectionXZ(cam, { 0.0f, 0.0f }, fallback);
    EXPECT_NEAR(aimWhileRS.x, 1.0f, 1e-3f);

    // Release RS briefly while LS stays left -> must hold right (+1, 0)
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f);
    Engine::Input::AdvanceDeviceIdleTimers(0.10f);
    const glm::vec2 aimHeld = Engine::Input::ResolveAimDirectionXZ(cam, { 0.0f, 0.0f }, fallback);
    EXPECT_NEAR(aimHeld.x, 1.0f, 1e-3f);

    // After >0.40s hold expiry, falls back to LS (-1, 0)
    Engine::Input::AdvanceDeviceIdleTimers(0.40f);
    const glm::vec2 aimExpired = Engine::Input::ResolveAimDirectionXZ(cam, { 0.0f, 0.0f }, fallback);
    EXPECT_NEAR(aimExpired.x, -1.0f, 1e-3f);
}

TEST(InputTest, TwinStickGamepadLayoutRTAndRBWithFaceFallbacks) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    // RT triggers Attack; X also triggers Attack
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.75f);
    EXPECT_TRUE(Engine::Input::IsActionPressed("Attack"));

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.0f);
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_WEST, true);
    EXPECT_TRUE(Engine::Input::IsActionPressed("Attack"));
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_WEST, false);

    // RB triggers Dodge; South (A) also triggers Dodge
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
    EXPECT_TRUE(Engine::Input::IsActionPressed("Dodge"));
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_SOUTH, true);
    EXPECT_TRUE(Engine::Input::IsActionPressed("Dodge"));
}

TEST(InputTest, OuterDeadzoneAndNonLinearStickCurve) {
    // Diagonal 0.92 magnitude saturates to 1.0
    const glm::vec2 diag(0.92f / std::sqrt(2.0f), 0.92f / std::sqrt(2.0f));
    const glm::vec2 outFull = Engine::Input::ApplyRadialDeadzone(diag, 0.15f, 0.92f, 1.6f);
    EXPECT_NEAR(glm::length(outFull), 1.0f, 1e-4f);

    // Mid-range tilt (0.50) is attenuated by exponent 1.6 compared to linear
    const glm::vec2 mid(0.50f, 0.0f);
    const glm::vec2 outMid = Engine::Input::ApplyRadialDeadzone(mid, 0.15f, 0.92f, 1.6f);
    const float linearMid = (0.50f - 0.15f) / (0.92f - 0.15f);
    EXPECT_LT(outMid.x, linearMid);
    EXPECT_NEAR(outMid.x, std::pow(linearMid, 1.6f), 1e-4f);
}

TEST(InputTest, TriggerHysteresisPreventsChatterAndRumbleProofMouseSwitch) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    // Pull RT past 0.50 -> fires once
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.55f);
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("Attack"));

    // Dip to 0.42 (above 0.35 release) -> stays latched, no release
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.42f);
    EXPECT_TRUE(Engine::Input::IsActionPressed("Attack"));
    EXPECT_FALSE(Engine::Input::IsActionJustReleased("Attack"));

    // Pull back to 0.55 -> must NOT re-fire JustPressed
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.55f);
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("Attack"));

    // Release below 0.35 -> unlatches
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadAxisStateForTesting(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.30f);
    EXPECT_FALSE(Engine::Input::IsActionPressed("Attack"));
    EXPECT_TRUE(Engine::Input::IsActionJustReleased("Attack"));

    // Rumble-induced 2px mouse jitter spaced >0.25s apart never leaves Gamepad mode
    for (int i = 0; i < 20; ++i) {
        Engine::Input::OnMouseMotionEvent(2.0f, 0.0f);
        Engine::Input::AdvanceDeviceIdleTimers(0.30f);
        EXPECT_EQ(Engine::Input::GetActiveDeviceMode(), Engine::InputDeviceMode::Gamepad);
    }
}

TEST(InputTest, PauseAndUICancelDefaultBindingsEdgeTrigger) {
    ScopedInputSession input;
    Engine::Input::SetGamepadConnectedForTesting(true);

    const auto* pauseBinding = Engine::Input::GetActionBinding("Pause");
    ASSERT_NE(pauseBinding, nullptr);
    EXPECT_EQ(pauseBinding->PrimaryKey, SDL_SCANCODE_ESCAPE);
    EXPECT_EQ(pauseBinding->PadButton, SDL_GAMEPAD_BUTTON_START);

    const auto* cancelBinding = Engine::Input::GetActionBinding("UICancel");
    ASSERT_NE(cancelBinding, nullptr);
    EXPECT_EQ(cancelBinding->PrimaryKey, SDL_SCANCODE_ESCAPE);
    EXPECT_EQ(cancelBinding->PadButton, SDL_GAMEPAD_BUTTON_EAST);

    // Escape triggers both Pause and UICancel once on press
    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, true);
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("Pause"));
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("UICancel"));

    Engine::Input::BeginFrame();
    Engine::Input::SetKeyStateForTesting(SDL_SCANCODE_ESCAPE, false);
    EXPECT_FALSE(Engine::Input::IsActionPressed("Pause"));
    EXPECT_FALSE(Engine::Input::IsActionPressed("UICancel"));

    // Gamepad Start triggers Pause (not UICancel); Gamepad East (B) triggers UICancel (not Pause)
    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_START, true);
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("Pause"));
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("UICancel"));

    Engine::Input::BeginFrame();
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_START, false);
    Engine::Input::SetGamepadButtonStateForTesting(SDL_GAMEPAD_BUTTON_EAST, true);
    EXPECT_FALSE(Engine::Input::IsActionJustPressed("Pause"));
    EXPECT_TRUE(Engine::Input::IsActionJustPressed("UICancel"));
}

} // namespace

