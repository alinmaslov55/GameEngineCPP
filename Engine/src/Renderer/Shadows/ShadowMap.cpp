#include "Engine/Renderer/Shadows/ShadowMap.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <memory>

namespace Engine {

namespace {

bool HasGLFramebufferSupport() {
    return glad_glGenFramebuffers != nullptr && glad_glGenTextures != nullptr;
}

struct ShadowMapStorage {
    uint32_t FramebufferID = 0;
    uint32_t DepthTextureID = 0;
    uint32_t Resolution = 2048;

    uint32_t SavedFBO = 0;
    std::array<int32_t, 4> SavedViewport{ 0, 0, 1280, 720 };
    std::array<int32_t, 4> SavedScissorBox{ 0, 0, 1280, 720 };
    bool SavedScissorEnabled = false;

    ~ShadowMapStorage() {
        if (HasGLFramebufferSupport()) {
            if (FramebufferID != 0) {
                Renderer::InvalidateCachedFramebuffer(FramebufferID);
                glDeleteFramebuffers(1, &FramebufferID);
                FramebufferID = 0;
            }
            if (DepthTextureID != 0) {
                Renderer::InvalidateCachedTexture(DepthTextureID);
                glDeleteTextures(1, &DepthTextureID);
                DepthTextureID = 0;
            }
        }
    }
};

std::unique_ptr<ShadowMapStorage> s_ShadowData = nullptr;

} // namespace

void ShadowMap::Init(uint32_t resolution) {
    ENGINE_CORE_TRACE_FUNC();
    if (s_ShadowData) {
        ENGINE_CORE_DEBUG("ShadowMap::Init: Already initialized");
        return;
    }

    s_ShadowData = std::make_unique<ShadowMapStorage>();
    s_ShadowData->Resolution = std::clamp(resolution, 256u, 4096u);
    if (s_ShadowData->Resolution != resolution) {
        ENGINE_CORE_WARN("ShadowMap::Init: Clamped resolution {} to {}", resolution, s_ShadowData->Resolution);
    }

    if (!HasGLFramebufferSupport()) {
        ENGINE_CORE_WARN("ShadowMap::Init: OpenGL FBO functions unavailable; running in headless mode");
        return;
    }

    ENGINE_CORE_INFO("Initializing ShadowMap ({}x{} 24-bit depth FBO)...",
                     s_ShadowData->Resolution, s_ShadowData->Resolution);

    glGenFramebuffers(1, &s_ShadowData->FramebufferID);
    glGenTextures(1, &s_ShadowData->DepthTextureID);
    if (s_ShadowData->FramebufferID == 0 || s_ShadowData->DepthTextureID == 0) {
        ENGINE_CORE_ERROR("ShadowMap::Init: Failed to allocate GL objects (FBO={}, DepthTex={})",
                          s_ShadowData->FramebufferID, s_ShadowData->DepthTextureID);
    }

    Renderer::BindTexture2D(s_ShadowData->DepthTextureID);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_DEPTH_COMPONENT24,
                 static_cast<GLsizei>(s_ShadowData->Resolution),
                 static_cast<GLsizei>(s_ShadowData->Resolution),
                 0,
                 GL_DEPTH_COMPONENT,
                 GL_FLOAT,
                 nullptr);

    // Enable hardware 2x2 bilinear percentage-closer filtering via sampler2DShadow
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderWhite);

    const uint32_t prevFBO = Renderer::GetBoundFramebuffer();

    Renderer::BindFramebuffer(s_ShadowData->FramebufferID);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_ShadowData->DepthTextureID, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (CheckFramebufferComplete("ShadowMap")) {
        ENGINE_CORE_INFO("ShadowMap initialized successfully (FBO: {}, DepthTex: {}, {}x{})",
                         s_ShadowData->FramebufferID, s_ShadowData->DepthTextureID,
                         s_ShadowData->Resolution, s_ShadowData->Resolution);
    }

    Renderer::BindFramebuffer(prevFBO);
    Renderer::BindTexture2D(0);
}

void ShadowMap::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_ShadowData) {
        return;
    }
    s_ShadowData.reset();
    ENGINE_CORE_INFO("ShadowMap shutdown completed");
}

bool ShadowMap::IsValid() {
    return s_ShadowData != nullptr &&
           s_ShadowData->FramebufferID != 0 &&
           s_ShadowData->DepthTextureID != 0;
}

void ShadowMap::BeginCapture() {
    if (!IsValid()) {
        return;
    }

    s_ShadowData->SavedFBO = Renderer::GetBoundFramebuffer();
    s_ShadowData->SavedViewport = Renderer::GetViewport();
    s_ShadowData->SavedScissorEnabled = Renderer::GetScissorTest();
    s_ShadowData->SavedScissorBox = Renderer::GetScissorBox();

    // Ensure the shadow depth texture is unbound from shader sampler units (slots 5 & 13) before FBO write
    Renderer::BindTexture2D(5, 0);
    Renderer::BindTexture2D(13, 0);
    Renderer::SetActiveTexture(0);

    Renderer::SetScissorTest(false);
    Renderer::BindFramebuffer(s_ShadowData->FramebufferID);
    Renderer::SetViewport(0, 0, s_ShadowData->Resolution, s_ShadowData->Resolution);
    Renderer::SetDepthTest(true);
    Renderer::SetDepthMask(true);
    if (glad_glClear != nullptr) {
        glClear(GL_DEPTH_BUFFER_BIT);
    }
}

void ShadowMap::EndCapture() {
    if (!IsValid()) {
        return;
    }

    Renderer::SetScissorTest(s_ShadowData->SavedScissorEnabled);
    Renderer::SetScissorBox(s_ShadowData->SavedScissorBox[0],
                            s_ShadowData->SavedScissorBox[1],
                            static_cast<uint32_t>(std::max(0, s_ShadowData->SavedScissorBox[2])),
                            static_cast<uint32_t>(std::max(0, s_ShadowData->SavedScissorBox[3])));

    Renderer::BindFramebuffer(s_ShadowData->SavedFBO);
    Renderer::SetViewport(s_ShadowData->SavedViewport[0],
                          s_ShadowData->SavedViewport[1],
                          static_cast<uint32_t>(std::max(0, s_ShadowData->SavedViewport[2])),
                          static_cast<uint32_t>(std::max(0, s_ShadowData->SavedViewport[3])));
}

uint32_t ShadowMap::GetDepthTextureID() {
    return s_ShadowData ? s_ShadowData->DepthTextureID : 0u;
}

uint32_t ShadowMap::GetResolution() {
    return s_ShadowData ? s_ShadowData->Resolution : 2048u;
}

} // namespace Engine
