#ifndef RENDERER_RENDERER2D_H
#define RENDERER_RENDERER2D_H

#include "Engine/Renderer/Cameras/OrthographicCamera.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/SubTexture2D.h"
#include "Engine/Renderer/StandeeCommand.h"
#include "Engine/Particles/ParticleSystem.h"
#include "Engine/Math/BillboardMath.h"

#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <span>

namespace Engine {

[[nodiscard]] uint32_t PackColorRGBA8(const glm::vec4& color) noexcept;
[[nodiscard]] glm::u16vec4 PackColorRGBA16F(const glm::vec4& color) noexcept;

struct QuadVertex {
    glm::vec3 Position;
    glm::u16vec4 Color;   // Packed RGBA16F (8B, preserves HDR/overbright UI tints cleanly)
    glm::vec2 TexCoord;
    float TexIndex;
    float AlphaCutoff;
    float Emissive;     // < 0.0 = unlit; >= 0.0 = lit + self-illumination multiplier
    float ShadowOffset; // World-space receiver offset along -SunDirection to prevent billboard self-shadowing
    glm::vec3 WindParams; // x = top-anchored sway weight, y = anchor spatial phase, z = proximity bend (m)
    glm::vec4 CutoutFX; // x = DissolveAmount [0..1], y = FlashAmount [0..1], z = FlashColorMode/Packed, w = DissolveEdgeWidth
};
static_assert(sizeof(QuadVertex) == 72, "QuadVertex layout size must be 72 bytes");

struct SlimQuadVertex {
    glm::vec3 Position;
    glm::u16vec4 Color;
    glm::vec2 TexCoord;
    float TexIndex;
};
static_assert(sizeof(SlimQuadVertex) == 32, "SlimQuadVertex layout size must be 32 bytes");

struct LineVertex {
    glm::vec3 Position;
    glm::vec4 Color;
};
static_assert(sizeof(LineVertex) == 28, "LineVertex layout size must be 28 bytes");

class Renderer2D {
public:
    enum class BatchShaderVariant : uint8_t {
        Cutout = 0,
        Shadow,
        Particle,
        UI,
        OpaqueGround,
        Count
    };

    static void Init();
    static void Shutdown();
    [[nodiscard]] static bool IsInitialized() noexcept;

    static void BeginScene(const PerspectiveCamera& camera, bool depthTest = true, float defaultAlphaCutoff = 0.0f,
                           BatchShaderVariant variant = BatchShaderVariant::Cutout);
    static void BeginScene(const PerspectiveCamera& camera, const SceneLightingData& lighting, bool depthTest = true,
                           float defaultAlphaCutoff = 0.0f, BatchShaderVariant variant = BatchShaderVariant::Cutout);
    static void BeginShadowPass(const glm::mat4& lightSpaceMatrix, float defaultAlphaCutoff = 0.15f);
    static void BeginScene(const OrthographicCamera& camera);
    static void BeginScene(const glm::mat4& projectionMatrix, bool depthTest = false, float defaultAlphaCutoff = 0.0f,
                           BatchShaderVariant variant = BatchShaderVariant::UI);
    static void EndScene();
    static void Flush();
    static void NextBatch();

    static void SetDefaultAlphaCutoff(float alphaCutoff);
    static void SetWindData(const SceneWindData& wind);

    // Draw a center-pivoted quad using a 4x4 transform matrix (ground tiles, decals, 2D UI)
    // Note: emissive < 0.0f renders the quad unlit; emissive >= 0.0f adds self-glow on top of scene lighting
    static void DrawQuad(const glm::mat4& transform, const glm::vec4& color, float alphaCutoff = -1.0f, float emissive = 0.0f, float shadowReceiverOffset = 0.02f);
    static void DrawQuad(const glm::mat4& transform, const std::shared_ptr<Texture>& texture, const glm::vec4& tintColor = glm::vec4(1.0f), float alphaCutoff = -1.0f, float emissive = 0.0f, float shadowReceiverOffset = 0.02f);
    static void DrawQuad(const glm::mat4& transform, const std::shared_ptr<SubTexture2D>& subTexture, const glm::vec4& tintColor = glm::vec4(1.0f), float alphaCutoff = -1.0f, float emissive = 0.0f, float shadowReceiverOffset = 0.02f);

    // Draw an arbitrary 4-vertex quad using explicit positions and texture coordinates (UI widgets, 9-slice, gauges)
    static void DrawQuad(const glm::vec3 positions[4],
                         const glm::vec2 texCoords[4],
                         const std::shared_ptr<Texture>& texture,
                         const glm::vec4& tintColor = glm::vec4(1.0f));
    static void DrawQuad(const glm::vec3 positions[4],
                         const glm::vec2 texCoords[4],
                         const Texture* texture,
                         const glm::vec4& tintColor = glm::vec4(1.0f));
    static void DrawQuad(const glm::vec3 positions[4],
                         const glm::vec2 texCoords[4],
                         const glm::vec4& tintColor = glm::vec4(1.0f));

    // Draw a ground-plane XZ aligned tile directly bypassing 4x4 matrix multiplications
    static void DrawGroundTile(const glm::vec3& center,
                               const glm::vec2& sizeXZ,
                               const std::shared_ptr<SubTexture2D>& subTexture,
                               const glm::vec4& tintColor = glm::vec4(1.0f),
                               float alphaCutoff = 0.0f,
                               float emissive = 0.0f,
                               float shadowReceiverOffset = 0.02f,
                               float rotationYRadians = 0.0f);
    static void DrawGroundTile(const glm::vec3& center,
                               const glm::vec2& sizeXZ,
                               const std::shared_ptr<Texture>& texture,
                               const glm::vec4& tintColor = glm::vec4(1.0f),
                               float alphaCutoff = 0.0f,
                               float emissive = 0.0f,
                               float shadowReceiverOffset = 0.02f,
                               float rotationYRadians = 0.0f);
    static void DrawGroundTile(const glm::vec3& center,
                               const glm::vec2& sizeXZ,
                               const glm::vec4& color = glm::vec4(1.0f),
                               float alphaCutoff = 0.0f,
                               float emissive = 0.0f,
                               float shadowReceiverOffset = 0.02f,
                               float rotationYRadians = 0.0f);

    // Draw a bottom-center anchored 3D upright billboard ("cardboard standee")
    static void DrawBillboard(const glm::vec3& anchorPosition,
                              const glm::vec2& size,
                              const glm::vec3& rightAxis,
                              const glm::vec3& upAxis,
                              float rotationZDegrees,
                              const glm::vec4& color,
                              float alphaCutoff = -1.0f,
                              float emissive = 0.0f,
                              float shadowReceiverOffset = 0.48f,
                              float windSwayWeight = 0.0f,
                              float windSpatialPhase = 0.0f,
                              float proximityBend = 0.0f);

    static void DrawBillboard(const glm::vec3& anchorPosition,
                              const glm::vec2& size,
                              const glm::vec3& rightAxis,
                              const glm::vec3& upAxis,
                              float rotationZDegrees,
                              const std::shared_ptr<Texture>& texture,
                              const glm::vec4& tintColor = glm::vec4(1.0f),
                              float alphaCutoff = -1.0f,
                              float emissive = 0.0f,
                              float shadowReceiverOffset = 0.48f,
                              float windSwayWeight = 0.0f,
                              float windSpatialPhase = 0.0f,
                              float proximityBend = 0.0f);

    static void DrawBillboard(const glm::vec3& anchorPosition,
                              const glm::vec2& size,
                              const glm::vec3& rightAxis,
                              const glm::vec3& upAxis,
                              float rotationZDegrees,
                              const std::shared_ptr<SubTexture2D>& subTexture,
                              const glm::vec4& tintColor = glm::vec4(1.0f),
                              float alphaCutoff = -1.0f,
                              float emissive = 0.0f,
                              float shadowReceiverOffset = 0.48f,
                              float windSwayWeight = 0.0f,
                              float windSpatialPhase = 0.0f,
                              float proximityBend = 0.0f);

    // 3D & 2.5D Debug Wireframe Rendering
    static void DrawDebugLine3D(const glm::vec3& p0, const glm::vec3& p1, const glm::vec4& color);
    static void DrawDebugWireCircleXZ(const glm::vec3& center, float radius, const glm::vec4& color, uint32_t segments = 32);
    static void DrawDebugWireBoxXZ(const glm::vec3& center, const glm::vec2& sizeXZ, float yawRad, const glm::vec4& color);
    static void DrawDebugWireArcXZ(const glm::vec3& origin, const glm::vec2& forwardXZ, float radius, float halfAngleDeg, const glm::vec4& color);

    static void SetLineWidth(float width);
    [[nodiscard]] static float GetLineWidth() noexcept;

    // Per-frame batch rendering statistics
    struct Statistics {
        uint32_t DrawCalls = 0;
        uint32_t QuadCount = 0;
        uint32_t LineCount = 0;
        uint32_t RingBufferVBOOffset = 0;

        [[nodiscard]] uint32_t GetTotalVertexCount() const noexcept;
        [[nodiscard]] uint32_t GetTotalIndexCount() const noexcept;
    };

    static void ResetStats();
    [[nodiscard]] static Statistics GetStats();

    // Parallel batch rendering for standees and particles
    static void DrawStandeesParallel(std::span<const StandeeRenderCommand> commands,
                                     const glm::vec3& camRight,
                                     const glm::vec3& camUp,
                                     const glm::vec3& camRightXZ,
                                     bool isShadowPass,
                                     bool isTorchShadowPass = false,
                                     bool isSilhouettePass = false);

    static void DrawStandeesTorchShadowParallel(std::span<const StandeeRenderCommand> commands,
                                                const glm::vec3& torchWorldPos);

    static void DrawParticlesParallel(const ParticleSystem::Particle* particles,
                                      uint32_t count,
                                      const glm::vec3& camRight,
                                      const glm::vec3& camUp,
                                      float emissive,
                                      const Texture* texture = nullptr,
                                      ParticleOrientation orientation = ParticleOrientation::CameraBillboard,
                                      const FlipbookConfig& flipbook = {});

private:
    static void StartBatch();
    static void FlushQuads();
    static void FlushLines();
    static void ApplyLightingUniforms(const SceneLightingData* lighting);
    static void ApplyWindUniforms(const SceneWindData* wind);
    static void SubmitVertices(const glm::vec3 positions[4],
                               uint32_t rendererTextureID,
                               const glm::vec2 texCoords[4],
                               const glm::vec4& tintColor,
                               float alphaCutoff,
                               float emissive,
                               float shadowReceiverOffset,
                               const glm::vec3 windParams[4]);
    static void SubmitQuad(const glm::mat4& transform,
                           uint32_t rendererTextureID,
                           const glm::vec2 texCoords[4],
                           const glm::vec4& tintColor,
                           float alphaCutoff,
                           float emissive,
                           float shadowReceiverOffset);
};

} // namespace Engine

#endif // RENDERER_RENDERER2D_H
