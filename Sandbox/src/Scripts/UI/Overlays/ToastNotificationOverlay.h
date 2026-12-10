#ifndef SANDBOX_TOAST_NOTIFICATION_OVERLAY_H
#define SANDBOX_TOAST_NOTIFICATION_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstdint>
#include <memory>
#include <string>

namespace Engine {
class Scene;
} // namespace Engine

namespace Sandbox::UI {

/// @brief Non-blocking corner banner notification with unscaled time fade-out (ZOrder = 270..271).
class ToastNotificationOverlay final : public IUIOverlay {
public:
    struct SharedState;

    std::string Message;
    bool IsError = false;
    float DurationSeconds = 2.5f;
    float FadeOutSeconds = 0.6f;

    void Show(Engine::Scene& scene, const std::string& message, bool isError = false, float durationSec = 2.5f);
    static void ShowTransient(Engine::Scene& scene,
                              const std::string& message,
                              bool isError = false,
                              float durationSec = 2.5f);

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;

    void AdvanceUnscaled(float unscaledDt);
    [[nodiscard]] float GetRemainingSeconds() const noexcept;
    [[nodiscard]] float GetAlpha() const noexcept;

private:
    std::shared_ptr<SharedState> m_State;
};

} // namespace Sandbox::UI

#endif // SANDBOX_TOAST_NOTIFICATION_OVERLAY_H
