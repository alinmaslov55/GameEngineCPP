#include "Engine/Renderer/Terrain/TerrainRenderer.h"
#include "Engine/Renderer/Textures/DDSLoader.h"
#include "Engine/Renderer/RHI/Buffer.h"
#include "Engine/Renderer/RHI/Renderer.h"
#include "Engine/Renderer/RHI/Shader.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/Texture2DArray.h"
#include "Engine/Renderer/RHI/VertexArray.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Terrain/TerrainHelpers.h"
#include "Engine/Utils/Logger.h"

#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine {

namespace {

constexpr uint32_t kMaxSlicesPerFrame = 2;
constexpr uint32_t kGLCompressedRG_RGTC2 = 0x8DBD;
constexpr uint32_t kGLCompressedSignedRG_RGTC2 = 0x8DBE;
constexpr uint32_t kGLCompressedRGBA_BPTC_UNORM = 0x8E8C;
constexpr uint32_t kGLCompressedSRGB_Alpha_BPTC_UNORM = 0x8E8D;

bool IsBC7Format(uint32_t glFormat) noexcept {
    return glFormat == kGLCompressedRGBA_BPTC_UNORM || glFormat == kGLCompressedSRGB_Alpha_BPTC_UNORM;
}

bool IsBC5Format(uint32_t glFormat) noexcept {
    return glFormat == kGLCompressedRG_RGTC2 || glFormat == kGLCompressedSignedRG_RGTC2;
}

struct TerrainVertex {
    glm::vec3 LocalPosition;
    glm::vec2 SplatUV;
};

static const std::array<glm::u8vec4, TerrainComponent::MaxLayers> kFallbackLayerColors = {{
    glm::u8vec4( 62,  98,  66, 255), // 0: Grass
    glm::u8vec4(112, 104,  98, 255), // 1: Ash
    glm::u8vec4( 34,  28,  42, 255), // 2: Tar
    glm::u8vec4(186, 184, 174, 255), // 3: Chalk
    glm::u8vec4(108, 114, 122, 255), // 4: Cobblestone
    glm::u8vec4( 46,  42,  40, 255), // 5: Scorched Ash
    glm::u8vec4( 72,  48,  38, 255), // 6: Spare 1
    glm::u8vec4( 90,  86,  78, 255)  // 7: Spare 2
}};

struct AsyncLayerBuildState {
    struct LayerResult {
        PackedTerrainSlice AlbedoHeight;
        PackedTerrainSlice NormalGloss;
        bool HasAlbedoSource = false;
        bool HasNormalSource = false;
    };

    std::atomic<bool> Cancelled{ false };
    std::atomic<uint32_t> CompletedLayers{ 0 };
    std::vector<JobHandle> WorkerJobs;
    std::array<LayerResult, TerrainComponent::MaxLayers> Results{};
    bool StorageAllocated = false;
    uint32_t NextUploadLayer = 0;
};

struct TerrainLayerSetEntry {
    uint64_t SetHash = 0;
    std::shared_ptr<Texture2DArray> AlbedoHeightArray;
    std::shared_ptr<Texture2DArray> NormalRoughnessArray;
    std::array<uint64_t, TerrainComponent::MaxLayers> LayerHashes{};
    uint64_t LastUsedFrame = 0;
    bool Ready = false;
    std::shared_ptr<AsyncLayerBuildState> AsyncState;
};

struct TerrainRendererStorage {
    std::shared_ptr<VertexArray> GroundVAO;
    std::shared_ptr<VertexBuffer> GroundVBO;
    std::shared_ptr<IndexBuffer> GroundIB;
    std::unordered_map<uint32_t, std::shared_ptr<VertexArray>> StitchedVAOs;
    std::shared_ptr<Shader> SplatShader;

    // Cache of up to 4 distinct layer sets to prevent multi-terrain cache thrashing
    std::unordered_map<uint64_t, std::unique_ptr<TerrainLayerSetEntry>> LayerSetCache;
    TerrainLayerSetEntry* ActiveLayerSet = nullptr;
    uint64_t FrameCounter = 0;

    // 1x1x8 fallback arrays rendered seamlessly while worker threads pack/stream the 1024x1024 arrays
    std::shared_ptr<Texture2DArray> FallbackAlbedoArray;
    std::shared_ptr<Texture2DArray> FallbackNormalArray;

    std::shared_ptr<Texture> FallbackSplatTex0;
    std::shared_ptr<Texture> FallbackSplatTex1;
    uint32_t FallbackShadowDepthID = 0;
    ~TerrainRendererStorage() {
        if (FallbackShadowDepthID != 0 && glad_glDeleteTextures != nullptr) {
            Renderer::InvalidateCachedTexture(FallbackShadowDepthID);
            glDeleteTextures(1, &FallbackShadowDepthID);
            FallbackShadowDepthID = 0;
        }
    }

    bool BrushPreviewEnabled = false;
    glm::vec2 BrushCenterXZ = { 0.0f, 0.0f };
    float BrushRadiusWorld = 1.25f;
    float BrushFalloff = 0.65f;

    uint32_t LastRenderedChunkCount = 0;
    uint32_t LastCulledChunkCount = 0;
};

std::unique_ptr<TerrainRendererStorage> s_TerrainData = nullptr;

void BuildLayerWorkerTask(uint32_t layerIndex,
                          const std::string& diffusePath,
                          const std::string& heightPath,
                          const std::string& normalPath,
                          AsyncLayerBuildState& state) {
    if (state.Cancelled.load(std::memory_order_acquire)) {
        state.CompletedLayers.fetch_add(1u, std::memory_order_release);
        return;
    }

    auto& out = state.Results[layerIndex];
    const ResolvedTerrainMaps resolved = TerrainTexturePacker::ResolveTerrainMapCompanions(
        diffusePath,
        heightPath,
        normalPath
    );
    const std::string& effectiveDiffuse = !resolved.DiffusePath.empty() ? resolved.DiffusePath : diffusePath;
    out.HasAlbedoSource = !effectiveDiffuse.empty() || !resolved.HeightPath.empty();
    out.HasNormalSource = !resolved.NormalPath.empty();

    bool loadedCompressedAlbedo = false;
    if (!effectiveDiffuse.empty() && resolved.HeightPath.empty() && DDSLoader::IsDDS(effectiveDiffuse)) {
        loadedCompressedAlbedo = TerrainTexturePacker::LoadCompressedDDSSlice(effectiveDiffuse, out.AlbedoHeight);
    }
    if (!loadedCompressedAlbedo) {
        if (TerrainTexturePacker::BuildAlbedoHeightSliceFromFiles(
                effectiveDiffuse,
                resolved.HeightPath,
                Texture2DArray::DefaultWidth,
                Texture2DArray::DefaultHeight,
                kFallbackLayerColors[layerIndex],
                out.AlbedoHeight.Data)) {
            out.AlbedoHeight.Width = Texture2DArray::DefaultWidth;
            out.AlbedoHeight.Height = Texture2DArray::DefaultHeight;
            out.AlbedoHeight.CompressedGLFormat = 0u;
            out.AlbedoHeight.MipCount = 1u;
        }
    }

    if (state.Cancelled.load(std::memory_order_acquire)) {
        state.CompletedLayers.fetch_add(1u, std::memory_order_release);
        return;
    }

    bool loadedCompressedNormal = false;
    if (!resolved.NormalPath.empty() && DDSLoader::IsDDS(resolved.NormalPath)) {
        loadedCompressedNormal = TerrainTexturePacker::LoadCompressedDDSSlice(resolved.NormalPath, out.NormalGloss);
    }
    if (!loadedCompressedNormal) {
        if (TerrainTexturePacker::BuildNormalGlossSliceFromFiles(
                resolved.NormalPath,
                1.0f,
                Texture2DArray::DefaultWidth,
                Texture2DArray::DefaultHeight,
                out.NormalGloss.Data)) {
            out.NormalGloss.Width = Texture2DArray::DefaultWidth;
            out.NormalGloss.Height = Texture2DArray::DefaultHeight;
            out.NormalGloss.CompressedGLFormat = 0u;
            out.NormalGloss.MipCount = 1u;
        }
    }

    ENGINE_CORE_DEBUG("TerrainRenderer: Worker packed layer {} (compressedAlbedo={}, compressedNormal={})",
                      layerIndex, loadedCompressedAlbedo, loadedCompressedNormal);
    state.CompletedLayers.fetch_add(1u, std::memory_order_release);
}

void AllocateLayerSetArrays(TerrainLayerSetEntry& entry, AsyncLayerBuildState& state) {
    ENGINE_CORE_TRACE_FUNC();
    // Check if all active albedo slices use a uniform pre-compressed BC7 DDS format
    bool hasCompressedAlbedo = false;
    bool compatibleCompressedAlbedo = true;
    uint32_t albedoW = 0, albedoH = 0, albedoFmt = 0, albedoMips = 1;
    for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
        const auto& res = state.Results[i];
        if (!res.HasAlbedoSource) {
            continue;
        }
        if (!res.AlbedoHeight.IsCompressed()) {
            compatibleCompressedAlbedo = false;
            break;
        }
        if (!hasCompressedAlbedo) {
            hasCompressedAlbedo = true;
            albedoW = res.AlbedoHeight.Width;
            albedoH = res.AlbedoHeight.Height;
            albedoFmt = res.AlbedoHeight.CompressedGLFormat;
            albedoMips = res.AlbedoHeight.MipCount;
        } else if (res.AlbedoHeight.Width != albedoW ||
                   res.AlbedoHeight.Height != albedoH ||
                   res.AlbedoHeight.CompressedGLFormat != albedoFmt ||
                   res.AlbedoHeight.MipCount != albedoMips) {
            compatibleCompressedAlbedo = false;
            break;
        }
    }

    if (hasCompressedAlbedo && compatibleCompressedAlbedo && IsBC7Format(albedoFmt)) {
        for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
            if (!state.Results[i].AlbedoHeight.IsCompressed()) {
                TerrainTexturePacker::BuildSolidBC7MipChain(
                    albedoW, albedoH, albedoMips, albedoFmt, kFallbackLayerColors[i], state.Results[i].AlbedoHeight
                );
            }
        }
        entry.AlbedoHeightArray = std::make_shared<Texture2DArray>(
            albedoW, albedoH, TerrainComponent::MaxLayers, albedoFmt, albedoMips, true, true
        );
    } else {
        if (hasCompressedAlbedo) {
            ENGINE_CORE_WARN("TerrainRenderer: Mixed/incompatible compressed albedo layers (fmt=0x{:X}); falling back to RGBA8 array",
                             albedoFmt);
        }
        entry.AlbedoHeightArray = std::make_shared<Texture2DArray>(
            Texture2DArray::DefaultWidth, Texture2DArray::DefaultHeight, TerrainComponent::MaxLayers, true, true
        );
    }

    // Check if all active normal slices use a uniform pre-compressed BC5/BC7 DDS format
    bool hasCompressedNormal = false;
    bool compatibleCompressedNormal = true;
    uint32_t normW = 0, normH = 0, normFmt = 0, normMips = 1;
    for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
        const auto& res = state.Results[i];
        if (!res.HasNormalSource) {
            continue;
        }
        if (!res.NormalGloss.IsCompressed()) {
            compatibleCompressedNormal = false;
            break;
        }
        if (!hasCompressedNormal) {
            hasCompressedNormal = true;
            normW = res.NormalGloss.Width;
            normH = res.NormalGloss.Height;
            normFmt = res.NormalGloss.CompressedGLFormat;
            normMips = res.NormalGloss.MipCount;
        } else if (res.NormalGloss.Width != normW ||
                   res.NormalGloss.Height != normH ||
                   res.NormalGloss.CompressedGLFormat != normFmt ||
                   res.NormalGloss.MipCount != normMips) {
            compatibleCompressedNormal = false;
            break;
        }
    }

    if (hasCompressedNormal && compatibleCompressedNormal && (normFmt == kGLCompressedRG_RGTC2 || IsBC7Format(normFmt))) {
        for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
            if (!state.Results[i].NormalGloss.IsCompressed()) {
                if (IsBC5Format(normFmt)) {
                    TerrainTexturePacker::BuildFlatBC5MipChain(
                        normW, normH, normMips, normFmt, state.Results[i].NormalGloss
                    );
                } else {
                    TerrainTexturePacker::BuildSolidBC7MipChain(
                        normW, normH, normMips, normFmt, glm::u8vec4(128, 128, 255, 255), state.Results[i].NormalGloss
                    );
                }
            }
        }
        entry.NormalRoughnessArray = std::make_shared<Texture2DArray>(
            normW, normH, TerrainComponent::MaxLayers, normFmt, normMips, true, true
        );
    } else {
        if (hasCompressedNormal) {
            ENGINE_CORE_WARN("TerrainRenderer: Mixed/incompatible compressed normal layers (fmt=0x{:X}); falling back to RGBA8 array",
                             normFmt);
        }
        entry.NormalRoughnessArray = std::make_shared<Texture2DArray>(
            Texture2DArray::DefaultWidth, Texture2DArray::DefaultHeight, TerrainComponent::MaxLayers, true, true
        );
    }

    state.StorageAllocated = true;
}

bool DecompressCompressedSliceToRGBA8(const PackedTerrainSlice& slice,
                                       uint32_t targetW,
                                       uint32_t targetH,
                                       const glm::u8vec4& fallbackColor,
                                       bool reconstructBC5Normal,
                                       std::vector<uint8_t>& outRgba8) {
    ENGINE_CORE_TRACE_FUNC();
    if (targetW == 0 || targetH == 0) {
        ENGINE_CORE_WARN("TerrainRenderer::DecompressCompressedSliceToRGBA8: Invalid target dimensions {}x{}", targetW, targetH);
        outRgba8.clear();
        return false;
    }

    auto fillSolidFallback = [&]() {
        const size_t totalPixels = static_cast<size_t>(targetW) * static_cast<size_t>(targetH);
        outRgba8.resize(totalPixels * 4u);
        for (size_t p = 0; p < totalPixels; ++p) {
            outRgba8[p * 4u + 0u] = fallbackColor.r;
            outRgba8[p * 4u + 1u] = fallbackColor.g;
            outRgba8[p * 4u + 2u] = fallbackColor.b;
            outRgba8[p * 4u + 3u] = fallbackColor.a;
        }
    };

    if (!slice.IsCompressed() ||
        slice.MipOffsets.empty() ||
        slice.MipSizes.empty() ||
        slice.MipDimensions.empty() ||
        glad_glGenTextures == nullptr ||
        glad_glTexParameteri == nullptr ||
        glad_glCompressedTexImage2D == nullptr ||
        glad_glGetTexImage == nullptr ||
        glad_glDeleteTextures == nullptr) {
        ENGINE_CORE_WARN("TerrainRenderer::DecompressCompressedSliceToRGBA8: Slice or GL decompression functions unavailable; using solid fallback");
        fillSolidFallback();
        return false;
    }

    const uint32_t srcW = slice.MipDimensions[0].x;
    const uint32_t srcH = slice.MipDimensions[0].y;
    const uint32_t mipSize = slice.MipSizes[0];
    const size_t mipOffset = slice.MipOffsets[0];
    if (srcW == 0 || srcH == 0 || mipSize == 0 || mipOffset + mipSize > slice.Data.size()) {
        ENGINE_CORE_ERROR("TerrainRenderer::DecompressCompressedSliceToRGBA8: Corrupt mip 0 metadata ({}x{}, size={}, bufSize={})",
                          srcW, srcH, mipSize, slice.Data.size());
        fillSolidFallback();
        return false;
    }

    const uint32_t prevActiveUnit = Renderer::GetActiveTexture();
    const uint32_t prevBoundTex0 = Renderer::GetBoundTexture2D(0);

    if (glad_glGetError != nullptr) {
        for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    }

    GLuint scratchTex = 0;
    glGenTextures(1, &scratchTex);
    if (scratchTex == 0) {
        ENGINE_CORE_ERROR("TerrainRenderer::DecompressCompressedSliceToRGBA8: glGenTextures returned 0");
        fillSolidFallback();
        return false;
    }

    Renderer::BindTexture2D(0, scratchTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glCompressedTexImage2D(GL_TEXTURE_2D,
                           0,
                           static_cast<GLenum>(slice.CompressedGLFormat),
                           static_cast<GLsizei>(srcW),
                           static_cast<GLsizei>(srcH),
                           0,
                           static_cast<GLsizei>(mipSize),
                           slice.Data.data() + mipOffset);

    const bool isSignedBC5 = (slice.CompressedGLFormat == kGLCompressedSignedRG_RGTC2);
    const size_t srcPixels = static_cast<size_t>(srcW) * static_cast<size_t>(srcH);
    std::vector<uint8_t> srcRgba(srcPixels * 4u, 0u);
    std::vector<int8_t> signedRgba;
    if (isSignedBC5) {
        signedRgba.resize(srcPixels * 4u, 0);
    }

    GLint prevPackAlign = 4;
    if (glad_glGetIntegerv != nullptr) {
        glGetIntegerv(GL_PACK_ALIGNMENT, &prevPackAlign);
    }
    if (glad_glPixelStorei != nullptr) {
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
    }
    if (isSignedBC5) {
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_BYTE, signedRgba.data());
    } else {
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, srcRgba.data());
    }
    if (glad_glPixelStorei != nullptr) {
        glPixelStorei(GL_PACK_ALIGNMENT, prevPackAlign);
    }

    bool glFailed = false;
    if (glad_glGetError != nullptr) {
        for (int i = 0; i < 16; ++i) {
            const GLenum err = glGetError();
            if (err == GL_NO_ERROR) break;
            glFailed = true;
        }
    }
    Renderer::BindTexture2D(0, prevBoundTex0);
    Renderer::SetActiveTexture(prevActiveUnit);
    Renderer::InvalidateCachedTexture(scratchTex);
    glDeleteTextures(1, &scratchTex);

    if (glFailed) {
        ENGINE_CORE_ERROR("TerrainRenderer::DecompressCompressedSliceToRGBA8: OpenGL error during compressed slice readback (fmt=0x{:X})",
                          slice.CompressedGLFormat);
        fillSolidFallback();
        return false;
    }

    if (isSignedBC5) {
        for (size_t i = 0; i < srcPixels; ++i) {
            const size_t idx = i * 4u;
            const float nx = std::clamp(static_cast<float>(signedRgba[idx + 0u]) / 127.0f, -1.0f, 1.0f);
            const float ny = std::clamp(static_cast<float>(signedRgba[idx + 1u]) / 127.0f, -1.0f, 1.0f);
            srcRgba[idx + 0u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nx * 0.5f + 0.5f) * 255.0f)), 0, 255));
            srcRgba[idx + 1u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((ny * 0.5f + 0.5f) * 255.0f)), 0, 255));
            if (reconstructBC5Normal) {
                const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                srcRgba[idx + 2u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * 0.5f + 0.5f) * 255.0f)), 0, 255));
            } else {
                srcRgba[idx + 2u] = 255u;
            }
            srcRgba[idx + 3u] = 255u;
        }
    } else if (reconstructBC5Normal && IsBC5Format(slice.CompressedGLFormat)) {
        for (size_t i = 0; i < srcPixels; ++i) {
            const size_t idx = i * 4u;
            const float nx = (static_cast<float>(srcRgba[idx + 0u]) / 255.0f) * 2.0f - 1.0f;
            const float ny = (static_cast<float>(srcRgba[idx + 1u]) / 255.0f) * 2.0f - 1.0f;
            const float nzSq = std::max(0.0f, 1.0f - nx * nx - ny * ny);
            const float nz = std::sqrt(nzSq);
            srcRgba[idx + 2u] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * 0.5f + 0.5f) * 255.0f)), 0, 255));
            srcRgba[idx + 3u] = 255u;
        }
    }

    TerrainTexturePacker::ResizeRGBA8Bilinear(srcRgba.data(), srcW, srcH, targetW, targetH, outRgba8);
    return !outRgba8.empty();
}

void UploadPackedSliceToLayer(Texture2DArray& array,
                              uint32_t layerIndex,
                              const PackedTerrainSlice& slice,
                              const glm::u8vec4& fallbackColor,
                              bool isNormalMap) {
    if (array.IsCompressed() && slice.IsCompressed()) {
        for (uint32_t m = 0; m < slice.MipCount && m < slice.MipOffsets.size(); ++m) {
            array.SetCompressedLayerData(layerIndex,
                                         m,
                                         slice.MipDimensions[m].x,
                                         slice.MipDimensions[m].y,
                                         slice.MipSizes[m],
                                         slice.Data.data() + slice.MipOffsets[m]);
        }
    } else if (!array.IsCompressed() && !slice.IsCompressed() && !slice.Data.empty()) {
        array.SetLayerData(layerIndex, slice.Data.data(), /*generateMips=*/false);
    } else if (!array.IsCompressed() && slice.IsCompressed()) {
        std::vector<uint8_t> decodedRgba;
        DecompressCompressedSliceToRGBA8(slice, array.GetWidth(), array.GetHeight(), fallbackColor, isNormalMap, decodedRgba);
        if (!decodedRgba.empty()) {
            array.SetLayerData(layerIndex, decodedRgba.data(), /*generateMips=*/false);
        }
    } else {
        ENGINE_CORE_WARN("TerrainRenderer: Empty or mismatched slice data for layer {} (arrayCompressed={}, sliceCompressed={})",
                         layerIndex, array.IsCompressed(), slice.IsCompressed());
    }
}

void PumpLayerSetBuild(TerrainLayerSetEntry& entry, uint32_t maxSlicesThisCall) {
    if (entry.Ready || !entry.AsyncState) {
        return;
    }

    auto& state = *entry.AsyncState;
    if (state.CompletedLayers.load(std::memory_order_acquire) < TerrainComponent::MaxLayers) {
        return;
    }

    if (!state.StorageAllocated) {
        AllocateLayerSetArrays(entry, state);
    }

    uint32_t uploaded = 0;
    while (uploaded < maxSlicesThisCall && state.NextUploadLayer < TerrainComponent::MaxLayers) {
        const uint32_t i = state.NextUploadLayer++;
        auto& res = state.Results[i];
        if (entry.AlbedoHeightArray) {
            UploadPackedSliceToLayer(*entry.AlbedoHeightArray, i, res.AlbedoHeight, kFallbackLayerColors[i], false);
        }
        if (entry.NormalRoughnessArray) {
            UploadPackedSliceToLayer(*entry.NormalRoughnessArray, i, res.NormalGloss, glm::u8vec4(128, 128, 255, 255), true);
        }
        std::vector<uint8_t>().swap(res.AlbedoHeight.Data);
        std::vector<uint8_t>().swap(res.NormalGloss.Data);
        ++uploaded;
    }

    if (uploaded > 0) {
        ENGINE_CORE_TRACE("TerrainRenderer: Uploaded {} slice(s) for layer set {:016x} ({}/{})",
                          uploaded, entry.SetHash, state.NextUploadLayer, TerrainComponent::MaxLayers);
    }

    if (state.NextUploadLayer >= TerrainComponent::MaxLayers) {
        if (entry.AlbedoHeightArray && !entry.AlbedoHeightArray->IsCompressed()) {
            entry.AlbedoHeightArray->GenerateMipmaps();
        }
        if (entry.NormalRoughnessArray && !entry.NormalRoughnessArray->IsCompressed()) {
            entry.NormalRoughnessArray->GenerateMipmaps();
        }
        if (!state.WorkerJobs.empty()) {
            JobSystem::WaitAll(state.WorkerJobs);
            state.WorkerJobs.clear();
        }
        entry.Ready = true;
        entry.AsyncState.reset();
        ENGINE_CORE_DEBUG("TerrainRenderer: Async terrain layer set ready (hash {:016x}, {}x{})",
                          entry.SetHash,
                          entry.AlbedoHeightArray ? entry.AlbedoHeightArray->GetWidth() : 0u,
                          entry.AlbedoHeightArray ? entry.AlbedoHeightArray->GetHeight() : 0u);
    }
}

void SyncLayerTextureArrays(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                            bool hasPrecomputedHash = false,
                            uint64_t precomputedSetHash = 0) {
    if (!s_TerrainData) {
        return;
    }

    const uint64_t setHash = hasPrecomputedHash ? precomputedSetHash : TerrainHelpers::ComputeLayerSetSignatureHash(layers);
    if (s_TerrainData->ActiveLayerSet && s_TerrainData->ActiveLayerSet->SetHash == setHash) {
        if (!s_TerrainData->ActiveLayerSet->Ready) {
            PumpLayerSetBuild(*s_TerrainData->ActiveLayerSet, kMaxSlicesPerFrame);
        }
        return;
    }

    auto it = s_TerrainData->LayerSetCache.find(setHash);
    if (it != s_TerrainData->LayerSetCache.end()) {
        s_TerrainData->ActiveLayerSet = it->second.get();
        s_TerrainData->ActiveLayerSet->LastUsedFrame = ++s_TerrainData->FrameCounter;
        if (!s_TerrainData->ActiveLayerSet->Ready) {
            PumpLayerSetBuild(*s_TerrainData->ActiveLayerSet, kMaxSlicesPerFrame);
        }
        return;
    }

    // Evict oldest entry if cache is at capacity (bounded at 4 sets)
    static constexpr size_t kMaxCachedLayerSets = 4;
    if (s_TerrainData->LayerSetCache.size() >= kMaxCachedLayerSets) {
        uint64_t oldestFrame = std::numeric_limits<uint64_t>::max();
        uint64_t oldestKey = 0;
        bool foundOldest = false;
        for (const auto& [key, entryPtr] : s_TerrainData->LayerSetCache) {
            if (entryPtr.get() == s_TerrainData->ActiveLayerSet) {
                continue;
            }
            if (entryPtr->LastUsedFrame < oldestFrame) {
                oldestFrame = entryPtr->LastUsedFrame;
                oldestKey = key;
                foundOldest = true;
            }
        }
        auto evictIt = foundOldest ? s_TerrainData->LayerSetCache.find(oldestKey) : s_TerrainData->LayerSetCache.begin();
        if (evictIt != s_TerrainData->LayerSetCache.end()) {
            ENGINE_CORE_DEBUG("TerrainRenderer: Evicting cached layer set {:016x} (cache capacity={})",
                              evictIt->first, kMaxCachedLayerSets);
            if (evictIt->second && evictIt->second->AsyncState) {
                evictIt->second->AsyncState->Cancelled.store(true, std::memory_order_release);
                if (!evictIt->second->AsyncState->WorkerJobs.empty()) {
                    JobSystem::WaitAll(evictIt->second->AsyncState->WorkerJobs);
                }
            }
            s_TerrainData->LayerSetCache.erase(evictIt);
        }
    }

    auto newEntry = std::make_unique<TerrainLayerSetEntry>();
    newEntry->SetHash = setHash;
    newEntry->LastUsedFrame = ++s_TerrainData->FrameCounter;

    auto asyncState = std::make_shared<AsyncLayerBuildState>();
    newEntry->AsyncState = asyncState;

    const bool useAsyncJobs = JobSystem::IsInitialized();
    ENGINE_CORE_DEBUG("TerrainRenderer: Building terrain layer set {:016x} (async={})", setHash, useAsyncJobs);
    if (useAsyncJobs) {
        asyncState->WorkerJobs.reserve(TerrainComponent::MaxLayers);
    }

    for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
        const auto& layer = layers[i];
        newEntry->LayerHashes[i] = TerrainHelpers::ComputeLayerSignatureHash(layer, i);

        const std::string diffusePath = layer.GetDiffuseFilepath();
        const std::string heightPath = layer.HeightMapPath;
        const std::string normalPath = layer.NormalMapPath;

        if (useAsyncJobs) {
            asyncState->WorkerJobs.push_back(JobSystem::Dispatch([i, diffusePath, heightPath, normalPath, asyncState]() {
                BuildLayerWorkerTask(i, diffusePath, heightPath, normalPath, *asyncState);
            }));
        } else {
            BuildLayerWorkerTask(i, diffusePath, heightPath, normalPath, *asyncState);
        }
    }

    if (!useAsyncJobs) {
        PumpLayerSetBuild(*newEntry, kMaxSlicesPerFrame);
    }

    s_TerrainData->ActiveLayerSet = newEntry.get();
    s_TerrainData->LayerSetCache.emplace(setHash, std::move(newEntry));
}

std::shared_ptr<VertexArray> GetOrCreateStitchedVAO(uint32_t splatResolution) {
    const uint32_t safeRes = std::clamp(splatResolution, 5u, 513u);
    auto it = s_TerrainData->StitchedVAOs.find(safeRes);
    if (it != s_TerrainData->StitchedVAOs.end()) {
        return it->second;
    }

    ENGINE_CORE_DEBUG("TerrainRenderer: Creating stitched terrain quad VAO for splat resolution {}", safeRes);

    // Map quad edges [0, 1] directly to texel centers [0.5 / R .. (R - 0.5) / R]
    // so adjacent chunks sharing border texels interpolate with bit-exact C0 continuity under GL_LINEAR.
    const float invRes = 1.0f / static_cast<float>(safeRes);
    const float minUV = 0.5f * invRes;
    const float maxUV = (static_cast<float>(safeRes) - 0.5f) * invRes;
    const TerrainVertex vertices[4] = {
        { { 0.0f, 0.0f, 0.0f }, { minUV, minUV } },
        { { 1.0f, 0.0f, 0.0f }, { maxUV, minUV } },
        { { 1.0f, 0.0f, 1.0f }, { maxUV, maxUV } },
        { { 0.0f, 0.0f, 1.0f }, { minUV, maxUV } }
    };

    auto vao = std::make_shared<VertexArray>();
    auto vbo = std::make_shared<VertexBuffer>(static_cast<uint32_t>(sizeof(vertices)));
    vbo->SetData(vertices, static_cast<uint32_t>(sizeof(vertices)));
    vbo->SetLayout({
        { ShaderDataType::Float3, "a_LocalPosition" },
        { ShaderDataType::Float2, "a_SplatUV"       }
    });
    vao->AddVertexBuffer(vbo);
    vao->SetIndexBuffer(s_TerrainData->GroundIB);
    s_TerrainData->StitchedVAOs.emplace(safeRes, vao);
    return vao;
}

void BindSplatShaderAndState(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers,
                             float blendSharpness,
                             float edgeDarkening,
                             const PerspectiveCamera& camera,
                             const SceneLightingData* lighting,
                             bool hasPrecomputedHash,
                             uint64_t precomputedSetHash) {
    SyncLayerTextureArrays(layers, hasPrecomputedHash, precomputedSetHash);
    if (s_TerrainData->ActiveLayerSet &&
        s_TerrainData->ActiveLayerSet->Ready &&
        s_TerrainData->ActiveLayerSet->AlbedoHeightArray &&
        s_TerrainData->ActiveLayerSet->NormalRoughnessArray) {
        s_TerrainData->ActiveLayerSet->AlbedoHeightArray->Bind(2);
        s_TerrainData->ActiveLayerSet->NormalRoughnessArray->Bind(3);
    } else if (s_TerrainData->FallbackAlbedoArray && s_TerrainData->FallbackNormalArray) {
        s_TerrainData->FallbackAlbedoArray->Bind(2);
        s_TerrainData->FallbackNormalArray->Bind(3);
    }

    std::array<float, TerrainComponent::MaxLayers> layerTiling{};
    std::array<float, TerrainComponent::MaxLayers> layerGlossiness{};
    for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
        layerTiling[i] = layers[i].TilingScale;
        layerGlossiness[i] = std::clamp(layers[i].Glossiness, 0.0f, 1.0f);
    }

    auto& shader = *s_TerrainData->SplatShader;
    shader.Bind();
    shader.SetMat4("u_ViewProjection", camera.GetViewProjectionMatrix());
    shader.SetFloatArray("u_LayerTilingScales", layerTiling.data(), TerrainComponent::MaxLayers);
    shader.SetFloatArray("u_LayerGlossiness", layerGlossiness.data(), TerrainComponent::MaxLayers);
    shader.SetFloat("u_BlendSharpness", blendSharpness);
    shader.SetFloat("u_EdgeDarkening", edgeDarkening);
    shader.SetFloat3("u_CameraPos", camera.GetPosition());

    if (lighting && lighting->LightingActive) {
        const uint32_t shadowTex = (lighting->ShadowsEnabled && lighting->ShadowMapTextureID != 0)
            ? lighting->ShadowMapTextureID
            : s_TerrainData->FallbackShadowDepthID;
        Renderer::BindTexture2D(5, shadowTex);

        const uint32_t torchShadowTex = (lighting->TorchShadowsEnabled && lighting->TorchShadowMapTextureID != 0)
            ? lighting->TorchShadowMapTextureID
            : s_TerrainData->FallbackShadowDepthID;
        Renderer::BindTexture2D(6, torchShadowTex);

        shader.SetInt("u_LightingEnabled", 1);
    } else {
        Renderer::BindTexture2D(5, s_TerrainData->FallbackShadowDepthID);
        Renderer::BindTexture2D(6, s_TerrainData->FallbackShadowDepthID);
        shader.SetInt("u_LightingEnabled", 0);
    }

    shader.SetInt("u_BrushEnabled", s_TerrainData->BrushPreviewEnabled ? 1 : 0);
    if (s_TerrainData->BrushPreviewEnabled) {
        shader.SetFloat2("u_BrushCenterXZ", s_TerrainData->BrushCenterXZ);
        shader.SetFloat("u_BrushRadius", s_TerrainData->BrushRadiusWorld);
        shader.SetFloat("u_BrushFalloff", s_TerrainData->BrushFalloff);
    }

    // C-17: Restore active texture to slot 0 via state cache
    Renderer::SetActiveTexture(0);
}

uint32_t ComputeBoundsLightMask(float minX, float minZ, float maxX, float maxZ, float groundY,
                                const SceneLightingData* lighting) noexcept {
    if (!lighting || !lighting->LightingActive || lighting->PointLightCount == 0u) {
        return 0u;
    }
    const uint32_t count = std::min<uint32_t>(lighting->PointLightCount, 32u);
    uint32_t mask = 0u;
    for (uint32_t i = 0; i < count; ++i) {
        const glm::vec4& pr = lighting->PointLights[i].PositionAndRadius;
        const float cx = std::clamp(pr.x, minX, maxX);
        const float cz = std::clamp(pr.z, minZ, maxZ);
        const float dx = pr.x - cx;
        const float dy = pr.y - groundY;
        const float dz = pr.z - cz;
        const float radius = std::max(pr.w, 0.05f);
        if ((dx * dx + dy * dy + dz * dz) <= (radius * radius)) {
            mask |= (1u << i);
        }
    }
    return mask;
}

} // namespace

void TerrainRenderer::Init() {
    ENGINE_CORE_TRACE_FUNC();
    if (s_TerrainData) {
        ENGINE_CORE_DEBUG("TerrainRenderer::Init: Already initialized");
        return;
    }

    ENGINE_CORE_INFO("Initializing TerrainRenderer (Async 8-Layer Texture2DArray + AABB Frustum Culling)...");
    s_TerrainData = std::make_unique<TerrainRendererStorage>();

    // Unit [0, 1] x [0, 1] XZ quad with upward +Y normal
    const TerrainVertex vertices[4] = {
        { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f } },
        { { 1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f } },
        { { 1.0f, 0.0f, 1.0f }, { 1.0f, 1.0f } },
        { { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f } }
    };
    uint32_t indices[6] = { 0, 3, 2, 2, 1, 0 };

    s_TerrainData->GroundVAO = std::make_shared<VertexArray>();
    s_TerrainData->GroundVBO = std::make_shared<VertexBuffer>(static_cast<uint32_t>(sizeof(vertices)));
    s_TerrainData->GroundVBO->SetData(vertices, static_cast<uint32_t>(sizeof(vertices)));
    s_TerrainData->GroundVBO->SetLayout({
        { ShaderDataType::Float3, "a_LocalPosition" },
        { ShaderDataType::Float2, "a_SplatUV"       }
    });
    s_TerrainData->GroundVAO->AddVertexBuffer(s_TerrainData->GroundVBO);

    s_TerrainData->GroundIB = std::make_shared<IndexBuffer>(indices, 6);
    s_TerrainData->GroundVAO->SetIndexBuffer(s_TerrainData->GroundIB);

    const uint8_t defaultSplatPixel0[4] = { 255, 0, 0, 0 };
    s_TerrainData->FallbackSplatTex0 = std::make_shared<Texture>(
        1u, 1u, defaultSplatPixel0, /*linearFilter=*/false, /*repeatWrap=*/false
    );
    const uint8_t defaultSplatPixel1[4] = { 0, 0, 0, 0 };
    s_TerrainData->FallbackSplatTex1 = std::make_shared<Texture>(
        1u, 1u, defaultSplatPixel1, /*linearFilter=*/false, /*repeatWrap=*/false
    );

    s_TerrainData->FallbackAlbedoArray = std::make_shared<Texture2DArray>(
        1u, 1u, TerrainComponent::MaxLayers, /*linearFilter=*/false, /*repeatWrap=*/true
    );
    s_TerrainData->FallbackNormalArray = std::make_shared<Texture2DArray>(
        1u, 1u, TerrainComponent::MaxLayers, /*linearFilter=*/false, /*repeatWrap=*/true
    );
    const uint8_t flatNormal[4] = { 128u, 128u, 255u, 255u };
    for (uint32_t i = 0; i < TerrainComponent::MaxLayers; ++i) {
        const glm::u8vec4& c = kFallbackLayerColors[i];
        const uint8_t solidPixel[4] = { c.r, c.g, c.b, 128u };
        s_TerrainData->FallbackAlbedoArray->SetLayerData(i, solidPixel, false);
        s_TerrainData->FallbackNormalArray->SetLayerData(i, flatNormal, false);
    }

    if (glad_glGenTextures != nullptr) {
        glGenTextures(1, &s_TerrainData->FallbackShadowDepthID);
        Renderer::BindTexture2D(s_TerrainData->FallbackShadowDepthID);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        const float fallbackDepth = 1.0f;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 1, 1, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &fallbackDepth);
        Renderer::BindTexture2D(0);
    } else {
        ENGINE_CORE_WARN("TerrainRenderer::Init: OpenGL texture functions unavailable; fallback shadow depth omitted");
    }

    std::string shaderPath = ResourceManager::ResolvePath("assets/shaders/TerrainSplatmap.glsl");
    s_TerrainData->SplatShader = std::make_shared<Shader>(shaderPath);
    if (!s_TerrainData->SplatShader->IsValid()) {
        ENGINE_CORE_ERROR("TerrainRenderer: Failed to compile TerrainSplatmap shader from '{}'", shaderPath);
    } else {
        s_TerrainData->SplatShader->Bind();
        s_TerrainData->SplatShader->SetInt("u_SplatWeights0", 0);
        s_TerrainData->SplatShader->SetInt("u_SplatWeights1", 1);
        s_TerrainData->SplatShader->SetInt("u_AlbedoHeightArray", 2);
        s_TerrainData->SplatShader->SetInt("u_NormalRoughnessArray", 3);
        s_TerrainData->SplatShader->SetInt("u_ShadowMap", 5);
        s_TerrainData->SplatShader->SetInt("u_TorchShadowMap", 6);
        s_TerrainData->SplatShader->BindUniformBlock("PointLightBlock", SceneLightingData::PointLightUBOBinding);
        s_TerrainData->SplatShader->BindUniformBlock("SceneBlock", SceneLightingData::SceneUBOBinding);
        s_TerrainData->SplatShader->Unbind();
    }

    ENGINE_CORE_INFO("TerrainRenderer initialized successfully");
}

void TerrainRenderer::Shutdown() {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_TerrainData) {
        return;
    }
    ENGINE_CORE_INFO("Shutting down TerrainRenderer ({} cached layer sets)...", s_TerrainData->LayerSetCache.size());
    for (auto& [key, entryPtr] : s_TerrainData->LayerSetCache) {
        (void)key;
        if (entryPtr && entryPtr->AsyncState) {
            entryPtr->AsyncState->Cancelled.store(true, std::memory_order_release);
            if (!entryPtr->AsyncState->WorkerJobs.empty()) {
                JobSystem::WaitAll(entryPtr->AsyncState->WorkerJobs);
                entryPtr->AsyncState->WorkerJobs.clear();
            }
        }
    }
    s_TerrainData.reset();
}

void TerrainRenderer::SetBrushPreview(bool enabled,
                                      const glm::vec2& worldCenterXZ,
                                      float radiusWorld,
                                      float falloff) {
    if (!s_TerrainData) {
        return;
    }
    s_TerrainData->BrushPreviewEnabled = enabled;
    s_TerrainData->BrushCenterXZ = worldCenterXZ;
    s_TerrainData->BrushRadiusWorld = std::max(0.05f, radiusWorld);
    s_TerrainData->BrushFalloff = std::clamp(falloff, 0.0f, 1.0f);
}

void TerrainRenderer::ClearBrushPreview() {
    if (s_TerrainData) {
        s_TerrainData->BrushPreviewEnabled = false;
    }
}

bool TerrainRenderer::IsTerrainVisible(const Frustum& frustum,
                                       const glm::vec3& origin,
                                       float worldWidth,
                                       float worldDepth) noexcept {
    const float w = std::max(0.01f, worldWidth);
    const float d = std::max(0.01f, worldDepth);
    const glm::vec3 minBounds{ origin.x, origin.y - 0.5f, origin.z };
    const glm::vec3 maxBounds{ origin.x + w, origin.y + 0.5f, origin.z + d };
    return frustum.IntersectsAABB(minBounds, maxBounds);
}

bool TerrainRenderer::IsChunkVisible(const Frustum& frustum,
                                     const glm::vec3& chunkOrigin,
                                     float chunkSize) noexcept {
    const float s = std::max(1.0f, chunkSize);
    const glm::vec3 minBounds{ chunkOrigin.x, chunkOrigin.y - 0.5f, chunkOrigin.z };
    const glm::vec3 maxBounds{ chunkOrigin.x + s, chunkOrigin.y + 0.5f, chunkOrigin.z + s };
    return frustum.IntersectsAABB(minBounds, maxBounds);
}

void TerrainRenderer::RenderTerrain(TerrainComponent& terrain,
                                    const glm::vec3& origin,
                                    const glm::vec3& scale,
                                    const PerspectiveCamera& camera,
                                    const SceneLightingData* lighting) {
    const float totalWidth = std::max(0.01f, terrain.GetWidth() * std::abs(scale.x));
    const float totalDepth = std::max(0.01f, terrain.GetDepth() * std::abs(scale.z));
    if (!IsTerrainVisible(camera.GetFrustum(), origin, totalWidth, totalDepth)) {
        return;
    }

    if (!s_TerrainData || !s_TerrainData->SplatShader || !s_TerrainData->SplatShader->IsValid()) {
        return;
    }

    auto [splatTex0, splatTex1] = terrain.SyncGpuSplatTextures();
    if (!splatTex0 || splatTex0->GetRendererID() == 0) {
        return;
    }

    BindSplatShaderAndState(terrain.GetLayers(),
                            terrain.GetBlendSharpness(),
                            terrain.GetEdgeDarkening(),
                            camera,
                            lighting,
                            true,
                            terrain.GetLayerSetSignatureHash());
    splatTex0->Bind(0);
    if (splatTex1 && splatTex1->GetRendererID() != 0) {
        splatTex1->Bind(1);
    } else {
        s_TerrainData->FallbackSplatTex1->Bind(1);
    }

    auto& shader = *s_TerrainData->SplatShader;
    shader.SetFloat3("u_TerrainOrigin", origin);
    shader.SetFloat2("u_TerrainSizeXZ", { totalWidth, totalDepth });
    shader.SetUInt("u_ChunkLightMask", ComputeBoundsLightMask(origin.x, origin.z, origin.x + totalWidth, origin.z + totalDepth, origin.y, lighting));

    s_TerrainData->GroundVAO->Bind();
    Renderer::DrawIndexed(s_TerrainData->GroundVAO, 6);
    shader.Unbind();
    Renderer::SetActiveTexture(0);
}

void TerrainRenderer::RenderChunkManager(TerrainChunkManager& chunkManager,
                                         float groundY,
                                         const PerspectiveCamera& camera,
                                         const SceneLightingData* lighting) {
    if (!s_TerrainData) {
        return;
    }
    s_TerrainData->LastRenderedChunkCount = 0;
    s_TerrainData->LastCulledChunkCount = 0;

    auto& chunks = chunkManager.GetChunks();
    if (chunks.empty()) {
        return;
    }

    const Frustum& frustum = camera.GetFrustum();
    const bool shaderReady = (s_TerrainData->SplatShader && s_TerrainData->SplatShader->IsValid());
    bool boundState = false;
    uint32_t boundResolution = 0;
    std::shared_ptr<VertexArray> activeVao;

    for (auto& [coord, chunk] : chunks) {
        (void)coord;
        if (!chunk.IsResident()) {
            continue;
        }

        const float chunkSize = std::max(1.0f, chunk.ChunkSizeMeters);
        const glm::vec3 origin = chunk.GetWorldOrigin(groundY);
        if (!IsChunkVisible(frustum, origin, chunkSize)) {
            ++s_TerrainData->LastCulledChunkCount;
            continue;
        }

        ++s_TerrainData->LastRenderedChunkCount;
        if (!shaderReady) {
            continue;
        }

        const auto& splatTex0 = chunk.HasGpuTexture()
            ? chunk.GpuSplatTexture
            : s_TerrainData->FallbackSplatTex0;
        if (!splatTex0 || splatTex0->GetRendererID() == 0) {
            continue;
        }
        const auto& splatTex1 = (chunk.GpuSplatTexture1 && chunk.GpuSplatTexture1->GetRendererID() != 0)
            ? chunk.GpuSplatTexture1
            : s_TerrainData->FallbackSplatTex1;

        if (!boundState) {
            BindSplatShaderAndState(chunkManager.GetLayers(),
                                    chunkManager.GetBlendSharpness(),
                                    chunkManager.GetEdgeDarkening(),
                                    camera,
                                    lighting,
                                    true,
                                    chunkManager.GetLayerSetSignatureHash());
            boundState = true;
        }

        if (!activeVao || boundResolution != chunk.SplatResolution) {
            boundResolution = chunk.SplatResolution;
            activeVao = GetOrCreateStitchedVAO(boundResolution);
            activeVao->Bind();
        }

        auto& shader = *s_TerrainData->SplatShader;
        splatTex0->Bind(0);
        splatTex1->Bind(1);
        shader.SetFloat3("u_TerrainOrigin", origin);
        shader.SetFloat2("u_TerrainSizeXZ", { chunkSize, chunkSize });
        shader.SetUInt("u_ChunkLightMask", ComputeBoundsLightMask(origin.x, origin.z, origin.x + chunkSize, origin.z + chunkSize, groundY, lighting));
        Renderer::DrawIndexed(activeVao, 6);
    }

    if (boundState && s_TerrainData->SplatShader) {
        s_TerrainData->SplatShader->Unbind();
        Renderer::SetActiveTexture(0);
    }
}

void TerrainRenderer::SyncLayerTextures(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers) {
    ENGINE_CORE_TRACE_FUNC();
    SyncLayerTextureArrays(layers);
}

void TerrainRenderer::FlushAsyncLayerLoads() {
    ENGINE_CORE_TRACE_FUNC();
    if (!s_TerrainData) {
        return;
    }
    for (auto& [key, entryPtr] : s_TerrainData->LayerSetCache) {
        (void)key;
        if (!entryPtr || entryPtr->Ready || !entryPtr->AsyncState) {
            continue;
        }
        if (!entryPtr->AsyncState->WorkerJobs.empty()) {
            JobSystem::WaitAll(entryPtr->AsyncState->WorkerJobs);
            entryPtr->AsyncState->WorkerJobs.clear();
        }
        PumpLayerSetBuild(*entryPtr, TerrainComponent::MaxLayers);
    }
}

uint64_t TerrainRenderer::ComputeLayerSetSignatureHash(const std::array<TerrainLayer, TerrainComponent::MaxLayers>& layers) noexcept {
    return TerrainHelpers::ComputeLayerSetSignatureHash(layers);
}

size_t TerrainRenderer::GetCachedLayerSetCount() {
    return s_TerrainData ? s_TerrainData->LayerSetCache.size() : 0u;
}

uint64_t TerrainRenderer::GetActiveLayerSetHash() {
    return (s_TerrainData && s_TerrainData->ActiveLayerSet) ? s_TerrainData->ActiveLayerSet->SetHash : 0ull;
}

bool TerrainRenderer::IsActiveLayerSetReady() {
    return s_TerrainData && s_TerrainData->ActiveLayerSet && s_TerrainData->ActiveLayerSet->Ready;
}

uint32_t TerrainRenderer::GetLastRenderedChunkCount() {
    return s_TerrainData ? s_TerrainData->LastRenderedChunkCount : 0u;
}

uint32_t TerrainRenderer::GetLastCulledChunkCount() {
    return s_TerrainData ? s_TerrainData->LastCulledChunkCount : 0u;
}

} // namespace Engine
