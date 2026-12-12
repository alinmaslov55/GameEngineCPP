#ifndef SANDBOX_I_UI_OVERLAY_H
#define SANDBOX_I_UI_OVERLAY_H

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

/// @brief Non-Component modal UI overlay interface (0 ComponentMask128 bits).
class IUIOverlay {
public:
    virtual ~IUIOverlay() = default;
    virtual void Open(Engine::Scene& scene) = 0;
    virtual void Close(Engine::Scene* scene) = 0;
    virtual void OnResume(Engine::Scene& scene) {}
    [[nodiscard]] virtual bool IsOpen() const noexcept = 0;
    [[nodiscard]] virtual bool PausesSimulation() const noexcept;
    [[nodiscard]] virtual bool IsCancellable() const noexcept;
    [[nodiscard]] virtual Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept;
};

} // namespace Sandbox::UI

#endif // SANDBOX_I_UI_OVERLAY_H
