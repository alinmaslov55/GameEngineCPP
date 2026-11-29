#ifndef RENDERER_RENDERER_H
#define RENDERER_RENDERER_H

#include "Engine/Renderer/RHI/VertexArray.h"
#include "Engine/Renderer/SceneLighting.h"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>

namespace Engine {

class Renderer {
public:
    static constexpr uint32_t MaxTextureUnits = 32;

    static void Init();
    static void Shutdown();
    static void RestoreBaselineState();

    static void UploadPointLights(const SceneLightingData* lighting);
    static uint64_t GetPointLightUploadCount();
    static void ResetPointLightUploadCount();

    static void UploadSceneUBO(const SceneLightingData* lighting, const SceneWindData* wind);
    static uint64_t GetSceneUBOUploadCount();
    static void ResetSceneUBOUploadCount();

    static void BindFramebuffer(uint32_t fboID);
    [[nodiscard]] static uint32_t GetBoundFramebuffer() noexcept;

    static void SetViewport(int32_t x, int32_t y, uint32_t width, uint32_t height);
    [[nodiscard]] static std::array<int32_t, 4> GetViewport() noexcept;

    static void SetScissorTest(bool enabled);
    [[nodiscard]] static bool GetScissorTest() noexcept;
    static void SetScissorBox(int32_t x, int32_t y, uint32_t width, uint32_t height);
    [[nodiscard]] static std::array<int32_t, 4> GetScissorBox() noexcept;

    static void UseProgram(uint32_t programID);
    [[nodiscard]] static uint32_t GetCurrentProgram() noexcept;

    static void BindVertexArray(uint32_t vaoID);
    [[nodiscard]] static uint32_t GetBoundVertexArray() noexcept;

    static void SetDepthTest(bool enabled);
    [[nodiscard]] static bool GetDepthTest() noexcept;
    static void SetDepthFunc(uint32_t func);
    [[nodiscard]] static uint32_t GetDepthFunc() noexcept;
    static void SetDepthMask(bool writeEnabled);
    [[nodiscard]] static bool GetDepthMask() noexcept;

    static void SetBlend(bool enabled);
    [[nodiscard]] static bool GetBlend() noexcept;
    static void SetBlendFunc(uint32_t src, uint32_t dst);
    static void SetBlendFuncSeparate(uint32_t srcRGB, uint32_t dstRGB, uint32_t srcAlpha, uint32_t dstAlpha);
    static void GetBlendFuncSeparate(uint32_t& srcRGB, uint32_t& dstRGB, uint32_t& srcAlpha, uint32_t& dstAlpha) noexcept;
    static void SetBlendColor(float r, float g, float b, float a);

    static void SetPolygonOffset(bool enabled, float factor = 1.0f, float units = 1.0f);
    static void SetClearColor(const glm::vec4& color);
    static void Clear();

    static void SetLineWidth(float width);
    [[nodiscard]] static std::array<float, 2> GetAliasedLineWidthRange() noexcept;

    static void SetUnpackAlignment(int32_t alignment);
    [[nodiscard]] static int32_t GetUnpackAlignment() noexcept;

    static void SetActiveTexture(uint32_t slot);
    [[nodiscard]] static uint32_t GetActiveTexture() noexcept;
    static void BindTexture2D(uint32_t slot, uint32_t textureID);
    static void BindTexture2D(uint32_t textureID);
    [[nodiscard]] static uint32_t GetBoundTexture2D(uint32_t slot) noexcept;
    static void BindTexture2DArray(uint32_t slot, uint32_t textureID);
    static void BindTexture2DArray(uint32_t textureID);

    static void InvalidateCachedTexture(uint32_t textureID) noexcept;
    static void InvalidateCachedFramebuffer(uint32_t fboID) noexcept;
    static void InvalidateCachedProgram(uint32_t programID) noexcept;
    static void InvalidateCachedVertexArray(uint32_t vaoID) noexcept;

    static void DrawIndexed(const std::shared_ptr<VertexArray>& vertexArray, uint32_t indexCount = 0, uint32_t baseVertex = 0);
};

} // namespace Engine

#endif // RENDERER_RENDERER_H
