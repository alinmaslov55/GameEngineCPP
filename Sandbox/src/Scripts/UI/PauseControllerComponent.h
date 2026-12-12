#ifndef SANDBOX_PAUSE_CONTROLLER_COMPONENT_H
#define SANDBOX_PAUSE_CONTROLLER_COMPONENT_H

#include "Scripts/UI/Overlays/MenuOverlayStack.h"
#include "Scripts/UI/Overlays/PauseMenuOverlay.h"

#include <Engine/Scene/ECS/Component.h>

#include <functional>

namespace Engine {
class Scene;
} // namespace Engine

namespace Sandbox {

/// @brief Handles in-game Pause input ("Pause" / "UICancel") with modal precedence guards across AlphaRunScene and SanctuaryHub.
class PauseControllerComponent final : public Engine::Component {
public:
    std::function<void()> OnQuitRequested;

    void Update(float deltaTime) override;
    void OnDisable() override;
    void OnDestroy() override;

    bool OpenPause();
    bool ClosePause();
    [[nodiscard]] bool IsPaused() const noexcept;

    static void SetAutoPauseOnFocusLossAllowed(bool allowed) noexcept;
    [[nodiscard]] static bool IsAutoPauseOnFocusLossAllowed() noexcept;

    [[nodiscard]] UI::MenuOverlayStack& GetOverlayStack() noexcept { return m_OverlayStack; }
    [[nodiscard]] const UI::MenuOverlayStack& GetOverlayStack() const noexcept { return m_OverlayStack; }
    [[nodiscard]] UI::PauseMenuOverlay& GetPauseOverlay() noexcept { return m_PauseOverlay; }
    [[nodiscard]] const UI::PauseMenuOverlay& GetPauseOverlay() const noexcept { return m_PauseOverlay; }

private:
    [[nodiscard]] static bool HasBlockingGameplayOverlayOrWheel(Engine::Scene& scene);

    UI::MenuOverlayStack m_OverlayStack;
    UI::PauseMenuOverlay m_PauseOverlay;

#ifdef ENGINE_BUILD_EDITOR
    inline static bool s_AutoPauseOnFocusLossAllowed = false;
#else
    inline static bool s_AutoPauseOnFocusLossAllowed = true;
#endif
};

} // namespace Sandbox

#endif // SANDBOX_PAUSE_CONTROLLER_COMPONENT_H
