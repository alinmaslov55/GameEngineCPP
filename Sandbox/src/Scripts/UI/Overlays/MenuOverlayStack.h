#ifndef SANDBOX_MENU_OVERLAY_STACK_H
#define SANDBOX_MENU_OVERLAY_STACK_H

#include "Scripts/UI/Overlays/IUIOverlay.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine {
class Scene;
} // namespace Engine

namespace Sandbox::UI {

/// @brief LIFO modal overlay coordinator preserving focus and button interactability across nested menus.
class MenuOverlayStack {
public:
    struct Entry {
        IUIOverlay* Overlay = nullptr;
        bool Cancellable = true;
        uint64_t PreviousFocusedUUID = 0;
        std::vector<uint64_t> DisabledButtonUUIDs;
    };

    MenuOverlayStack();
    ~MenuOverlayStack();
    MenuOverlayStack(const MenuOverlayStack&) = delete;
    MenuOverlayStack& operator=(const MenuOverlayStack&) = delete;

    bool Push(IUIOverlay* overlay, Engine::Scene& scene, bool cancellable = true);
    bool Pop(Engine::Scene& scene);
    bool HandleCancel(Engine::Scene& scene);
    bool Update(Engine::Scene& scene);
    void Clear(Engine::Scene* scene = nullptr);

    static void ClearAllForScene(Engine::Scene* unloadedScene);

    [[nodiscard]] bool IsEmpty() const noexcept;
    [[nodiscard]] size_t Size() const noexcept;
    [[nodiscard]] IUIOverlay* Top() const noexcept;
    [[nodiscard]] bool Contains(const IUIOverlay* overlay) const noexcept;

private:
    static void EnsureUnloadHookRegistered();

    Engine::Scene* m_BoundScene = nullptr;
    std::vector<Entry> m_Stack;
};

} // namespace Sandbox::UI

#endif // SANDBOX_MENU_OVERLAY_STACK_H
