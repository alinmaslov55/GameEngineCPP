#include "Engine/Renderer/PostProcessor.h"
#include "Engine/Renderer/RHI/GLUtils.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/RHI/Shader.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <memory>

namespace Engine {

namespace {

constexpr uint32_t kBloomMipCount = 5;

struct BloomMip {
    uint32_t FramebufferID = 0;
    uint32_t TextureID = 0;
    uint32_t Width = 1;
    uint32_t Height = 1;
};

struct PostProcessorStorage {
    uint32_t HDRFramebufferID = 0;
    uint32_t HDRColorTextureID = 0;
    uint32_t HDRDepthRBO = 0;
    uint32_t Width = 0;
    uint32_t Height = 0;

    std::array<BloomMip, kBloomMipCount> BloomMips{};

    uint32_t FullscreenVAO = 0;
    std::shared_ptr<Shader> DownsampleShader;
    std::shared_ptr<Shader> UpsampleShader;
    std::shared_ptr<Shader> CompositeShader;

    uint32_t SavedFBO = 0;
    std::array<int32_t, 4> SavedViewport{ 0, 0, 1280, 720 };
    bool SceneActive = false;
    bool ResourcesValid = false;
};

std::unique_ptr<PostProcessorStorage> s_PPData = nullptr;

bool HasGLPostProcessSupport() {
    return glad_glGenFramebuffers != nullptr &&
           glad_glGenTextures != nullptr &&
           glad_glGenRenderbuffers != nullptr &&
           glad_glGenVertexArrays != nullptr;
}

void DestroyFramebuffers() {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_PPData || !HasGLPostProcessSupport()) {
        return;
    }

    for (auto& mip : s_PPData->BloomMips) {
        if (mip.FramebufferID != 0) {
            Renderer::InvalidateCachedFramebuffer(mip.FramebufferID);
            glDeleteFramebuffers(1, &mip.FramebufferID);
            mip.FramebufferID = 0;
        }
        if (mip.TextureID != 0) {
            Renderer::InvalidateCachedTexture(mip.TextureID);
            glDeleteTextures(1, &mip.TextureID);
            mip.TextureID = 0;
        }
    }

    if (s_PPData->HDRDepthRBO != 0) {
        glDeleteRenderbuffers(1, &s_PPData->HDRDepthRBO);
        s_PPData->HDRDepthRBO = 0;
    }
    if (s_PPData->HDRColorTextureID != 0) {
        Renderer::InvalidateCachedTexture(s_PPData->HDRColorTextureID);
        glDeleteTextures(1, &s_PPData->HDRColorTextureID);
        s_PPData->HDRColorTextureID = 0;
    }
    if (s_PPData->HDRFramebufferID != 0) {
        Renderer::InvalidateCachedFramebuffer(s_PPData->HDRFramebufferID);
        glDeleteFramebuffers(1, &s_PPData->HDRFramebufferID);
        s_PPData->HDRFramebufferID = 0;
    }

    s_PPData->Width = 0;
    s_PPData->Height = 0;
}

void EnsureTargetsSized(uint32_t width, uint32_t height) {
    if (!s_PPData || !HasGLPostProcessSupport()) {
        return;
    }

    const uint32_t safeW = std::clamp(width, 2u, 8192u);
    const uint32_t safeH = std::clamp(height, 2u, 8192u);
    if (s_PPData->HDRFramebufferID != 0 &&
        s_PPData->Width == safeW &&
        s_PPData->Height == safeH) {
        return;
    }

    if (width != safeW || height != safeH) {
        ENGINE_CORE_WARN("PostProcessor: Clamped requested target dimensions {}x{} to {}x{}", width, height, safeW, safeH);
    }
    ENGINE_CORE_DEBUG("PostProcessor: Resizing HDR targets from {}x{} to {}x{}",
                      s_PPData->Width, s_PPData->Height, safeW, safeH);

    DestroyFramebuffers();

    s_PPData->Width = safeW;
    s_PPData->Height = safeH;

    const uint32_t prevFBO = Renderer::GetBoundFramebuffer();

    // 1. Primary GL_R11F_G11F_B10F (32 bpp) HDR Scene Framebuffer + 24-bit Depth / 8-bit Stencil RBO
    glGenFramebuffers(1, &s_PPData->HDRFramebufferID);
    if (s_PPData->HDRFramebufferID == 0) {
        ENGINE_CORE_ERROR("PostProcessor: glGenFramebuffers failed for HDR target ({}x{})", safeW, safeH);
    }
    Renderer::BindFramebuffer(s_PPData->HDRFramebufferID);

    glGenTextures(1, &s_PPData->HDRColorTextureID);
    Renderer::BindTexture2D(s_PPData->HDRColorTextureID);
    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_R11F_G11F_B10F,
                 static_cast<GLsizei>(safeW),
                 static_cast<GLsizei>(safeH),
                 0,
                 GL_RGB,
                 GL_FLOAT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_PPData->HDRColorTextureID, 0);

    glGenRenderbuffers(1, &s_PPData->HDRDepthRBO);
    glBindRenderbuffer(GL_RENDERBUFFER, s_PPData->HDRDepthRBO);
    glRenderbufferStorage(GL_RENDERBUFFER,
                          GL_DEPTH24_STENCIL8,
                          static_cast<GLsizei>(safeW),
                          static_cast<GLsizei>(safeH));
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s_PPData->HDRDepthRBO);

    CheckFramebufferComplete("PostProcessor HDR");

    // 2. 5-Level Progressive GL_R11F_G11F_B10F Bloom Pyramid (1/2, 1/4, 1/8, 1/16, 1/32)
    uint32_t mipW = safeW;
    uint32_t mipH = safeH;
    for (uint32_t i = 0; i < kBloomMipCount; ++i) {
        mipW = std::max(1u, mipW / 2u);
        mipH = std::max(1u, mipH / 2u);

        BloomMip& mip = s_PPData->BloomMips[i];
        mip.Width = mipW;
        mip.Height = mipH;

        glGenFramebuffers(1, &mip.FramebufferID);
        Renderer::BindFramebuffer(mip.FramebufferID);

        glGenTextures(1, &mip.TextureID);
        Renderer::BindTexture2D(mip.TextureID);
        glTexImage2D(GL_TEXTURE_2D,
                     0,
                     GL_R11F_G11F_B10F,
                     static_cast<GLsizei>(mipW),
                     static_cast<GLsizei>(mipH),
                     0,
                     GL_RGB,
                     GL_FLOAT,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, mip.TextureID, 0);

        CheckFramebufferComplete("PostProcessor Bloom Mip", static_cast<int>(i));
    }

    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    Renderer::BindTexture2D(0);
    Renderer::BindFramebuffer(prevFBO);

    ENGINE_CORE_INFO("PostProcessor resized GL_R11F_G11F_B10F HDR targets to {}x{} (5-mip Bloom chain down to {}x{})",
                     safeW, safeH,
                     s_PPData->BloomMips.back().Width,
                     s_PPData->BloomMips.back().Height);
}

} // namespace

void PostProcessor::Init() {
    ENGINE_CORE_TRACE_FUNC();
    if (s_PPData) {
        ENGINE_CORE_DEBUG("PostProcessor::Init: Already initialized");
        return;
    }

    s_PPData = std::make_unique<PostProcessorStorage>();
    if (!HasGLPostProcessSupport()) {
        ENGINE_CORE_WARN("PostProcessor::Init skipped: active OpenGL post-process context unavailable");
        return;
    }

    ENGINE_CORE_INFO("Initializing PostProcessor (GL_R11F_G11F_B10F HDR + 5-Mip Bloom + Storybook Color Grading)...");

    glGenVertexArrays(1, &s_PPData->FullscreenVAO);

    std::string downsamplePath = ResourceManager::ResolvePath("assets/shaders/PostProcess_BloomDownsample.glsl");
    s_PPData->DownsampleShader = std::make_shared<Shader>(downsamplePath);
    if (s_PPData->DownsampleShader->IsValid()) {
        s_PPData->DownsampleShader->Bind();
        s_PPData->DownsampleShader->SetInt("u_SrcTexture", 0);
    } else {
        ENGINE_CORE_ERROR("PostProcessor::Init: Failed to load DownsampleShader '{}'", downsamplePath);
    }

    std::string upsamplePath = ResourceManager::ResolvePath("assets/shaders/PostProcess_BloomUpsample.glsl");
    s_PPData->UpsampleShader = std::make_shared<Shader>(upsamplePath);
    if (s_PPData->UpsampleShader->IsValid()) {
        s_PPData->UpsampleShader->Bind();
        s_PPData->UpsampleShader->SetInt("u_SrcTexture", 0);
    } else {
        ENGINE_CORE_ERROR("PostProcessor::Init: Failed to load UpsampleShader '{}'", upsamplePath);
    }

    std::string compositePath = ResourceManager::ResolvePath("assets/shaders/PostProcess_Composite.glsl");
    s_PPData->CompositeShader = std::make_shared<Shader>(compositePath);
    if (s_PPData->CompositeShader->IsValid()) {
        s_PPData->CompositeShader->Bind();
        s_PPData->CompositeShader->SetInt("u_SceneHDR", 0);
        s_PPData->CompositeShader->SetInt("u_BloomTexture", 1);
    } else {
        ENGINE_CORE_ERROR("PostProcessor::Init: Failed to load CompositeShader '{}'", compositePath);
    }

    const bool shadersValid = s_PPData->DownsampleShader->IsValid() &&
                              s_PPData->UpsampleShader->IsValid() &&
                              s_PPData->CompositeShader->IsValid();
    s_PPData->ResourcesValid = (s_PPData->FullscreenVAO != 0) && shadersValid;
    if (!s_PPData->ResourcesValid) {
        ENGINE_CORE_ERROR("PostProcessor initialization incomplete (FullscreenVAO={}, downsampleValid={}, upsampleValid={}, compositeValid={})",
                          s_PPData->FullscreenVAO,
                          s_PPData->DownsampleShader->IsValid(),
                          s_PPData->UpsampleShader->IsValid(),
                          s_PPData->CompositeShader->IsValid());
    } else {
        ENGINE_CORE_INFO("PostProcessor initialized successfully");
    }
}

void PostProcessor::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_PPData) {
        return;
    }

    DestroyFramebuffers();

    if (HasGLPostProcessSupport() && s_PPData->FullscreenVAO != 0) {
        Renderer::InvalidateCachedVertexArray(s_PPData->FullscreenVAO);
        glDeleteVertexArrays(1, &s_PPData->FullscreenVAO);
        s_PPData->FullscreenVAO = 0;
    }

    s_PPData.reset();
    ENGINE_CORE_INFO("PostProcessor shutdown completed");
}

bool PostProcessor::IsValid() {
    return s_PPData != nullptr &&
           s_PPData->ResourcesValid &&
           s_PPData->FullscreenVAO != 0 &&
           s_PPData->DownsampleShader && s_PPData->DownsampleShader->IsValid() &&
           s_PPData->UpsampleShader && s_PPData->UpsampleShader->IsValid() &&
           s_PPData->CompositeShader && s_PPData->CompositeShader->IsValid();
}

void PostProcessor::BeginHDRScene(uint32_t fallbackWidth,
                                  uint32_t fallbackHeight,
                                  const glm::vec3& clearColor) {
    if (!IsValid()) {
        return;
    }

    s_PPData->SavedFBO = Renderer::GetBoundFramebuffer();
    s_PPData->SavedViewport = Renderer::GetViewport();
    const bool prevScissor = Renderer::GetScissorTest();
    if (prevScissor) {
        Renderer::SetScissorTest(false);
    }

    const uint32_t targetW = (s_PPData->SavedViewport[2] > 0)
        ? static_cast<uint32_t>(s_PPData->SavedViewport[2])
        : std::max(1u, fallbackWidth);
    const uint32_t targetH = (s_PPData->SavedViewport[3] > 0)
        ? static_cast<uint32_t>(s_PPData->SavedViewport[3])
        : std::max(1u, fallbackHeight);

    // Ensure HDR attachments are unbound from texture units before FBO write
    Renderer::BindTexture2D(0, 0);
    Renderer::BindTexture2D(1, 0);
    Renderer::SetActiveTexture(0);

    EnsureTargetsSized(targetW, targetH);

    Renderer::BindFramebuffer(s_PPData->HDRFramebufferID);
    Renderer::SetViewport(0, 0, s_PPData->Width, s_PPData->Height);
    Renderer::SetDepthTest(true);
    Renderer::SetDepthMask(true);
    Renderer::SetClearColor({
        std::max(0.0f, clearColor.r),
        std::max(0.0f, clearColor.g),
        std::max(0.0f, clearColor.b),
        1.0f
    });
    if (glad_glClear != nullptr) {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    if (prevScissor) {
        Renderer::SetScissorTest(true);
    }

    s_PPData->SceneActive = true;
}

void PostProcessor::EndHDRAndComposite(const PostProcessComponent& settings) {
    if (!IsValid() || !s_PPData->SceneActive) {
        return;
    }
    s_PPData->SceneActive = false;

    struct ScopedPostProcessGLState {
        bool depthTest = true;
        bool depthMask = true;
        bool blend = true;
        bool scissorTest = false;
        uint32_t blendSrcRGB = GL_SRC_ALPHA;
        uint32_t blendDstRGB = GL_ONE_MINUS_SRC_ALPHA;
        uint32_t blendSrcAlpha = GL_ONE;
        uint32_t blendDstAlpha = GL_ONE_MINUS_SRC_ALPHA;
        uint32_t program = 0;
        uint32_t vao = 0;
        uint32_t activeTex = 0;

        ScopedPostProcessGLState() noexcept {
            depthTest = Renderer::GetDepthTest();
            depthMask = Renderer::GetDepthMask();
            blend = Renderer::GetBlend();
            scissorTest = Renderer::GetScissorTest();
            Renderer::GetBlendFuncSeparate(blendSrcRGB, blendDstRGB, blendSrcAlpha, blendDstAlpha);
            program = Renderer::GetCurrentProgram();
            vao = Renderer::GetBoundVertexArray();
            activeTex = Renderer::GetActiveTexture();
        }

        ~ScopedPostProcessGLState() noexcept {
            Renderer::UseProgram(program);
            Renderer::BindVertexArray(vao);
            Renderer::SetActiveTexture(activeTex);
            Renderer::SetDepthMask(depthMask);
            Renderer::SetDepthTest(depthTest);
            Renderer::SetScissorTest(scissorTest);
            Renderer::SetBlend(blend);
            Renderer::SetBlendFuncSeparate(blendSrcRGB, blendDstRGB, blendSrcAlpha, blendDstAlpha);
        }
    } glStateGuard;

    if (glStateGuard.scissorTest) {
        Renderer::SetScissorTest(false);
    }
    Renderer::SetDepthTest(false);
    Renderer::SetDepthMask(false);
    Renderer::SetBlend(false);

    Renderer::BindVertexArray(s_PPData->FullscreenVAO);

    const bool runBloom = settings.BloomEnabled && settings.BloomIntensity > 0.0001f;
    if (runBloom) {
        // 1. Progressive 13-Tap Downsample Pass (HDR Scene -> Mip 0 -> Mip 1 -> Mip 2 -> Mip 3 -> Mip 4)
        s_PPData->DownsampleShader->Bind();
        s_PPData->DownsampleShader->SetFloat("u_Threshold", std::max(0.0f, settings.BloomThreshold));
        s_PPData->DownsampleShader->SetFloat("u_Knee", std::max(0.0f, settings.BloomKnee));

        uint32_t srcTex = s_PPData->HDRColorTextureID;
        uint32_t srcW = s_PPData->Width;
        uint32_t srcH = s_PPData->Height;

        for (uint32_t i = 0; i < kBloomMipCount; ++i) {
            const BloomMip& dstMip = s_PPData->BloomMips[i];
            Renderer::BindFramebuffer(dstMip.FramebufferID);
            Renderer::SetViewport(0, 0, dstMip.Width, dstMip.Height);

            Renderer::BindTexture2D(0, srcTex);
            s_PPData->DownsampleShader->SetInt("u_MipLevel", static_cast<int>(i));
            s_PPData->DownsampleShader->SetFloat2("u_SrcTexelSize", {
                1.0f / static_cast<float>(std::max(1u, srcW)),
                1.0f / static_cast<float>(std::max(1u, srcH))
            });

            glDrawArrays(GL_TRIANGLES, 0, 3);

            srcTex = dstMip.TextureID;
            srcW = dstMip.Width;
            srcH = dstMip.Height;
        }

        // 2. Progressive 9-Tap Tent Upsample Pass (Mip 4 -> Mip 3 -> Mip 2 -> Mip 1 -> Mip 0)
        //    Energy-conserving scatter blend: dst = scatter * Tent(Mip[i]) + (1 - scatter) * Mip[i-1]
        const float scatter = std::clamp(settings.BloomScatter, 0.0f, 0.95f);
        Renderer::SetBlend(true);
        if (glad_glBlendColor != nullptr) {
            Renderer::SetBlendColor(scatter, scatter, scatter, 1.0f - scatter);
            Renderer::SetBlendFunc(GL_CONSTANT_COLOR, GL_CONSTANT_ALPHA);
        } else {
            Renderer::SetBlendFunc(GL_ONE, GL_ONE);
        }

        s_PPData->UpsampleShader->Bind();
        for (int i = static_cast<int>(kBloomMipCount) - 1; i >= 1; --i) {
            const BloomMip& srcMip = s_PPData->BloomMips[static_cast<size_t>(i)];
            const BloomMip& dstMip = s_PPData->BloomMips[static_cast<size_t>(i - 1)];

            Renderer::BindFramebuffer(dstMip.FramebufferID);
            Renderer::SetViewport(0, 0, dstMip.Width, dstMip.Height);

            Renderer::BindTexture2D(0, srcMip.TextureID);
            s_PPData->UpsampleShader->SetFloat2("u_TexelRadius", {
                1.15f / static_cast<float>(std::max(1u, srcMip.Width)),
                1.15f / static_cast<float>(std::max(1u, srcMip.Height))
            });

            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        Renderer::SetBlend(false);
    }

    // 3. Final HDR Composite, ToneMap, Color Grade & Vignette onto Saved LDR Target FBO
    Renderer::BindFramebuffer(s_PPData->SavedFBO);
    Renderer::SetViewport(s_PPData->SavedViewport[0],
                          s_PPData->SavedViewport[1],
                          static_cast<uint32_t>(std::max(0, s_PPData->SavedViewport[2])),
                          static_cast<uint32_t>(std::max(0, s_PPData->SavedViewport[3])));

    Renderer::BindTexture2D(0, s_PPData->HDRColorTextureID);
    Renderer::BindTexture2D(1, runBloom ? s_PPData->BloomMips[0].TextureID : s_PPData->HDRColorTextureID);

    auto& comp = *s_PPData->CompositeShader;
    comp.Bind();
    comp.SetInt("u_BloomEnabled", runBloom ? 1 : 0);
    comp.SetFloat("u_BloomIntensity", std::max(0.0f, settings.BloomIntensity));

    comp.SetInt("u_ToneMapMode", static_cast<int>(settings.ToneMapping));
    comp.SetFloat("u_Exposure", std::clamp(settings.Exposure, -5.0f, 5.0f));

    comp.SetFloat("u_Temperature", std::clamp(settings.Temperature, -1.0f, 1.0f));
    comp.SetFloat("u_Tint", std::clamp(settings.Tint, -1.0f, 1.0f));
    comp.SetFloat("u_Contrast", std::clamp(settings.Contrast, 0.2f, 2.5f));
    comp.SetFloat("u_Saturation", std::clamp(settings.Saturation, 0.0f, 2.5f));
    comp.SetFloat3("u_ShadowTint", settings.ShadowTint);
    comp.SetFloat3("u_HighlightTint", settings.HighlightTint);

    comp.SetInt("u_VignetteEnabled", settings.VignetteEnabled ? 1 : 0);
    comp.SetFloat("u_VignetteIntensity", std::clamp(settings.VignetteIntensity, 0.0f, 1.0f));
    comp.SetFloat("u_VignetteSmoothness", std::clamp(settings.VignetteSmoothness, 0.05f, 1.5f));
    comp.SetFloat3("u_VignetteColor", settings.VignetteColor);

    const float aspect = (s_PPData->Height > 0)
        ? (static_cast<float>(s_PPData->Width) / static_cast<float>(s_PPData->Height))
        : (16.0f / 9.0f);
    comp.SetFloat("u_AspectRatio", aspect);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Unbind scratch texture slots; glStateGuard restores prior program/VAO/depth/blend/scissor state
    Renderer::BindTexture2D(1, 0);
    Renderer::BindTexture2D(0, 0);
}

} // namespace Engine
