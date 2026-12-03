#ifndef RENDERER_GLUTILS_H
#define RENDERER_GLUTILS_H

#include <glad/glad.h>
#include <string_view>

namespace Engine {

/// @brief RAII guard that temporarily sets GL_UNPACK_ALIGNMENT using the CPU-side Renderer state cache.
class ScopedUnpackAlignment {
public:
    explicit ScopedUnpackAlignment(GLint alignment = 1) noexcept;
    ~ScopedUnpackAlignment() noexcept;

    ScopedUnpackAlignment(const ScopedUnpackAlignment&) = delete;
    ScopedUnpackAlignment& operator=(const ScopedUnpackAlignment&) = delete;

private:
    GLint m_PreviousAlignment = 4;
    GLint m_TargetAlignment = 1;
    bool m_Modified = false;
};

/// @brief Evaluates glCheckFramebufferStatus(GL_FRAMEBUFFER) once and logs on incomplete status.
bool CheckFramebufferComplete(std::string_view label, int index = -1);

} // namespace Engine

#endif // RENDERER_GLUTILS_H
