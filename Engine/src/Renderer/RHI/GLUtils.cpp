#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

ScopedUnpackAlignment::ScopedUnpackAlignment(GLint alignment) noexcept
    : m_PreviousAlignment(Renderer::GetUnpackAlignment()),
      m_TargetAlignment(alignment) {
    if (m_PreviousAlignment != m_TargetAlignment) {
        Renderer::SetUnpackAlignment(m_TargetAlignment);
        m_Modified = true;
    }
}

ScopedUnpackAlignment::~ScopedUnpackAlignment() noexcept {
    if (m_Modified) {
        Renderer::SetUnpackAlignment(m_PreviousAlignment);
    }
}

bool CheckFramebufferComplete(std::string_view label, int index) {
    ENGINE_CORE_TRACE_FUNC();
    if (glad_glCheckFramebufferStatus == nullptr) {
        ENGINE_CORE_WARN("CheckFramebufferComplete('{}') skipped: glCheckFramebufferStatus unavailable", label);
        return false;
    }
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        if (index >= 0) {
            ENGINE_CORE_ERROR("{} {} FBO incomplete! Status: {:#x}", label, index, status);
        } else {
            ENGINE_CORE_ERROR("{} FBO incomplete! Status: {:#x}", label, status);
        }
        return false;
    }
    ENGINE_CORE_DEBUG("{} FBO completeness check passed (index={})", label, index);
    return true;
}

} // namespace Engine
