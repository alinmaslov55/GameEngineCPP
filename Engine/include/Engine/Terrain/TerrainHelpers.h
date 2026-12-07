#ifndef SCENE_TERRAINHELPERS_H
#define SCENE_TERRAINHELPERS_H

#include "Engine/Terrain/TerrainComponent.h"
#include "Engine/Terrain/SurfaceSample.h"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

namespace Engine::TerrainHelpers {

void SetLayerTexture(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                     uint32_t layerIndex,
                     const std::shared_ptr<Texture>& texture);

void SetLayerTexturePath(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                         uint32_t layerIndex,
                         const std::string& path);

void SetLayerHeightMapPath(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                           uint32_t layerIndex,
                           const std::string& path);

void SetLayerNormalMapPath(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                           uint32_t layerIndex,
                           const std::string& path);

void SetLayerTilingScale(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                         uint32_t layerIndex,
                         float tilingScale) noexcept;

void SetLayerGlossiness(std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                        uint32_t layerIndex,
                        float glossiness) noexcept;

[[nodiscard]] uint64_t ComputeLayerSignatureHash(const TerrainLayer& layer, uint32_t layerIndex) noexcept;
[[nodiscard]] uint64_t ComputeLayerSetSignatureHash(
    const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers) noexcept;

[[nodiscard]] glm::u8vec4 ReadSplatRgbaTexel(const std::vector<uint8_t>& buffer,
                                             uint32_t width,
                                             uint32_t height,
                                             uint32_t px,
                                             uint32_t pz,
                                             const glm::u8vec4& fallback) noexcept;

[[nodiscard]] std::array<uint8_t, TerrainComponent::MaxLayers> ReadSplatTexel8(
    const std::vector<uint8_t>& splat0,
    const std::vector<uint8_t>& splat1,
    uint32_t width,
    uint32_t height,
    uint32_t px,
    uint32_t pz) noexcept;

bool WriteSplatTexel8(std::vector<uint8_t>& splat0,
                      std::vector<uint8_t>& splat1,
                      uint32_t width,
                      uint32_t height,
                      uint32_t px,
                      uint32_t pz,
                      const std::array<uint8_t, TerrainComponent::MaxLayers>& weights);

[[nodiscard]] SurfaceSample EvaluateSurfaceFromWeights8(
    std::array<float, TerrainComponent::MaxLayers> weights,
    float sumWeights,
    bool isBurning) noexcept;

[[nodiscard]] SurfaceSample EvaluateBilinearSurfaceSample(const std::vector<uint8_t>& splat0,
                                                          const std::vector<uint8_t>& splat1,
                                                          uint32_t width,
                                                          uint32_t height,
                                                          float fx,
                                                          float fz,
                                                          bool isBurning) noexcept;

} // namespace Engine::TerrainHelpers

#endif // SCENE_TERRAINHELPERS_H
