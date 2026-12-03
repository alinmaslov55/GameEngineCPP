#ifndef RENDERER_TERRAINRENDERER_H
#define RENDERER_TERRAINRENDERER_H

#include "Engine/Math/Frustum.h"
#include "Engine/Renderer/Cameras/PerspectiveCamera.h"
#include "Engine/Renderer/SceneLighting.h"
#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Terrain/Streaming/TerrainChunkManager.h"

#include <glm/glm.hpp>

namespace Engine {

class TerrainRenderer {
public:
    static void Init();
    static void Shutdown();

    static void SetBrushPreview(bool enabled,
                                const glm::vec2& worldCenterXZ = { 0.0f, 0.0f },
                                float radiusWorld = 1.0f,
                                float falloff = 0.65f);
    static void ClearBrushPreview();

    static void RenderTerrain(TerrainComponent& terrain,
                              const glm::vec3& origin,
                              const glm::vec3& scale,
                              const PerspectiveCamera& camera,
                              const SceneLightingData* lighting = nullptr);

    static void RenderChunkManager(TerrainChunkManager& chunkManager,
                                   float groundY,
                                   const PerspectiveCamera& camera,
                                   const SceneLightingData* lighting = nullptr);

    [[nodiscard]] static bool IsTerrainVisible(const Frustum& frustum,
                                               const glm::vec3& origin,
                                               float worldWidth,
                                               float worldDepth) noexcept;

    [[nodiscard]] static bool IsChunkVisible(const Frustum& frustum,
                                             const glm::vec3& chunkOrigin,
                                             float chunkSize) noexcept;

    static void SyncLayerTextures(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers);
    static void FlushAsyncLayerLoads();
    [[nodiscard]] static uint64_t ComputeLayerSetSignatureHash(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers) noexcept;
    [[nodiscard]] static size_t GetCachedLayerSetCount();
    [[nodiscard]] static uint64_t GetActiveLayerSetHash();
    [[nodiscard]] static bool IsActiveLayerSetReady();
    [[nodiscard]] static uint32_t GetLastRenderedChunkCount();
    [[nodiscard]] static uint32_t GetLastCulledChunkCount();
};

} // namespace Engine

#endif // RENDERER_TERRAINRENDERER_H
