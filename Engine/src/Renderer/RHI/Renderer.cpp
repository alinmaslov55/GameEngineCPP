#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/RHI/Buffer.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <algorithm>
#include <cstring>
#include <memory>

namespace Engine {

namespace {

struct GLStateCache {
    uint32_t BoundFramebuffer = 0;
    std::array<int32_t, 4> Viewport{ 0, 0, 1280, 720 };
    bool ScissorEnabled = false;
    std::array<int32_t, 4> ScissorBox{ 0, 0, 1280, 720 };
    uint32_t CurrentProgram = 0;
    uint32_t BoundVAO = 0;

    bool DepthTestEnabled = true;
    uint32_t DepthFunc = GL_LEQUAL;
    bool DepthMaskEnabled = true;

    bool BlendEnabled = true;
    uint32_t BlendSrcRGB = GL_SRC_ALPHA;
    uint32_t BlendDstRGB = GL_ONE_MINUS_SRC_ALPHA;
    uint32_t BlendSrcAlpha = GL_ONE;
    uint32_t BlendDstAlpha = GL_ONE_MINUS_SRC_ALPHA;
    std::array<float, 4> BlendColor{ 0.0f, 0.0f, 0.0f, 0.0f };

    bool PolygonOffsetEnabled = false;
    float PolygonOffsetFactor = 0.0f;
    float PolygonOffsetUnits = 0.0f;

    glm::vec4 ClearColor{ 0.0f, 0.0f, 0.0f, 0.0f };
    float LineWidth = 1.0f;
    std::array<float, 2> AliasedLineWidthRange{ 1.0f, 1.0f };
    int32_t UnpackAlignment = 4;

    uint32_t ActiveTextureUnit = 0;
    std::array<uint32_t, Renderer::MaxTextureUnits> BoundTextures2D{};
    std::array<uint32_t, Renderer::MaxTextureUnits> BoundTextures2DArray{};

    void Reset() noexcept {
        BoundFramebuffer = 0;
        Viewport = { 0, 0, 1280, 720 };
        ScissorEnabled = false;
        ScissorBox = { 0, 0, 1280, 720 };
        CurrentProgram = 0;
        BoundVAO = 0;
        DepthTestEnabled = true;
        DepthFunc = GL_LEQUAL;
        DepthMaskEnabled = true;
        BlendEnabled = true;
        BlendSrcRGB = GL_SRC_ALPHA;
        BlendDstRGB = GL_ONE_MINUS_SRC_ALPHA;
        BlendSrcAlpha = GL_ONE;
        BlendDstAlpha = GL_ONE_MINUS_SRC_ALPHA;
        BlendColor = { 0.0f, 0.0f, 0.0f, 0.0f };
        PolygonOffsetEnabled = false;
        PolygonOffsetFactor = 0.0f;
        PolygonOffsetUnits = 0.0f;
        ClearColor = { 0.0f, 0.0f, 0.0f, 0.0f };
        LineWidth = 1.0f;
        AliasedLineWidthRange = { 1.0f, 1.0f };
        UnpackAlignment = 4;
        ActiveTextureUnit = 0;
        BoundTextures2D.fill(0u);
        BoundTextures2DArray.fill(0u);
    }
};

GLStateCache s_State{};
uint32_t s_SupportedTextureUnits = Renderer::MaxTextureUnits;

std::unique_ptr<UniformBuffer> s_PointLightUBO = nullptr;
PointLightUBOBlock s_PointLightUploadScratch{};
PointLightUBOBlock s_LastUploadedPointLights{};
bool s_HasUploadedPointLights = false;
uint64_t s_PointLightUploadCount = 0;

std::unique_ptr<UniformBuffer> s_SceneUBO = nullptr;
SceneUBOBlock s_SceneUploadScratch{};
SceneUBOBlock s_LastUploadedSceneUBO{};
bool s_HasUploadedSceneUBO = false;
uint64_t s_SceneUBOUploadCount = 0;

void ApplyBaselineGLState() noexcept {
    if (glad_glBindFramebuffer != nullptr) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    if (glad_glUseProgram != nullptr) {
        glUseProgram(0);
    }
    if (glad_glBindVertexArray != nullptr) {
        glBindVertexArray(0);
    }
    if (glad_glEnable != nullptr && glad_glDisable != nullptr) {
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (glad_glDepthFunc != nullptr) {
        glDepthFunc(GL_LEQUAL);
    }
    if (glad_glDepthMask != nullptr) {
        glDepthMask(GL_TRUE);
    }
    if (glad_glBlendFuncSeparate != nullptr) {
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    } else if (glad_glBlendFunc != nullptr) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    if (glad_glBlendColor != nullptr) {
        glBlendColor(0.0f, 0.0f, 0.0f, 0.0f);
    }
    if (glad_glPixelStorei != nullptr) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    if (glad_glActiveTexture != nullptr && glad_glBindTexture != nullptr) {
        for (uint32_t unit = 0; unit < s_SupportedTextureUnits; ++unit) {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
        glActiveTexture(GL_TEXTURE0);
    }

    s_State.BoundFramebuffer = 0;
    s_State.CurrentProgram = 0;
    s_State.BoundVAO = 0;
    s_State.ScissorEnabled = false;
    s_State.DepthTestEnabled = true;
    s_State.DepthFunc = GL_LEQUAL;
    s_State.DepthMaskEnabled = true;
    s_State.BlendEnabled = true;
    s_State.BlendSrcRGB = GL_SRC_ALPHA;
    s_State.BlendDstRGB = GL_ONE_MINUS_SRC_ALPHA;
    s_State.BlendSrcAlpha = GL_ONE;
    s_State.BlendDstAlpha = GL_ONE_MINUS_SRC_ALPHA;
    s_State.BlendColor = { 0.0f, 0.0f, 0.0f, 0.0f };
    s_State.PolygonOffsetEnabled = false;
    s_State.PolygonOffsetFactor = 0.0f;
    s_State.PolygonOffsetUnits = 0.0f;
    s_State.UnpackAlignment = 4;
    s_State.ActiveTextureUnit = 0;
    s_State.BoundTextures2D.fill(0u);
    s_State.BoundTextures2DArray.fill(0u);
}

} // namespace

void Renderer::Init() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_INFO("Initializing Renderer (3D Depth Buffering + CPU GL State Cache)...");
    s_State.Reset();

    // One-time startup queries so initial viewport/scissor/line-width/texture-unit cache matches context defaults
    s_SupportedTextureUnits = MaxTextureUnits;
    if (glad_glGetIntegerv != nullptr) {
        GLint vp[4] = { 0, 0, 1280, 720 };
        glGetIntegerv(GL_VIEWPORT, vp);
        s_State.Viewport = { vp[0], vp[1], vp[2], vp[3] };
        s_State.ScissorBox = s_State.Viewport;

        GLint maxCombinedUnits = static_cast<GLint>(MaxTextureUnits);
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &maxCombinedUnits);
        if (maxCombinedUnits > 0) {
            s_SupportedTextureUnits = std::clamp<uint32_t>(
                static_cast<uint32_t>(maxCombinedUnits), 1u, MaxTextureUnits);
        }
    } else {
        ENGINE_CORE_WARN("Renderer::Init: glGetIntegerv unavailable; using default viewport and {} texture units",
                         s_SupportedTextureUnits);
    }
    if (glad_glGetFloatv != nullptr) {
        GLfloat range[2] = { 1.0f, 1.0f };
        glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, range);
        if (range[0] > 0.0f && range[1] >= range[0]) {
            s_State.AliasedLineWidthRange = { range[0], range[1] };
        }
    }

    ApplyBaselineGLState();

    ENGINE_CORE_DEBUG("Renderer::Init: SupportedTextureUnits={}, LineWidthRange=[{:.2f}, {:.2f}], PointLightUBO={}B, SceneUBO={}B",
                      s_SupportedTextureUnits,
                      s_State.AliasedLineWidthRange[0],
                      s_State.AliasedLineWidthRange[1],
                      sizeof(PointLightUBOBlock),
                      sizeof(SceneUBOBlock));

    s_HasUploadedPointLights = false;
    s_PointLightUploadCount = 0;
    std::memset(&s_LastUploadedPointLights, 0, sizeof(PointLightUBOBlock));

    s_PointLightUBO = std::make_unique<UniformBuffer>(
        static_cast<uint32_t>(sizeof(PointLightUBOBlock)),
        SceneLightingData::PointLightUBOBinding
    );

    s_HasUploadedSceneUBO = false;
    s_SceneUBOUploadCount = 0;
    std::memset(&s_LastUploadedSceneUBO, 0, sizeof(SceneUBOBlock));

    s_SceneUBO = std::make_unique<UniformBuffer>(
        static_cast<uint32_t>(sizeof(SceneUBOBlock)),
        SceneLightingData::SceneUBOBinding
    );

    ENGINE_CORE_INFO("Renderer initialized");
}

void Renderer::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_DEBUG("Renderer::Shutdown: Session UBO uploads (PointLight={}, Scene={})",
                      s_PointLightUploadCount, s_SceneUBOUploadCount);
    s_SceneUBO.reset();
    s_HasUploadedSceneUBO = false;
    s_SceneUBOUploadCount = 0;
    std::memset(&s_LastUploadedSceneUBO, 0, sizeof(SceneUBOBlock));

    s_PointLightUBO.reset();
    s_HasUploadedPointLights = false;
    s_PointLightUploadCount = 0;
    std::memset(&s_LastUploadedPointLights, 0, sizeof(PointLightUBOBlock));

    s_State.Reset();
    ENGINE_CORE_INFO("Renderer shut down");
}

void Renderer::RestoreBaselineState() {
    ApplyBaselineGLState();
}

void Renderer::UploadPointLights(const SceneLightingData* lighting) {
    if (!s_PointLightUBO) {
        return;
    }

    uint32_t count = 0;
    int shadowLightActive = 0;
    if (lighting && lighting->LightingActive) {
        count = std::min(lighting->PointLightCount, SceneLightingData::MaxPointLights);
        if (count > 0 && lighting->PointLights[0].Params.y > 0.5f) {
            shadowLightActive = 1;
        }
        if (count > 0) {
            std::copy_n(lighting->PointLights.begin(), count, s_PointLightUploadScratch.PointLights.begin());
        }
    }

    s_PointLightUploadScratch.Header = { static_cast<int>(count), shadowLightActive, 0, 0 };
    const uint32_t uploadBytes = static_cast<uint32_t>(sizeof(glm::ivec4)) +
                                 count * static_cast<uint32_t>(sizeof(PointLightUniform));

    // Deduplicate uploads: skip glBufferSubData when lighting payload is identical
    if (s_HasUploadedPointLights &&
        std::memcmp(&s_PointLightUploadScratch, &s_LastUploadedPointLights, uploadBytes) == 0) {
        return;
    }

    s_PointLightUBO->SetData(&s_PointLightUploadScratch, uploadBytes, 0);
    std::memcpy(&s_LastUploadedPointLights, &s_PointLightUploadScratch, uploadBytes);
    s_HasUploadedPointLights = true;
    ++s_PointLightUploadCount;
}

uint64_t Renderer::GetPointLightUploadCount() {
    return s_PointLightUploadCount;
}

void Renderer::ResetPointLightUploadCount() {
    s_PointLightUploadCount = 0;
    s_HasUploadedPointLights = false;
    std::memset(&s_LastUploadedPointLights, 0, sizeof(PointLightUBOBlock));
}

void Renderer::UploadSceneUBO(const SceneLightingData* lighting, const SceneWindData* wind) {
    if (!s_SceneUBO) {
        return;
    }

    s_SceneUploadScratch = SceneUBOBlock{};
    if (lighting && lighting->LightingActive) {
        s_SceneUploadScratch.LightSpaceMatrix = lighting->LightSpaceMatrix;
        s_SceneUploadScratch.TorchLightMatrices = lighting->TorchLightMatrices;
        s_SceneUploadScratch.SunDirIntensity = glm::vec4(lighting->SunDirection, lighting->SunIntensity);
        s_SceneUploadScratch.SunColorShadowTexel = glm::vec4(lighting->SunColor, lighting->ShadowMapTexelSize);
        s_SceneUploadScratch.AmbientColorIntensity = glm::vec4(lighting->AmbientColor, lighting->AmbientIntensity);

        const bool dirShadows = (lighting->ShadowsEnabled && lighting->ShadowMapTextureID != 0);
        const bool torchShadows = (lighting->TorchShadowsEnabled && lighting->TorchShadowMapTextureID != 0);
        s_SceneUploadScratch.ShadowParams = glm::vec4(
            dirShadows ? 1.0f : 0.0f,
            lighting->ShadowSoftness,
            lighting->ShadowBias,
            torchShadows ? 1.0f : 0.0f
        );
        s_SceneUploadScratch.TorchShadowPosRadius = lighting->TorchShadowPosRadius;
        s_SceneUploadScratch.TorchShadowParams = glm::vec4(
            lighting->TorchShadowTexelSize.x,
            lighting->TorchShadowTexelSize.y,
            lighting->TorchShadowSoftness,
            lighting->TorchShadowBias
        );
    } else if (s_HasUploadedSceneUBO && lighting == nullptr && wind != nullptr) {
        // Preserve previous lighting fields when shadow pass updates only wind before main lighting is ready
        s_SceneUploadScratch = s_LastUploadedSceneUBO;
    }

    if (wind) {
        s_SceneUploadScratch.WindParamsA = glm::vec4(
            wind->WindActive ? 1.0f : 0.0f,
            wind->TimeSeconds,
            wind->Strength,
            wind->Speed
        );
        s_SceneUploadScratch.WindParamsB = glm::vec4(
            std::clamp(wind->Gustiness, 0.0f, 1.0f),
            wind->GustFrequency,
            0.0f,
            0.0f
        );
    } else if (s_HasUploadedSceneUBO) {
        // Internal lighting-only BeginScene calls do not carry wind; preserve synced SceneUBO wind fields
        s_SceneUploadScratch.WindParamsA = s_LastUploadedSceneUBO.WindParamsA;
        s_SceneUploadScratch.WindParamsB = s_LastUploadedSceneUBO.WindParamsB;
    }

    constexpr uint32_t uploadBytes = static_cast<uint32_t>(sizeof(SceneUBOBlock));
    if (s_HasUploadedSceneUBO &&
        std::memcmp(&s_SceneUploadScratch, &s_LastUploadedSceneUBO, uploadBytes) == 0) {
        return;
    }

    s_SceneUBO->SetData(&s_SceneUploadScratch, uploadBytes, 0);
    std::memcpy(&s_LastUploadedSceneUBO, &s_SceneUploadScratch, uploadBytes);
    s_HasUploadedSceneUBO = true;
    ++s_SceneUBOUploadCount;
}

uint64_t Renderer::GetSceneUBOUploadCount() {
    return s_SceneUBOUploadCount;
}

void Renderer::ResetSceneUBOUploadCount() {
    s_SceneUBOUploadCount = 0;
    s_HasUploadedSceneUBO = false;
    std::memset(&s_LastUploadedSceneUBO, 0, sizeof(SceneUBOBlock));
}

void Renderer::BindFramebuffer(uint32_t fboID) {
    if (s_State.BoundFramebuffer == fboID) {
        return;
    }
    s_State.BoundFramebuffer = fboID;
    if (glad_glBindFramebuffer != nullptr) {
        glBindFramebuffer(GL_FRAMEBUFFER, fboID);
    }
}

uint32_t Renderer::GetBoundFramebuffer() noexcept {
    return s_State.BoundFramebuffer;
}

void Renderer::SetViewport(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    const int32_t w = static_cast<int32_t>(width);
    const int32_t h = static_cast<int32_t>(height);
    if (s_State.Viewport[0] == x && s_State.Viewport[1] == y &&
        s_State.Viewport[2] == w && s_State.Viewport[3] == h) {
        return;
    }
    s_State.Viewport = { x, y, w, h };
    if (glad_glViewport != nullptr) {
        glViewport(static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(w), static_cast<GLsizei>(h));
    }
}

std::array<int32_t, 4> Renderer::GetViewport() noexcept {
    return s_State.Viewport;
}

void Renderer::SetScissorTest(bool enabled) {
    if (s_State.ScissorEnabled == enabled) {
        return;
    }
    s_State.ScissorEnabled = enabled;
    if (glad_glEnable == nullptr || glad_glDisable == nullptr) {
        return;
    }
    if (enabled) {
        glEnable(GL_SCISSOR_TEST);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

bool Renderer::GetScissorTest() noexcept {
    return s_State.ScissorEnabled;
}

void Renderer::SetScissorBox(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    const int32_t w = static_cast<int32_t>(width);
    const int32_t h = static_cast<int32_t>(height);
    if (s_State.ScissorBox[0] == x && s_State.ScissorBox[1] == y &&
        s_State.ScissorBox[2] == w && s_State.ScissorBox[3] == h) {
        return;
    }
    s_State.ScissorBox = { x, y, w, h };
    if (glad_glScissor != nullptr) {
        glScissor(static_cast<GLint>(x), static_cast<GLint>(y), static_cast<GLsizei>(w), static_cast<GLsizei>(h));
    }
}

std::array<int32_t, 4> Renderer::GetScissorBox() noexcept {
    return s_State.ScissorBox;
}

void Renderer::UseProgram(uint32_t programID) {
    if (s_State.CurrentProgram == programID) {
        return;
    }
    s_State.CurrentProgram = programID;
    if (glad_glUseProgram != nullptr) {
        glUseProgram(programID);
    }
}

uint32_t Renderer::GetCurrentProgram() noexcept {
    return s_State.CurrentProgram;
}

void Renderer::BindVertexArray(uint32_t vaoID) {
    if (s_State.BoundVAO == vaoID) {
        return;
    }
    s_State.BoundVAO = vaoID;
    if (glad_glBindVertexArray != nullptr) {
        glBindVertexArray(vaoID);
    }
}

uint32_t Renderer::GetBoundVertexArray() noexcept {
    return s_State.BoundVAO;
}

void Renderer::SetDepthTest(bool enabled) {
    if (s_State.DepthTestEnabled == enabled) {
        return;
    }
    s_State.DepthTestEnabled = enabled;
    if (glad_glEnable == nullptr || glad_glDisable == nullptr) {
        return;
    }
    if (enabled) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
}

bool Renderer::GetDepthTest() noexcept {
    return s_State.DepthTestEnabled;
}

void Renderer::SetDepthFunc(uint32_t func) {
    if (s_State.DepthFunc == func) {
        return;
    }
    s_State.DepthFunc = func;
    if (glad_glDepthFunc != nullptr) {
        glDepthFunc(static_cast<GLenum>(func));
    }
}

uint32_t Renderer::GetDepthFunc() noexcept {
    return s_State.DepthFunc;
}

void Renderer::SetDepthMask(bool writeEnabled) {
    if (s_State.DepthMaskEnabled == writeEnabled) {
        return;
    }
    s_State.DepthMaskEnabled = writeEnabled;
    if (glad_glDepthMask != nullptr) {
        glDepthMask(writeEnabled ? GL_TRUE : GL_FALSE);
    }
}

bool Renderer::GetDepthMask() noexcept {
    return s_State.DepthMaskEnabled;
}

void Renderer::SetBlend(bool enabled) {
    if (s_State.BlendEnabled == enabled) {
        return;
    }
    s_State.BlendEnabled = enabled;
    if (glad_glEnable == nullptr || glad_glDisable == nullptr) {
        return;
    }
    if (enabled) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
}

bool Renderer::GetBlend() noexcept {
    return s_State.BlendEnabled;
}

void Renderer::SetBlendFunc(uint32_t src, uint32_t dst) {
    SetBlendFuncSeparate(src, dst, src, dst);
}

void Renderer::SetBlendFuncSeparate(uint32_t srcRGB, uint32_t dstRGB, uint32_t srcAlpha, uint32_t dstAlpha) {
    if (s_State.BlendSrcRGB == srcRGB && s_State.BlendDstRGB == dstRGB &&
        s_State.BlendSrcAlpha == srcAlpha && s_State.BlendDstAlpha == dstAlpha) {
        return;
    }
    s_State.BlendSrcRGB = srcRGB;
    s_State.BlendDstRGB = dstRGB;
    s_State.BlendSrcAlpha = srcAlpha;
    s_State.BlendDstAlpha = dstAlpha;
    if (glad_glBlendFuncSeparate != nullptr) {
        glBlendFuncSeparate(static_cast<GLenum>(srcRGB),
                            static_cast<GLenum>(dstRGB),
                            static_cast<GLenum>(srcAlpha),
                            static_cast<GLenum>(dstAlpha));
    } else if (glad_glBlendFunc != nullptr) {
        glBlendFunc(static_cast<GLenum>(srcRGB), static_cast<GLenum>(dstRGB));
    }
}

void Renderer::GetBlendFuncSeparate(uint32_t& srcRGB, uint32_t& dstRGB, uint32_t& srcAlpha, uint32_t& dstAlpha) noexcept {
    srcRGB = s_State.BlendSrcRGB;
    dstRGB = s_State.BlendDstRGB;
    srcAlpha = s_State.BlendSrcAlpha;
    dstAlpha = s_State.BlendDstAlpha;
}

void Renderer::SetBlendColor(float r, float g, float b, float a) {
    if (s_State.BlendColor[0] == r && s_State.BlendColor[1] == g &&
        s_State.BlendColor[2] == b && s_State.BlendColor[3] == a) {
        return;
    }
    s_State.BlendColor = { r, g, b, a };
    if (glad_glBlendColor != nullptr) {
        glBlendColor(r, g, b, a);
    }
}

void Renderer::SetPolygonOffset(bool enabled, float factor, float units) {
    if (s_State.PolygonOffsetEnabled != enabled) {
        s_State.PolygonOffsetEnabled = enabled;
        if (glad_glEnable != nullptr && glad_glDisable != nullptr) {
            if (enabled) {
                glEnable(GL_POLYGON_OFFSET_FILL);
            } else {
                glDisable(GL_POLYGON_OFFSET_FILL);
            }
        }
    }
    if (enabled && (s_State.PolygonOffsetFactor != factor || s_State.PolygonOffsetUnits != units)) {
        s_State.PolygonOffsetFactor = factor;
        s_State.PolygonOffsetUnits = units;
        if (glad_glPolygonOffset != nullptr) {
            glPolygonOffset(factor, units);
        }
    }
}

void Renderer::SetClearColor(const glm::vec4& color) {
    if (s_State.ClearColor == color) {
        return;
    }
    s_State.ClearColor = color;
    if (glad_glClearColor != nullptr) {
        glClearColor(color.r, color.g, color.b, color.a);
    }
}

void Renderer::Clear() {
    SetDepthMask(true);
    if (glad_glClear != nullptr) {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
}

void Renderer::SetLineWidth(float width) {
    const float clamped = std::clamp(width, s_State.AliasedLineWidthRange[0], s_State.AliasedLineWidthRange[1]);
    if (s_State.LineWidth == clamped) {
        return;
    }
    s_State.LineWidth = clamped;
    if (glad_glLineWidth != nullptr) {
        glLineWidth(clamped);
    }
}

std::array<float, 2> Renderer::GetAliasedLineWidthRange() noexcept {
    return s_State.AliasedLineWidthRange;
}

void Renderer::SetUnpackAlignment(int32_t alignment) {
    if (s_State.UnpackAlignment == alignment) {
        return;
    }
    s_State.UnpackAlignment = alignment;
    if (glad_glPixelStorei != nullptr) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, static_cast<GLint>(alignment));
    }
}

int32_t Renderer::GetUnpackAlignment() noexcept {
    return s_State.UnpackAlignment;
}

void Renderer::SetActiveTexture(uint32_t slot) {
    const uint32_t safeSlot = std::min(slot, MaxTextureUnits - 1u);
    if (s_State.ActiveTextureUnit == safeSlot) {
        return;
    }
    s_State.ActiveTextureUnit = safeSlot;
    if (glad_glActiveTexture != nullptr) {
        glActiveTexture(GL_TEXTURE0 + safeSlot);
    }
}

uint32_t Renderer::GetActiveTexture() noexcept {
    return s_State.ActiveTextureUnit;
}

void Renderer::BindTexture2D(uint32_t slot, uint32_t textureID) {
    const uint32_t safeSlot = std::min(slot, MaxTextureUnits - 1u);
    if (s_State.BoundTextures2D[safeSlot] == textureID) {
        return;
    }
    SetActiveTexture(safeSlot);
    s_State.BoundTextures2D[safeSlot] = textureID;
    if (glad_glBindTexture != nullptr) {
        glBindTexture(GL_TEXTURE_2D, textureID);
    }
}

void Renderer::BindTexture2D(uint32_t textureID) {
    BindTexture2D(s_State.ActiveTextureUnit, textureID);
}

uint32_t Renderer::GetBoundTexture2D(uint32_t slot) noexcept {
    const uint32_t safeSlot = std::min(slot, MaxTextureUnits - 1u);
    return s_State.BoundTextures2D[safeSlot];
}

void Renderer::BindTexture2DArray(uint32_t slot, uint32_t textureID) {
    const uint32_t safeSlot = std::min(slot, MaxTextureUnits - 1u);
    if (s_State.BoundTextures2DArray[safeSlot] == textureID) {
        return;
    }
    SetActiveTexture(safeSlot);
    s_State.BoundTextures2DArray[safeSlot] = textureID;
    if (glad_glBindTexture != nullptr) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, textureID);
    }
}

void Renderer::BindTexture2DArray(uint32_t textureID) {
    BindTexture2DArray(s_State.ActiveTextureUnit, textureID);
}

void Renderer::InvalidateCachedTexture(uint32_t textureID) noexcept {
    if (textureID == 0) {
        return;
    }
    for (uint32_t& id : s_State.BoundTextures2D) {
        if (id == textureID) {
            id = 0;
        }
    }
    for (uint32_t& id : s_State.BoundTextures2DArray) {
        if (id == textureID) {
            id = 0;
        }
    }
}

void Renderer::InvalidateCachedFramebuffer(uint32_t fboID) noexcept {
    if (fboID != 0 && s_State.BoundFramebuffer == fboID) {
        s_State.BoundFramebuffer = 0;
    }
}

void Renderer::InvalidateCachedProgram(uint32_t programID) noexcept {
    if (programID != 0 && s_State.CurrentProgram == programID) {
        s_State.CurrentProgram = 0;
    }
}

void Renderer::InvalidateCachedVertexArray(uint32_t vaoID) noexcept {
    if (vaoID != 0 && s_State.BoundVAO == vaoID) {
        s_State.BoundVAO = 0;
    }
}

void Renderer::DrawIndexed(const std::shared_ptr<VertexArray>& vertexArray, uint32_t indexCount, uint32_t baseVertex) {
    if (!vertexArray) {
        return;
    }
    uint32_t count = indexCount;
    if (count == 0) {
        const auto& ib = vertexArray->GetIndexBuffer();
        if (!ib) {
            return;
        }
        count = ib->GetCount();
    }
    if (count == 0) {
        return;
    }

    if (baseVertex == 0 || glad_glDrawElementsBaseVertex == nullptr) {
        if (glad_glDrawElements != nullptr) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_INT, nullptr);
        }
    } else {
        glDrawElementsBaseVertex(GL_TRIANGLES,
                                 static_cast<GLsizei>(count),
                                 GL_UNSIGNED_INT,
                                 nullptr,
                                 static_cast<GLint>(baseVertex));
    }
}

} // namespace Engine
