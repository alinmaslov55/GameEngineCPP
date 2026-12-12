#ifndef SANDBOX_TITLE_MENU_OVERLAY_H
#define SANDBOX_TITLE_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"
#include "Scripts/UI/Overlays/SettingsMenuOverlay.h"

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

class MenuOverlayStack;

/// @brief Title & Settings menu overlay for Sanctuary Hub.
class TitleMenuOverlay final : public IUIOverlay {
public:
    MenuOverlayStack* OwnerStack = nullptr;
    std::function<void()> OnPlayRequested;
    std::function<void()> OnQuitRequested;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool IsCancellable() const noexcept override;
    [[nodiscard]] Engine::GameObject* GetInitialFocusButton(Engine::Scene& scene) const noexcept override;
    [[nodiscard]] bool IsSettingsOpen() const noexcept;
    void Dismiss();
    void ToggleSettings();
    void ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync);

    [[nodiscard]] Engine::GameObject* GetPlayButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetSettingsButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] Engine::GameObject* GetQuitButton(Engine::Scene& scene) const noexcept;
    [[nodiscard]] SettingsMenuOverlay& GetSettingsOverlay() noexcept;
    [[nodiscard]] const SettingsMenuOverlay& GetSettingsOverlay() const noexcept;

private:
    bool m_Built = false;
    bool m_Open = true;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_PlayButtonUUID = 0;
    uint64_t m_SettingsButtonUUID = 0;
    uint64_t m_QuitButtonUUID = 0;
    SettingsMenuOverlay m_SettingsOverlay;
};

} // namespace Sandbox::UI

#endif // SANDBOX_TITLE_MENU_OVERLAY_H
