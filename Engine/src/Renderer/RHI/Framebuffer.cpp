#include "Engine/Renderer/RHI/Framebuffer.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <utility>

namespace Engine {

Framebuffer::Framebuffer(const FramebufferSpecification& spec)
    : m_Specification(spec) {
    ENGINE_CORE_TRACE_FUNC();
    Invalidate();
}

Framebuffer::~Framebuffer() {
    Release();
}

void Framebuffer::Release() {
    ENGINE_CORE_TRACE_FUNC();
    if (m_RendererID != 0 && glad_glDeleteFramebuffers != nullptr) {
        ENGINE_CORE_DEBUG("Framebuffer destroyed with ID: {}", m_RendererID);
        Renderer::InvalidateCachedFramebuffer(m_RendererID);
        glDeleteFramebuffers(1, &m_RendererID);
        m_RendererID = 0;
    } else if (m_RendererID != 0) {
        ENGINE_CORE_WARN("Framebuffer::Release: Cannot delete FBO ID {} without active GL context", m_RendererID);
    }
    if (m_ColorAttachment != 0 && glad_glDeleteTextures != nullptr) {
        Renderer::InvalidateCachedTexture(m_ColorAttachment);
        glDeleteTextures(1, &m_ColorAttachment);
        m_ColorAttachment = 0;
    }
    if (m_DepthAttachment != 0 && glad_glDeleteRenderbuffers != nullptr) {
        glDeleteRenderbuffers(1, &m_DepthAttachment);
        m_DepthAttachment = 0;
    }
}

Framebuffer::Framebuffer(Framebuffer&& other) noexcept
    : m_RendererID(std::exchange(other.m_RendererID, 0)),
      m_ColorAttachment(std::exchange(other.m_ColorAttachment, 0)),
      m_DepthAttachment(std::exchange(other.m_DepthAttachment, 0)),
      m_Specification(other.m_Specification) {
}

Framebuffer& Framebuffer::operator=(Framebuffer&& other) noexcept {
    if (this != &other) {
        Release();
        m_RendererID = std::exchange(other.m_RendererID, 0);
        m_ColorAttachment = std::exchange(other.m_ColorAttachment, 0);
        m_DepthAttachment = std::exchange(other.m_DepthAttachment, 0);
        m_Specification = other.m_Specification;
    }
    return *this;
}

void Framebuffer::Invalidate() {
    ENGINE_CORE_TRACE_FUNC();
    Release();

    if (m_Specification.Width == 0 || m_Specification.Height == 0) {
        ENGINE_CORE_WARN("Framebuffer::Invalidate skipped: invalid dimensions {}x{}",
                         m_Specification.Width, m_Specification.Height);
        return;
    }
    if (glad_glGenFramebuffers == nullptr || glad_glBindFramebuffer == nullptr) {
        ENGINE_CORE_WARN("Framebuffer::Invalidate skipped: no active OpenGL context");
        return;
    }

    const uint32_t prevFBO = Renderer::GetBoundFramebuffer();
    glGenFramebuffers(1, &m_RendererID);
    if (m_RendererID == 0) {
        ENGINE_CORE_ERROR("Framebuffer::Invalidate: glGenFramebuffers returned 0 ({}x{})",
                          m_Specification.Width, m_Specification.Height);
        return;
    }
    Renderer::BindFramebuffer(m_RendererID);

    // Color Attachment
    glGenTextures(1, &m_ColorAttachment);
    Renderer::BindTexture2D(m_ColorAttachment);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_Specification.Width, m_Specification.Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ColorAttachment, 0);
    Renderer::BindTexture2D(0);

    // Depth/Stencil Attachment (GL_RENDERBUFFER avoids allocating a sampleable depth texture)
    if (glad_glGenRenderbuffers != nullptr && glad_glBindRenderbuffer != nullptr &&
        glad_glRenderbufferStorage != nullptr && glad_glFramebufferRenderbuffer != nullptr) {
        glGenRenderbuffers(1, &m_DepthAttachment);
        glBindRenderbuffer(GL_RENDERBUFFER, m_DepthAttachment);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, m_Specification.Width, m_Specification.Height);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_DepthAttachment);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }

    if (CheckFramebufferComplete("Framebuffer")) {
        ENGINE_CORE_INFO("Framebuffer initialized (ID: {}, {}x{})", m_RendererID, m_Specification.Width, m_Specification.Height);
    }

    Renderer::BindFramebuffer(prevFBO);
}

void Framebuffer::Bind() {
    if (m_RendererID == 0 || glad_glBindFramebuffer == nullptr) {
        return;
    }
    Renderer::BindFramebuffer(m_RendererID);
    Renderer::SetViewport(0, 0, m_Specification.Width, m_Specification.Height);
}

void Framebuffer::Unbind() {
    if (glad_glBindFramebuffer == nullptr) {
        return;
    }
    Renderer::BindFramebuffer(0);
}

void Framebuffer::Resize(uint32_t width, uint32_t height) {
    ENGINE_CORE_TRACE_FUNC();
    if (width == 0 || height == 0) {
        ENGINE_CORE_WARN("Attempted to resize Framebuffer ID {} to invalid dimensions: {}x{}", m_RendererID, width, height);
        return;
    }
    if (m_Specification.Width == width && m_Specification.Height == height)
        return;
    
    ENGINE_CORE_DEBUG("Resizing Framebuffer ID {} to {}x{}", m_RendererID, width, height);
    m_Specification.Width = width;
    m_Specification.Height = height;
    Invalidate();
}

uint32_t Framebuffer::GetColorAttachmentRendererID() const {
    return m_ColorAttachment;
}

const FramebufferSpecification& Framebuffer::GetSpecification() const {
    return m_Specification;
}

} // namespace Engine
