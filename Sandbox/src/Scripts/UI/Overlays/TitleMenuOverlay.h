#ifndef SANDBOX_TITLE_MENU_OVERLAY_H
#define SANDBOX_TITLE_MENU_OVERLAY_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstdint>
#include <functional>

namespace Engine {
class GameObject;
class Scene;
} // namespace Engine

namespace Sandbox::UI {

/// @brief Title & Settings menu overlay for Sanctuary Hub.
class TitleMenuOverlay final : public IUIOverlay {
public:
    std::function<void()> OnQuitRequested;

    void Open(Engine::Scene& scene) override;
    void Close(Engine::Scene* scene) override;
    [[nodiscard]] bool IsOpen() const noexcept override;
    [[nodiscard]] bool IsSettingsOpen() const noexcept;
    void Dismiss();
    void ToggleSettings();
    void ApplySettings(float masterVol, float sfxVol, float musicVol, bool fullscreen, bool vsync);

private:
    bool m_Built = false;
    bool m_Open = true;
    bool m_SettingsOpen = false;
    Engine::Scene* m_Scene = nullptr;
    uint64_t m_RootUUID = 0;
    uint64_t m_SettingsPanelUUID = 0;
};

} // namespace Sandbox::UI

#endif // SANDBOX_TITLE_MENU_OVERLAY_H
