#include "Engine/Renderer/Terrain/TerrainTexturePacker.h"
#include "Engine/Renderer/Textures/DDSLoader.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>

namespace Engine {

namespace {

struct StbiDeleter {
    void operator()(unsigned char* ptr) const noexcept {
        if (ptr) {
            stbi_image_free(ptr);
        }
    }
};
using StbiPtr = std::unique_ptr<unsigned char, StbiDeleter>;

std::vector<uint8_t> ConvertToTightRGBA8(const uint8_t* pixels,
                                         int channels,
                                         uint32_t width,
                                         uint32_t height,
                                         bool alphaOpaqueDefault) {
    const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint8_t> rgba(pixelCount * 4u, 255u);
    const int safeChannels = std::clamp(channels, 1, 4);

    for (size_t i = 0; i < pixelCount; ++i) {
        const size_t srcIdx = i * static_cast<size_t>(safeChannels);
        const size_t dstIdx = i * 4u;
        if (safeChannels == 1) {
            const uint8_t v = pixels[srcIdx];
            rgba[dstIdx + 0] = v;
            rgba[dstIdx + 1] = v;
            rgba[dstIdx + 2] = v;
            rgba[dstIdx + 3] = alphaOpaqueDefault ? 255u : v;
        } else if (safeChannels == 2) {
            rgba[dstIdx + 0] = pixels[srcIdx + 0];
            rgba[dstIdx + 1] = pixels[srcIdx + 0];
            rgba[dstIdx + 2] = pixels[srcIdx + 0];
            rgba[dstIdx + 3] = pixels[srcIdx + 1];
        } else if (safeChannels == 3) {
            rgba[dstIdx + 0] = pixels[srcIdx + 0];
            rgba[dstIdx + 1] = pixels[srcIdx + 1];
            rgba[dstIdx + 2] = pixels[srcIdx + 2];
            rgba[dstIdx + 3] = 255u;
        } else {
            rgba[dstIdx + 0] = pixels[srcIdx + 0];
            rgba[dstIdx + 1] = pixels[srcIdx + 1];
            rgba[dstIdx + 2] = pixels[srcIdx + 2];
            rgba[dstIdx + 3] = pixels[srcIdx + 3];
        }
    }
    return rgba;
}

uint8_t ExtractLuminance(const uint8_t* pixel, int channels) noexcept {
    if (channels <= 2) {
        return pixel[0];
    }
    const float lum = 0.299f * static_cast<float>(pixel[0]) +
                      0.587f * static_cast<float>(pixel[1]) +
                      0.114f * static_cast<float>(pixel[2]);
    return static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(lum)), 0, 255));
}

bool FileExistsResolved(const std::string& rawOrResolvedPath, std::string& outResolved) {
    if (rawOrResolvedPath.empty()) {
        return false;
    }
    std::error_code ec;
    if (std::filesystem::exists(rawOrResolvedPath, ec) && std::filesystem::is_regular_file(rawOrResolvedPath, ec)) {
        outResolved = rawOrResolvedPath;
        return true;
    }
    const std::string resolved = ResourceManager::ResolvePath(rawOrResolvedPath);
    if (std::filesystem::exists(resolved, ec) && std::filesystem::is_regular_file(resolved, ec)) {
        outResolved = resolved;
        return true;
    }
    return false;
}

std::string ProbeCompanionSuffix(const std::filesystem::path& diffusePath,
                                 const std::string& suffixTag) {
    const std::string ext = diffusePath.extension().string();
    const std::string stem = diffusePath.stem().string();
    const std::filesystem::path dir = diffusePath.parent_path();

    std::vector<std::string> candidates;
    if (stem.size() > 2u && stem.compare(stem.size() - 2u, 2u, "_d") == 0) {
        candidates.push_back(stem.substr(0, stem.size() - 2u) + suffixTag + ext);
    }
    if (stem.size() > 9u && stem.compare(stem.size() - 9u, 9u, "_seamless") == 0) {
        candidates.push_back(stem.substr(0, stem.size() - 9u) + suffixTag + ext);
    }
    candidates.push_back(stem + suffixTag + ext);

    for (const auto& name : candidates) {
        std::string resolved;
        const std::string candidate = (dir / name).string();
        if (FileExistsResolved(candidate, resolved)) {
            return resolved;
        }
        // Also probe pre-compressed .dds sibling if source suffix file wasn't matched directly
        std::filesystem::path ddsCandidate(candidate);
        ddsCandidate.replace_extension(".dds");
        if (FileExistsResolved(ddsCandidate.string(), resolved)) {
            return resolved;
        }
    }
    return "";
}

void BuildUniformCompressedMipChain(uint32_t width,
                                    uint32_t height,
                                    uint32_t mipCount,
                                    uint32_t compressedGLFormat,
                                    const uint8_t block16[16],
                                    PackedTerrainSlice& outSlice) {
    ENGINE_CORE_TRACE_FUNC();
    outSlice = PackedTerrainSlice{};
    outSlice.Width = std::max(1u, width);
    outSlice.Height = std::max(1u, height);
    outSlice.MipCount = std::max(1u, mipCount);
    outSlice.CompressedGLFormat = compressedGLFormat;

    uint32_t curW = outSlice.Width;
    uint32_t curH = outSlice.Height;
    size_t totalBytes = 0;
    for (uint32_t m = 0; m < outSlice.MipCount; ++m) {
        const uint32_t blocksX = std::max(1u, (curW + 3u) / 4u);
        const uint32_t blocksY = std::max(1u, (curH + 3u) / 4u);
        const uint32_t mipSize = blocksX * blocksY * 16u;
        outSlice.MipOffsets.push_back(static_cast<uint32_t>(totalBytes));
        outSlice.MipSizes.push_back(mipSize);
        outSlice.MipDimensions.emplace_back(curW, curH);
        totalBytes += mipSize;
        curW = std::max(1u, curW / 2u);
        curH = std::max(1u, curH / 2u);
    }

    outSlice.Data.resize(totalBytes);
    for (size_t offset = 0; offset < totalBytes; offset += 16u) {
        std::memcpy(outSlice.Data.data() + offset, block16, 16u);
    }
}

} // namespace

bool PackedTerrainSlice::IsCompressed() const noexcept {
    return CompressedGLFormat != 0u;
}

void TerrainTexturePacker::ResizeRGBA8Bilinear(const uint8_t* src,
                                               uint32_t srcW,
                                               uint32_t srcH,
                                               uint32_t dstW,
                                               uint32_t dstH,
                                               std::vector<uint8_t>& outRgba8) {
    ENGINE_CORE_TRACE_FUNC();
    if (!src || srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::ResizeRGBA8Bilinear ignored invalid input ({}x{} -> {}x{}, src={})",
                         srcW, srcH, dstW, dstH, src ? "valid" : "null");
        outRgba8.clear();
        return;
    }

    const size_t dstBytes = static_cast<size_t>(dstW) * static_cast<size_t>(dstH) * 4u;
    outRgba8.resize(dstBytes);

    if (srcW == dstW && srcH == dstH) {
        std::memcpy(outRgba8.data(), src, dstBytes);
        return;
    }

    const float scaleX = static_cast<float>(srcW) / static_cast<float>(dstW);
    const float scaleY = static_cast<float>(srcH) / static_cast<float>(dstH);

    for (uint32_t y = 0; y < dstH; ++y) {
        const float fy = (static_cast<float>(y) + 0.5f) * scaleY - 0.5f;
        const float cy = std::clamp(fy, 0.0f, static_cast<float>(srcH - 1u));
        const uint32_t y0 = static_cast<uint32_t>(std::floor(cy));
        const uint32_t y1 = std::min(srcH - 1u, y0 + 1u);
        const float wy = cy - static_cast<float>(y0);

        for (uint32_t x = 0; x < dstW; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) * scaleX - 0.5f;
            const float cx = std::clamp(fx, 0.0f, static_cast<float>(srcW - 1u));
            const uint32_t x0 = static_cast<uint32_t>(std::floor(cx));
            const uint32_t x1 = std::min(srcW - 1u, x0 + 1u);
            const float wx = cx - static_cast<float>(x0);

            const size_t idx00 = (static_cast<size_t>(y0) * srcW + x0) * 4u;
            const size_t idx10 = (static_cast<size_t>(y0) * srcW + x1) * 4u;
            const size_t idx01 = (static_cast<size_t>(y1) * srcW + x0) * 4u;
            const size_t idx11 = (static_cast<size_t>(y1) * srcW + x1) * 4u;
            const size_t dstIdx = (static_cast<size_t>(y) * dstW + x) * 4u;

            for (int c = 0; c < 4; ++c) {
                const float top = static_cast<float>(src[idx00 + c]) * (1.0f - wx) +
                                  static_cast<float>(src[idx10 + c]) * wx;
                const float bot = static_cast<float>(src[idx01 + c]) * (1.0f - wx) +
                                  static_cast<float>(src[idx11 + c]) * wx;
                const float val = top * (1.0f - wy) + bot * wy;
                outRgba8[dstIdx + c] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(val)), 0, 255));
            }
        }
    }
}

void TerrainTexturePacker::ResizeR8Bilinear(const uint8_t* src,
                                            uint32_t srcW,
                                            uint32_t srcH,
                                            uint32_t dstW,
                                            uint32_t dstH,
                                            std::vector<uint8_t>& outR8) {
    ENGINE_CORE_TRACE_FUNC();
    if (!src || srcW == 0 || srcH == 0 || dstW == 0 || dstH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::ResizeR8Bilinear ignored invalid input ({}x{} -> {}x{}, src={})",
                         srcW, srcH, dstW, dstH, src ? "valid" : "null");
        outR8.clear();
        return;
    }

    const size_t dstBytes = static_cast<size_t>(dstW) * static_cast<size_t>(dstH);
    outR8.resize(dstBytes);

    if (srcW == dstW && srcH == dstH) {
        std::memcpy(outR8.data(), src, dstBytes);
        return;
    }

    const float scaleX = static_cast<float>(srcW) / static_cast<float>(dstW);
    const float scaleY = static_cast<float>(srcH) / static_cast<float>(dstH);

    for (uint32_t y = 0; y < dstH; ++y) {
        const float fy = (static_cast<float>(y) + 0.5f) * scaleY - 0.5f;
        const float cy = std::clamp(fy, 0.0f, static_cast<float>(srcH - 1u));
        const uint32_t y0 = static_cast<uint32_t>(std::floor(cy));
        const uint32_t y1 = std::min(srcH - 1u, y0 + 1u);
        const float wy = cy - static_cast<float>(y0);

        for (uint32_t x = 0; x < dstW; ++x) {
            const float fx = (static_cast<float>(x) + 0.5f) * scaleX - 0.5f;
            const float cx = std::clamp(fx, 0.0f, static_cast<float>(srcW - 1u));
            const uint32_t x0 = static_cast<uint32_t>(std::floor(cx));
            const uint32_t x1 = std::min(srcW - 1u, x0 + 1u);
            const float wx = cx - static_cast<float>(x0);

            const size_t idx00 = static_cast<size_t>(y0) * srcW + x0;
            const size_t idx10 = static_cast<size_t>(y0) * srcW + x1;
            const size_t idx01 = static_cast<size_t>(y1) * srcW + x0;
            const size_t idx11 = static_cast<size_t>(y1) * srcW + x1;
            const size_t dstIdx = static_cast<size_t>(y) * dstW + x;

            const float top = static_cast<float>(src[idx00]) * (1.0f - wx) +
                              static_cast<float>(src[idx10]) * wx;
            const float bot = static_cast<float>(src[idx01]) * (1.0f - wx) +
                              static_cast<float>(src[idx11]) * wx;
            const float val = top * (1.0f - wy) + bot * wy;
            outR8[dstIdx] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(val)), 0, 255));
        }
    }
}

bool TerrainTexturePacker::PackAlbedoHeightRGBA8(const uint8_t* diffusePixels,
                                                 int diffuseChannels,
                                                 uint32_t diffuseW,
                                                 uint32_t diffuseH,
                                                 const uint8_t* heightPixels,
                                                 int heightChannels,
                                                 uint32_t heightW,
                                                 uint32_t heightH,
                                                 uint32_t targetW,
                                                 uint32_t targetH,
                                                 std::vector<uint8_t>& outRgba8,
                                                 int fallbackHeight) {
    ENGINE_CORE_TRACE_FUNC();
    if (!diffusePixels || diffuseW == 0 || diffuseH == 0 || targetW == 0 || targetH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::PackAlbedoHeightRGBA8 rejected invalid dimensions/input ({}x{} -> {}x{})",
                         diffuseW, diffuseH, targetW, targetH);
        return false;
    }

    const std::vector<uint8_t> srcRgba = ConvertToTightRGBA8(diffusePixels, diffuseChannels, diffuseW, diffuseH, true);
    ResizeRGBA8Bilinear(srcRgba.data(), diffuseW, diffuseH, targetW, targetH, outRgba8);

    const size_t pixelCount = static_cast<size_t>(targetW) * static_cast<size_t>(targetH);
    if (heightPixels && heightW > 0 && heightH > 0) {
        const int safeHCh = std::clamp(heightChannels, 1, 4);
        std::vector<uint8_t> heightR8(static_cast<size_t>(heightW) * static_cast<size_t>(heightH));
        for (size_t i = 0; i < static_cast<size_t>(heightW) * static_cast<size_t>(heightH); ++i) {
            heightR8[i] = ExtractLuminance(&heightPixels[i * static_cast<size_t>(safeHCh)], safeHCh);
        }

        std::vector<uint8_t> resizedHeight;
        ResizeR8Bilinear(heightR8.data(), heightW, heightH, targetW, targetH, resizedHeight);
        for (size_t i = 0; i < pixelCount; ++i) {
            outRgba8[i * 4u + 3] = resizedHeight[i];
        }
    } else if (fallbackHeight >= 0) {
        const uint8_t hConst = static_cast<uint8_t>(std::clamp(fallbackHeight, 0, 255));
        for (size_t i = 0; i < pixelCount; ++i) {
            outRgba8[i * 4u + 3] = hConst;
        }
    } else {
        for (size_t i = 0; i < pixelCount; ++i) {
            outRgba8[i * 4u + 3] = ExtractLuminance(&outRgba8[i * 4u], 3);
        }
    }

    return true;
}

bool TerrainTexturePacker::PackNormalGlossRGBA8(const uint8_t* normalPixels,
                                                int normalChannels,
                                                uint32_t normalW,
                                                uint32_t normalH,
                                                float defaultGlossiness,
                                                const uint8_t* glossPixels,
                                                int glossChannels,
                                                uint32_t glossW,
                                                uint32_t glossH,
                                                uint32_t targetW,
                                                uint32_t targetH,
                                                std::vector<uint8_t>& outRgba8) {
    ENGINE_CORE_TRACE_FUNC();
    if (targetW == 0 || targetH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::PackNormalGlossRGBA8 rejected zero target dimensions ({}x{})",
                         targetW, targetH);
        return false;
    }

    const size_t targetPixels = static_cast<size_t>(targetW) * static_cast<size_t>(targetH);
    const uint8_t defaultGlossByte = static_cast<uint8_t>(
        std::clamp(static_cast<int>(std::lround(std::clamp(defaultGlossiness, 0.0f, 1.0f) * 255.0f)), 0, 255)
    );

    if (normalPixels && normalW > 0 && normalH > 0) {
        const std::vector<uint8_t> srcNormal = ConvertToTightRGBA8(normalPixels, normalChannels, normalW, normalH, true);
        ResizeRGBA8Bilinear(srcNormal.data(), normalW, normalH, targetW, targetH, outRgba8);

        // Ensure decoded tangent normals remain normalized and upward-facing (+Z tangent space)
        for (size_t i = 0; i < targetPixels; ++i) {
            const size_t idx = i * 4u;
            float nx = (static_cast<float>(outRgba8[idx + 0]) / 255.0f) * 2.0f - 1.0f;
            float ny = (static_cast<float>(outRgba8[idx + 1]) / 255.0f) * 2.0f - 1.0f;
            float nz = (static_cast<float>(outRgba8[idx + 2]) / 255.0f) * 2.0f - 1.0f;
            const float lenSq = nx * nx + ny * ny + nz * nz;
            if (lenSq < 1e-5f) {
                nx = 0.0f;
                ny = 0.0f;
                nz = 1.0f;
            } else {
                const float invLen = 1.0f / std::sqrt(lenSq);
                nx *= invLen;
                ny *= invLen;
                nz = std::max(nz * invLen, 0.0f);
            }
            outRgba8[idx + 0] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nx * 0.5f + 0.5f) * 255.0f)), 0, 255));
            outRgba8[idx + 1] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((ny * 0.5f + 0.5f) * 255.0f)), 0, 255));
            outRgba8[idx + 2] = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround((nz * 0.5f + 0.5f) * 255.0f)), 0, 255));
            outRgba8[idx + 3] = defaultGlossByte;
        }
    } else {
        outRgba8.resize(targetPixels * 4u);
        for (size_t i = 0; i < targetPixels; ++i) {
            const size_t idx = i * 4u;
            outRgba8[idx + 0] = 128u;
            outRgba8[idx + 1] = 128u;
            outRgba8[idx + 2] = 255u;
            outRgba8[idx + 3] = defaultGlossByte;
        }
    }

    if (glossPixels && glossW > 0 && glossH > 0) {
        const int safeGCh = std::clamp(glossChannels, 1, 4);
        const size_t srcPixels = static_cast<size_t>(glossW) * static_cast<size_t>(glossH);
        std::vector<uint8_t> glossR8(srcPixels);
        for (size_t i = 0; i < srcPixels; ++i) {
            glossR8[i] = ExtractLuminance(&glossPixels[i * static_cast<size_t>(safeGCh)], safeGCh);
        }
        std::vector<uint8_t> resizedGloss;
        ResizeR8Bilinear(glossR8.data(), glossW, glossH, targetW, targetH, resizedGloss);
        for (size_t i = 0; i < targetPixels; ++i) {
            outRgba8[i * 4u + 3] = resizedGloss[i];
        }
    }

    return true;
}

ResolvedTerrainMaps TerrainTexturePacker::ResolveTerrainMapCompanions(const std::string& diffusePath,
                                                                        const std::string& explicitHeightPath,
                                                                        const std::string& explicitNormalPath) {
    ENGINE_CORE_TRACE_FUNC();
    ResolvedTerrainMaps out;
    FileExistsResolved(diffusePath, out.DiffusePath);
    FileExistsResolved(explicitHeightPath, out.HeightPath);
    FileExistsResolved(explicitNormalPath, out.NormalPath);

    if (!diffusePath.empty()) {
        const std::filesystem::path probeBase(!out.DiffusePath.empty() ? out.DiffusePath : diffusePath);
        if (out.HeightPath.empty()) {
            out.HeightPath = ProbeCompanionSuffix(probeBase, "_h");
        }
        if (out.NormalPath.empty()) {
            out.NormalPath = ProbeCompanionSuffix(probeBase, "_n");
        }
        ENGINE_CORE_DEBUG("TerrainTexturePacker: Resolved companions for '{}' -> diffuse='{}', height='{}', normal='{}'",
                          diffusePath, out.DiffusePath, out.HeightPath, out.NormalPath);
    }
    return out;
}

bool TerrainTexturePacker::BuildAlbedoHeightSliceFromFiles(const std::string& diffusePath,
                                                           const std::string& heightPath,
                                                           uint32_t targetW,
                                                           uint32_t targetH,
                                                           const glm::u8vec4& fallbackRgba,
                                                           std::vector<uint8_t>& outRgba8) {
    ENGINE_CORE_TRACE_FUNC();
    if (targetW == 0 || targetH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::BuildAlbedoHeightSliceFromFiles rejected zero target dimensions ({}x{})",
                         targetW, targetH);
        return false;
    }

    std::string resolvedDiffuse;
    std::string resolvedHeight;
    FileExistsResolved(diffusePath, resolvedDiffuse);
    FileExistsResolved(heightPath, resolvedHeight);

    stbi_set_flip_vertically_on_load_thread(1);

    int dw = 0, dh = 0, dch = 0;
    StbiPtr dPixels(!resolvedDiffuse.empty() ? stbi_load(resolvedDiffuse.c_str(), &dw, &dh, &dch, 0) : nullptr);

    int hw = 0, hh = 0, hch = 0;
    StbiPtr hPixels(!resolvedHeight.empty() ? stbi_load(resolvedHeight.c_str(), &hw, &hh, &hch, 0) : nullptr);

    if (!diffusePath.empty() && !dPixels) {
        ENGINE_CORE_WARN("TerrainTexturePacker: Failed to load terrain diffuse '{}' (using solid fallback color)", diffusePath);
    }
    if (!heightPath.empty() && !hPixels) {
        ENGINE_CORE_WARN("TerrainTexturePacker: Failed to load terrain height map '{}' (using fallback height)", heightPath);
    }

    if (!dPixels || dw <= 0 || dh <= 0) {
        const uint8_t solidPixel[4] = { fallbackRgba.r, fallbackRgba.g, fallbackRgba.b, fallbackRgba.a };
        return PackAlbedoHeightRGBA8(solidPixel,
                                     4,
                                     1u,
                                     1u,
                                     hPixels.get(),
                                     hch,
                                     static_cast<uint32_t>(std::max(0, hw)),
                                     static_cast<uint32_t>(std::max(0, hh)),
                                     targetW,
                                     targetH,
                                     outRgba8,
                                     hPixels ? -1 : static_cast<int>(fallbackRgba.a));
    }

    ENGINE_CORE_DEBUG("TerrainTexturePacker: Built albedo+height slice ({}x{}) from '{}' (diffuse {}x{}, height={})",
                      targetW, targetH, resolvedDiffuse, dw, dh,
                      hPixels ? resolvedHeight : "<luminance fallback>");

    return PackAlbedoHeightRGBA8(dPixels.get(),
                                 dch,
                                 static_cast<uint32_t>(dw),
                                 static_cast<uint32_t>(dh),
                                 hPixels.get(),
                                 hch,
                                 static_cast<uint32_t>(std::max(0, hw)),
                                 static_cast<uint32_t>(std::max(0, hh)),
                                 targetW,
                                 targetH,
                                 outRgba8);
}

bool TerrainTexturePacker::BuildNormalGlossSliceFromFiles(const std::string& normalPath,
                                                          float glossiness,
                                                          uint32_t targetW,
                                                          uint32_t targetH,
                                                          std::vector<uint8_t>& outRgba8) {
    ENGINE_CORE_TRACE_FUNC();
    if (targetW == 0 || targetH == 0) {
        ENGINE_CORE_WARN("TerrainTexturePacker::BuildNormalGlossSliceFromFiles rejected zero target dimensions ({}x{})",
                         targetW, targetH);
        return false;
    }

    std::string resolvedNormal;
    FileExistsResolved(normalPath, resolvedNormal);

    stbi_set_flip_vertically_on_load_thread(1);
    int nw = 0, nh = 0, nch = 0;
    StbiPtr nPixels(!resolvedNormal.empty() ? stbi_load(resolvedNormal.c_str(), &nw, &nh, &nch, 0) : nullptr);

    if (!normalPath.empty() && !nPixels) {
        ENGINE_CORE_WARN("TerrainTexturePacker: Failed to load terrain normal map '{}' (using flat +Z fallback)", normalPath);
    } else if (nPixels) {
        ENGINE_CORE_DEBUG("TerrainTexturePacker: Built normal+gloss slice ({}x{}, gloss={:.2f}) from '{}'",
                          targetW, targetH, glossiness, resolvedNormal);
    }

    return PackNormalGlossRGBA8(nPixels.get(),
                                nch,
                                static_cast<uint32_t>(std::max(0, nw)),
                                static_cast<uint32_t>(std::max(0, nh)),
                                glossiness,
                                nullptr,
                                0,
                                0u,
                                0u,
                                targetW,
                                targetH,
                                outRgba8);
}

bool TerrainTexturePacker::LoadCompressedDDSSlice(const std::string& ddsPath, PackedTerrainSlice& outSlice) {
    ENGINE_CORE_TRACE_FUNC();
    outSlice = PackedTerrainSlice{};
    std::string resolvedPath;
    if (!FileExistsResolved(ddsPath, resolvedPath) || !DDSLoader::IsDDS(resolvedPath)) {
        ENGINE_CORE_WARN("TerrainTexturePacker::LoadCompressedDDSSlice: File missing or not DDS '{}'", ddsPath);
        return false;
    }

    std::ifstream file(resolvedPath, std::ios::binary | std::ios::ate);
    if (!file) {
        ENGINE_CORE_ERROR("TerrainTexturePacker::LoadCompressedDDSSlice: Failed to open '{}'", resolvedPath);
        return false;
    }
    const std::streamsize fileSize = file.tellg();
    if (fileSize < 128) {
        ENGINE_CORE_ERROR("TerrainTexturePacker::LoadCompressedDDSSlice: File '{}' too small ({} bytes)", resolvedPath, fileSize);
        return false;
    }
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> raw(static_cast<size_t>(fileSize));
    if (!file.read(reinterpret_cast<char*>(raw.data()), fileSize)) {
        ENGINE_CORE_ERROR("TerrainTexturePacker::LoadCompressedDDSSlice: Failed reading '{}'", resolvedPath);
        return false;
    }

    const DDSInfo info = DDSLoader::ParseDDS(raw.data(), raw.size());
    if (!info.Valid || info.Mips.empty() || info.GLFormat == 0u) {
        ENGINE_CORE_ERROR("TerrainTexturePacker::LoadCompressedDDSSlice: Invalid DDS payload '{}'", resolvedPath);
        return false;
    }

    outSlice.Width = static_cast<uint32_t>(info.Width);
    outSlice.Height = static_cast<uint32_t>(info.Height);
    outSlice.MipCount = info.MipCount;
    outSlice.CompressedGLFormat = info.GLFormat;

    size_t totalBytes = 0;
    for (const auto& mip : info.Mips) {
        totalBytes += mip.SizeBytes;
    }
    outSlice.Data.resize(totalBytes);
    outSlice.MipOffsets.reserve(info.Mips.size());
    outSlice.MipSizes.reserve(info.Mips.size());
    outSlice.MipDimensions.reserve(info.Mips.size());

    size_t writeOffset = 0;
    for (const auto& mip : info.Mips) {
        outSlice.MipOffsets.push_back(static_cast<uint32_t>(writeOffset));
        outSlice.MipSizes.push_back(mip.SizeBytes);
        outSlice.MipDimensions.emplace_back(static_cast<uint32_t>(mip.Width), static_cast<uint32_t>(mip.Height));
        std::memcpy(outSlice.Data.data() + writeOffset, mip.Data, mip.SizeBytes);
        writeOffset += mip.SizeBytes;
    }
    ENGINE_CORE_DEBUG("TerrainTexturePacker: Loaded compressed DDS slice '{}' ({}x{}, mips={}, fmt=0x{:X})",
                      resolvedPath, outSlice.Width, outSlice.Height, outSlice.MipCount, outSlice.CompressedGLFormat);
    return true;
}

void TerrainTexturePacker::BuildSolidBC7MipChain(uint32_t width,
                                                 uint32_t height,
                                                 uint32_t mipCount,
                                                 uint32_t compressedGLFormat,
                                                 const glm::u8vec4& rgba,
                                                 PackedTerrainSlice& outSlice) {
    ENGINE_CORE_TRACE_FUNC();
    // Encode exact BC7 Mode 6 constant block (7-bit endpoints + P-bit=0, indices=0)
    const uint64_t r7 = static_cast<uint64_t>(rgba.r >> 1);
    const uint64_t g7 = static_cast<uint64_t>(rgba.g >> 1);
    const uint64_t b7 = static_cast<uint64_t>(rgba.b >> 1);
    const uint64_t a7 = static_cast<uint64_t>(rgba.a >> 1);
    const uint64_t word0 = 0x40ULL |
                           (r7 << 7)  | (r7 << 14) |
                           (g7 << 21) | (g7 << 28) |
                           (b7 << 35) | (b7 << 42) |
                           (a7 << 49) | (a7 << 56);
    const uint64_t word1 = 0ULL;
    uint8_t block[16]{};
    std::memcpy(block + 0, &word0, 8);
    std::memcpy(block + 8, &word1, 8);
    BuildUniformCompressedMipChain(width, height, mipCount, compressedGLFormat, block, outSlice);
}

void TerrainTexturePacker::BuildFlatBC5MipChain(uint32_t width,
                                                uint32_t height,
                                                uint32_t mipCount,
                                                uint32_t compressedGLFormat,
                                                PackedTerrainSlice& outSlice) {
    ENGINE_CORE_TRACE_FUNC();
    // BC5 RGTC2 block: 8 bytes R (128,128) + 8 bytes G (128,128) -> flat tangent normal (0, 0, +1)
    const uint8_t block[16] = {
        128u, 128u, 0u, 0u, 0u, 0u, 0u, 0u,
        128u, 128u, 0u, 0u, 0u, 0u, 0u, 0u
    };
    BuildUniformCompressedMipChain(width, height, mipCount, compressedGLFormat, block, outSlice);
}

} // namespace Engine
