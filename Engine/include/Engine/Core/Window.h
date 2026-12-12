#ifndef CORE_WINDOW_H
#define CORE_WINDOW_H

#include <string>
#include <SDL3/SDL.h>

namespace Engine {
class Window {
public:
    Window(const std::string& title, int width, int height);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void PollEvents();
    void SwapBuffers();
    void Update();

    int GetWidth() const;
    int GetHeight() const;
    [[nodiscard]] int GetFramebufferWidth() const noexcept;
    [[nodiscard]] int GetFramebufferHeight() const noexcept;

    bool ShouldClose() const;
    bool IsInitialized() const noexcept;
    [[nodiscard]] bool IsMinimized() const noexcept;
    [[nodiscard]] bool IsFocused() const noexcept;
    SDL_Window* GetNativeWindow() const;
    SDL_Window* GetSDLWindow() const;
    SDL_GLContext GetGLContext() const;

    void SetFullscreen(bool fullscreen);
    [[nodiscard]] bool IsFullscreen() const noexcept;
    void SetVSync(bool vsync);
    [[nodiscard]] bool IsVSync() const noexcept;

private:
    SDL_Window* m_Window{nullptr};
    SDL_GLContext m_GLContext{nullptr};
    int m_Width{0};
    int m_Height{0};
    int m_FramebufferWidth{0};
    int m_FramebufferHeight{0};
    bool m_ShouldClose{false};
    bool m_IsInitialized{false};
    bool m_IsFullscreen{false};
    bool m_IsVSync{true};
    bool m_IsMinimized{false};
    bool m_IsFocused{true};
};
} // namespace Engine

#endif // CORE_WINDOW_H
