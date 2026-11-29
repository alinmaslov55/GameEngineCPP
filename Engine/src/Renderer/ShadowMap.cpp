#include "Engine/Renderer/ShadowMap.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <algorithm>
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

    GLint SavedFBO = 0;
    GLint SavedViewport[4] = { 0, 0, 1280, 720 };
    GLint SavedScissorBox[4] = { 0, 0, 1280, 720 };
    GLboolean SavedScissorEnabled = GL_FALSE;

    ~ShadowMapStorage() {
        if (HasGLFramebufferSupport()) {
            if (FramebufferID != 0) {
                glDeleteFramebuffers(1, &FramebufferID);
                FramebufferID = 0;
            }
            if (DepthTextureID != 0) {
                glDeleteTextures(1, &DepthTextureID);
                DepthTextureID = 0;
            }
        }
    }
};

std::unique_ptr<ShadowMapStorage> s_ShadowData = nullptr;

} // namespace

void ShadowMap::Init(uint32_t resolution) {
    if (s_ShadowData) {
        return;
    }

    s_ShadowData = std::make_unique<ShadowMapStorage>();
    s_ShadowData->Resolution = std::clamp(resolution, 256u, 4096u);

    if (!HasGLFramebufferSupport()) {
        return;
    }

    ENGINE_CORE_INFO("Initializing ShadowMap ({}x{} 24-bit depth FBO)...",
                     s_ShadowData->Resolution, s_ShadowData->Resolution);

    glGenFramebuffers(1, &s_ShadowData->FramebufferID);
    glGenTextures(1, &s_ShadowData->DepthTextureID);

    glBindTexture(GL_TEXTURE_2D, s_ShadowData->DepthTextureID);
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

    GLint prevFBO = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

    glBindFramebuffer(GL_FRAMEBUFFER, s_ShadowData->FramebufferID);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s_ShadowData->DepthTextureID, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    CheckFramebufferComplete("ShadowMap");

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFBO));
    glBindTexture(GL_TEXTURE_2D, 0);
}

void ShadowMap::Shutdown() {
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

    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s_ShadowData->SavedFBO);
    glGetIntegerv(GL_VIEWPORT, s_ShadowData->SavedViewport);
    if (glad_glIsEnabled != nullptr) {
        s_ShadowData->SavedScissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
    }
    if (glad_glGetIntegerv != nullptr) {
        glGetIntegerv(GL_SCISSOR_BOX, s_ShadowData->SavedScissorBox);
    }

    // Ensure the shadow depth texture is unbound from shader sampler units (slots 5 & 13) before FBO write
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE13);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);

    if (glad_glDisable != nullptr) {
        glDisable(GL_SCISSOR_TEST);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, s_ShadowData->FramebufferID);
    glViewport(0, 0, static_cast<GLsizei>(s_ShadowData->Resolution), static_cast<GLsizei>(s_ShadowData->Resolution));
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void ShadowMap::EndCapture() {
    if (!IsValid()) {
        return;
    }

    if (s_ShadowData->SavedScissorEnabled) {
        if (glad_glEnable != nullptr) {
            glEnable(GL_SCISSOR_TEST);
        }
    } else {
        if (glad_glDisable != nullptr) {
            glDisable(GL_SCISSOR_TEST);
        }
    }
    if (glad_glScissor != nullptr) {
        glScissor(s_ShadowData->SavedScissorBox[0],
                  s_ShadowData->SavedScissorBox[1],
                  s_ShadowData->SavedScissorBox[2],
                  s_ShadowData->SavedScissorBox[3]);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(s_ShadowData->SavedFBO));
    glViewport(s_ShadowData->SavedViewport[0],
               s_ShadowData->SavedViewport[1],
               s_ShadowData->SavedViewport[2],
               s_ShadowData->SavedViewport[3]);
}

uint32_t ShadowMap::GetDepthTextureID() {
    return s_ShadowData ? s_ShadowData->DepthTextureID : 0u;
}

uint32_t ShadowMap::GetResolution() {
    return s_ShadowData ? s_ShadowData->Resolution : 2048u;
}

} // namespace Engine
