#include <gtest/gtest.h>
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Renderer/Terrain/TerrainTexturePacker.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/Texture2DArray.h"
#include <stb_image_write.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>
#include <vector>

#ifndef GL_COMPRESSED_RGBA_BPTC_UNORM
#define GL_COMPRESSED_RGBA_BPTC_UNORM 0x8E8C
#endif
#ifndef GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM
#define GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM 0x8E8D
#endif
#ifndef GL_COMPRESSED_RED_RGTC1
#define GL_COMPRESSED_RED_RGTC1 0x8DBB
#endif
#ifndef GL_COMPRESSED_RG_RGTC2
#define GL_COMPRESSED_RG_RGTC2 0x8DBD
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif

namespace {

std::vector<uint8_t> CreateSyntheticDDS(int width,
                                        int height,
                                        uint32_t mipCount,
                                        uint32_t dxgiFormat,
                                        uint32_t legacyFourCC = 0) {
    const bool useDX10 = (legacyFourCC == 0);
    const size_t headerSize = 4 + 124 + (useDX10 ? 20 : 0);

    uint32_t bytesPerBlock = 16;
    if (useDX10) {
        if (dxgiFormat == 71 || dxgiFormat == 72 || dxgiFormat == 80 || dxgiFormat == 81) {
            bytesPerBlock = 8;
        }
    } else {
        if (legacyFourCC == 0x31545844 /* DXT1 */ || legacyFourCC == 0x55344342 /* BC4U */ || legacyFourCC == 0x31495441 /* ATI1 */) {
            bytesPerBlock = 8;
        }
    }

    size_t totalDataSize = 0;
    int curW = width;
    int curH = height;
    for (uint32_t i = 0; i < mipCount; ++i) {
        const uint32_t blocksX = static_cast<uint32_t>(std::max(1, (curW + 3) / 4));
        const uint32_t blocksY = static_cast<uint32_t>(std::max(1, (curH + 3) / 4));
        totalDataSize += blocksX * blocksY * bytesPerBlock;
        curW = std::max(1, curW / 2);
        curH = std::max(1, curH / 2);
    }

    std::vector<uint8_t> buffer(headerSize + totalDataSize, 0xAB);

    // 1. Magic
    const uint32_t magic = 0x20534444; // "DDS "
    std::memcpy(buffer.data(), &magic, 4);

    // 2. DDS_HEADER (124 bytes)
    const uint32_t dwSize = 124;
    std::memcpy(buffer.data() + 4, &dwSize, 4);

    // dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PIXELFORMAT | DDSD_MIPMAPCOUNT
    const uint32_t dwFlags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000;
    std::memcpy(buffer.data() + 8, &dwFlags, 4);

    const uint32_t h = static_cast<uint32_t>(height);
    std::memcpy(buffer.data() + 12, &h, 4);

    const uint32_t w = static_cast<uint32_t>(width);
    std::memcpy(buffer.data() + 16, &w, 4);

    const uint32_t pitch = static_cast<uint32_t>(totalDataSize);
    std::memcpy(buffer.data() + 20, &pitch, 4);

    std::memcpy(buffer.data() + 28, &mipCount, 4);

    // ddspf at offset 4 + 72 = 76
    const uint32_t spfSize = 32;
    std::memcpy(buffer.data() + 76, &spfSize, 4);
    const uint32_t spfFlags = 0x4; // DDPF_FOURCC
    std::memcpy(buffer.data() + 80, &spfFlags, 4);
    const uint32_t fourCC = useDX10 ? 0x30315844 /* "DX10" */ : legacyFourCC;
    std::memcpy(buffer.data() + 84, &fourCC, 4);

    if (useDX10) {
        // DDS_HEADER_DXT10 at offset 128
        std::memcpy(buffer.data() + 128, &dxgiFormat, 4);
        const uint32_t dim = 3; // D3D10_RESOURCE_DIMENSION_TEXTURE2D
        std::memcpy(buffer.data() + 132, &dim, 4);
        const uint32_t arraySize = 1;
        std::memcpy(buffer.data() + 140, &arraySize, 4);
    }

    return buffer;
}

void WriteTestPng(const std::filesystem::path& path, uint32_t width, uint32_t height) {
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u, 200u);
    stbi_flip_vertically_on_write(0);
    stbi_write_png(path.string().c_str(), static_cast<int>(width), static_cast<int>(height), 4, pixels.data(), static_cast<int>(width * 4u));
}

TEST(CompressedTextureTest, ParseSyntheticBC7DDS) {
    // 16x16 with 3 mips (16x16, 8x8, 4x4)
    auto buffer = CreateSyntheticDDS(16, 16, 3, 98 /* BC7_UNORM */);
    EXPECT_GT(buffer.size(), 148u);

    Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
    EXPECT_TRUE(dds.Valid);
    EXPECT_EQ(dds.Width, 16);
    EXPECT_EQ(dds.Height, 16);
    EXPECT_EQ(dds.MipCount, 3u);
    EXPECT_EQ(dds.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RGBA_BPTC_UNORM));
    EXPECT_EQ(dds.BytesPerBlock, 16u);

    ASSERT_EQ(dds.Mips.size(), 3u);
    // Level 0: 16x16 -> (4x4) blocks * 16 bytes = 256 bytes
    EXPECT_EQ(dds.Mips[0].Width, 16);
    EXPECT_EQ(dds.Mips[0].Height, 16);
    EXPECT_EQ(dds.Mips[0].SizeBytes, 256u);
    // Level 1: 8x8 -> (2x2) blocks * 16 bytes = 64 bytes
    EXPECT_EQ(dds.Mips[1].Width, 8);
    EXPECT_EQ(dds.Mips[1].Height, 8);
    EXPECT_EQ(dds.Mips[1].SizeBytes, 64u);
    // Level 2: 4x4 -> (1x1) block * 16 bytes = 16 bytes
    EXPECT_EQ(dds.Mips[2].Width, 4);
    EXPECT_EQ(dds.Mips[2].Height, 4);
    EXPECT_EQ(dds.Mips[2].SizeBytes, 16u);
}

TEST(CompressedTextureTest, HeadlessTextureLoadingBC7) {
    const auto tempDir = std::filesystem::temp_directory_path() / "engine_test_bc7";
    std::filesystem::create_directories(tempDir);
    const auto ddsPath = tempDir / "hero_standee.dds";

    auto buffer = CreateSyntheticDDS(16, 16, 3, 98 /* BC7_UNORM */);
    {
        std::ofstream out(ddsPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(buffer.data()), buffer.size());
    }

    EXPECT_TRUE(Engine::Texture::IsDDS(ddsPath.string()));

    Engine::Texture texture(ddsPath.string());
    EXPECT_TRUE(texture.IsLoaded());
    EXPECT_TRUE(texture.IsCompressed());
    EXPECT_EQ(texture.GetWidth(), 16);
    EXPECT_EQ(texture.GetHeight(), 16);
    EXPECT_EQ(texture.GetMipCount(), 3u);
    EXPECT_TRUE(texture.HasMipmaps());
    EXPECT_EQ(texture.GetCompressedFormat(), static_cast<uint32_t>(GL_COMPRESSED_RGBA_BPTC_UNORM));

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

TEST(CompressedTextureTest, ParseBC5NormalMap) {
    // BC5 tangent normal map (dxgiFormat = 83)
    auto buffer = CreateSyntheticDDS(32, 32, 1, 83 /* BC5_UNORM */);
    Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
    EXPECT_TRUE(dds.Valid);
    EXPECT_EQ(dds.Width, 32);
    EXPECT_EQ(dds.Height, 32);
    EXPECT_EQ(dds.MipCount, 1u);
    EXPECT_EQ(dds.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RG_RGTC2));
    EXPECT_EQ(dds.BytesPerBlock, 16u);
    ASSERT_EQ(dds.Mips.size(), 1u);
    // 32x32 -> (8x8) blocks * 16 bytes = 1024 bytes
    EXPECT_EQ(dds.Mips[0].SizeBytes, 1024u);
}

TEST(CompressedTextureTest, ParseBC4SingleChannel) {
    // BC4 height/roughness map (dxgiFormat = 80, 8 bytes per block)
    auto buffer = CreateSyntheticDDS(32, 32, 1, 80 /* BC4_UNORM */);
    Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
    EXPECT_TRUE(dds.Valid);
    EXPECT_EQ(dds.Width, 32);
    EXPECT_EQ(dds.Height, 32);
    EXPECT_EQ(dds.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RED_RGTC1));
    EXPECT_EQ(dds.BytesPerBlock, 8u);
    ASSERT_EQ(dds.Mips.size(), 1u);
    // 32x32 -> (8x8) blocks * 8 bytes = 512 bytes
    EXPECT_EQ(dds.Mips[0].SizeBytes, 512u);
}

TEST(CompressedTextureTest, ParseLegacyFourCC) {
    // DXT1 (0x31545844)
    auto bufDXT1 = CreateSyntheticDDS(16, 16, 1, 0, 0x31545844);
    auto ddsDXT1 = Engine::Texture::ParseDDS(bufDXT1.data(), bufDXT1.size());
    EXPECT_TRUE(ddsDXT1.Valid);
    EXPECT_EQ(ddsDXT1.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RGBA_S3TC_DXT1_EXT));
    EXPECT_EQ(ddsDXT1.BytesPerBlock, 8u);

    // DXT5 (0x35545844)
    auto bufDXT5 = CreateSyntheticDDS(16, 16, 1, 0, 0x35545844);
    auto ddsDXT5 = Engine::Texture::ParseDDS(bufDXT5.data(), bufDXT5.size());
    EXPECT_TRUE(ddsDXT5.Valid);
    EXPECT_EQ(ddsDXT5.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RGBA_S3TC_DXT5_EXT));
    EXPECT_EQ(ddsDXT5.BytesPerBlock, 16u);

    // ATI2 (0x32495441)
    auto bufATI2 = CreateSyntheticDDS(16, 16, 1, 0, 0x32495441);
    auto ddsATI2 = Engine::Texture::ParseDDS(bufATI2.data(), bufATI2.size());
    EXPECT_TRUE(ddsATI2.Valid);
    EXPECT_EQ(ddsATI2.GLFormat, static_cast<uint32_t>(GL_COMPRESSED_RG_RGTC2));
    EXPECT_EQ(ddsATI2.BytesPerBlock, 16u);
}

TEST(CompressedTextureTest, CorruptedAndTruncatedDDSRejection) {
    // 1. Truncated buffer (< 128 bytes)
    std::vector<uint8_t> shortBuf(64, 0);
    EXPECT_FALSE(Engine::Texture::ParseDDS(shortBuf.data(), shortBuf.size()).Valid);

    // 2. Corrupt magic
    auto validBuf = CreateSyntheticDDS(16, 16, 1, 98);
    validBuf[0] = 'X';
    EXPECT_FALSE(Engine::Texture::ParseDDS(validBuf.data(), validBuf.size()).Valid);

    // 3. Header size mismatch
    validBuf = CreateSyntheticDDS(16, 16, 1, 98);
    uint32_t badSize = 100;
    std::memcpy(validBuf.data() + 4, &badSize, 4);
    EXPECT_FALSE(Engine::Texture::ParseDDS(validBuf.data(), validBuf.size()).Valid);

    // 4. Truncated mip payload
    validBuf = CreateSyntheticDDS(16, 16, 1, 98);
    validBuf.resize(148 + 10); // Less than the needed 256 bytes
    EXPECT_FALSE(Engine::Texture::ParseDDS(validBuf.data(), validBuf.size()).Valid);

    // 5. Instantiating a Texture with a corrupted file fails gracefully without crash
    const auto tempDir = std::filesystem::temp_directory_path() / "engine_test_corrupt_dds";
    std::filesystem::create_directories(tempDir);
    const auto badDdsPath = tempDir / "corrupted.dds";
    {
        std::ofstream out(badDdsPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(validBuf.data()), validBuf.size());
    }

    Engine::Texture badTex(badDdsPath.string());
    EXPECT_FALSE(badTex.IsLoaded());

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

TEST(CompressedTextureTest, ResourceManagerSiblingResolution) {
    const auto tempDir = std::filesystem::temp_directory_path() / "engine_test_sibling_res";
    std::filesystem::create_directories(tempDir);

    const auto pngPath = tempDir / "atlas_character.png";
    const auto ddsPath = tempDir / "atlas_character.dds";

    WriteTestPng(pngPath, 16, 16);
    auto ddsBuf = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
    {
        std::ofstream out(ddsPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(ddsBuf.data()), ddsBuf.size());
    }

    // Ensure dds has mtime >= png
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto nowTime = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time(pngPath, nowTime - std::chrono::seconds(10));
    std::filesystem::last_write_time(ddsPath, nowTime);

    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::Texture>();

    // Requesting png should resolve and load the sibling DDS!
    auto loadedTex = Engine::ResourceManager::LoadTexture(pngPath.string());
    ASSERT_NE(loadedTex, nullptr);
    EXPECT_TRUE(loadedTex->IsLoaded());
    EXPECT_TRUE(loadedTex->IsCompressed());
    EXPECT_EQ(loadedTex->GetCompressedFormat(), static_cast<uint32_t>(GL_COMPRESSED_RGBA_BPTC_UNORM));

    // Now update PNG so png mtime > dds (artist hot iteration)
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::filesystem::last_write_time(pngPath, std::filesystem::file_time_type::clock::now());

    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::Texture>();

    auto iteratedTex = Engine::ResourceManager::LoadTexture(pngPath.string());
    ASSERT_NE(iteratedTex, nullptr);
    EXPECT_TRUE(iteratedTex->IsLoaded());
    // Should now be uncompressed PNG!
    EXPECT_FALSE(iteratedTex->IsCompressed());

    // Now delete PNG, leaving only DDS sibling
    std::error_code ec;
    std::filesystem::remove(pngPath, ec);

    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::Texture>();

    auto fallbackDdsTex = Engine::ResourceManager::LoadTexture(pngPath.string());
    ASSERT_NE(fallbackDdsTex, nullptr);
    EXPECT_TRUE(fallbackDdsTex->IsLoaded());
    EXPECT_TRUE(fallbackDdsTex->IsCompressed());

    std::filesystem::remove_all(tempDir, ec);
}

TEST(CompressedTextureTest, AsyncDDSLoading) {
    if (!Engine::JobSystem::IsInitialized() || Engine::JobSystem::GetWorkerCount() == 0) {
        Engine::JobSystem::Shutdown();
        Engine::JobSystem::Init(4);
    }

    const auto tempDir = std::filesystem::temp_directory_path() / "engine_test_async_dds";
    std::filesystem::create_directories(tempDir);
    const auto ddsPath = tempDir / "async_terrain_bc7.dds";

    auto ddsBuf = CreateSyntheticDDS(16, 16, 2, 98 /* BC7_UNORM */);
    {
        std::ofstream out(ddsPath, std::ios::binary);
        out.write(reinterpret_cast<const char*>(ddsBuf.data()), ddsBuf.size());
    }

    Engine::ResourceManager::ClearPathCache();
    Engine::ResourceManager::ClearType<Engine::Texture>();

    auto placeholder = Engine::ResourceManager::LoadTextureAsync(ddsPath.string());
    ASSERT_NE(placeholder, nullptr);

    Engine::ResourceManager::WaitForPendingUploads();

    EXPECT_TRUE(placeholder->IsLoaded());
    EXPECT_TRUE(placeholder->IsCompressed());
    EXPECT_EQ(placeholder->GetWidth(), 16);
    EXPECT_EQ(placeholder->GetHeight(), 16);
    EXPECT_EQ(placeholder->GetMipCount(), 2u);
    EXPECT_EQ(placeholder->GetCompressedFormat(), static_cast<uint32_t>(GL_COMPRESSED_RGBA_BPTC_UNORM));

    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
}

TEST(CompressedTextureTest, MalformedDDSRejectionAndFormatCorrection) {
    // 1. dwMipMapCount overflow / OOM DoS guard (0xFFFFFFFF)
    {
        auto buffer = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
        const uint32_t maliciousMipCount = 0xFFFFFFFF;
        std::memcpy(buffer.data() + 28, &maliciousMipCount, sizeof(uint32_t));
        Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
        EXPECT_FALSE(dds.Valid);
    }

    // 2. dwWidth integer overflow guard (0x80000000)
    {
        auto buffer = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
        const uint32_t maliciousWidth = 0x80000000;
        std::memcpy(buffer.data() + 16, &maliciousWidth, sizeof(uint32_t));
        Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
        EXPECT_FALSE(dds.Valid);
    }

    // 3. DX10 arraySize > 1 (cubemaps/texture arrays not supported in 2D loader)
    {
        auto buffer = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
        const uint32_t cubemapArraySize = 6;
        std::memcpy(buffer.data() + 140, &cubemapArraySize, sizeof(uint32_t));
        Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
        EXPECT_FALSE(dds.Valid);
    }

    // 4. DX10 resourceDimension != 3 (e.g. 2 = 1D texture)
    {
        auto buffer = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
        const uint32_t dim1D = 2; // D3D10_RESOURCE_DIMENSION_TEXTURE1D
        std::memcpy(buffer.data() + 132, &dim1D, sizeof(uint32_t));
        Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
        EXPECT_FALSE(dds.Valid);
    }

    // 5. DXGI format 75 (BC2_UNORM_SRGB) mapped to GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT (0x8C4E)
    {
        auto buffer = CreateSyntheticDDS(16, 16, 1, 75 /* BC2_UNORM_SRGB */);
        Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
        EXPECT_TRUE(dds.Valid);
        EXPECT_EQ(dds.GLFormat, 0x8C4Eu /* GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT */);
    }
}

TEST(CompressedTextureTest, CompressedSetDataGuard) {
    auto buffer = CreateSyntheticDDS(16, 16, 1, 98 /* BC7_UNORM */);
    Engine::DDSInfo dds = Engine::Texture::ParseDDS(buffer.data(), buffer.size());
    ASSERT_TRUE(dds.Valid);

    Engine::Texture tex(16, 16, nullptr);
    tex.PopulateFromCompressedData(dds.Width, dds.Height, dds.GLFormat, dds.Mips);
    EXPECT_TRUE(tex.IsCompressed());

    // Calling SetData on compressed texture must be safely rejected
    std::vector<uint8_t> dummyRgba(16 * 16 * 4, 255);
    tex.SetData(dummyRgba.data(), static_cast<uint32_t>(dummyRgba.size()));
    tex.SetSubData(0, 0, 8, 8, dummyRgba.data());
    EXPECT_TRUE(tex.IsCompressed());
}

TEST(CompressedTextureTest, CompressedBC7AndBC5TerrainSlicesAndTexture2DArray) {
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "perf11_dds_slice_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);

    const std::filesystem::path bc7Path = tempDir / "grass_ah.dds";
    const std::filesystem::path bc5Path = tempDir / "grass_n.dds";

    {
        auto bc7Bytes = CreateSyntheticDDS(16, 16, 3, 98 /* DXGI_FORMAT_BC7_UNORM */);
        std::ofstream out(bc7Path, std::ios::binary);
        ASSERT_TRUE(out.is_open());
        out.write(reinterpret_cast<const char*>(bc7Bytes.data()), static_cast<std::streamsize>(bc7Bytes.size()));
    }
    {
        auto bc5Bytes = CreateSyntheticDDS(16, 16, 3, 83 /* DXGI_FORMAT_BC5_UNORM */);
        std::ofstream out(bc5Path, std::ios::binary);
        ASSERT_TRUE(out.is_open());
        out.write(reinterpret_cast<const char*>(bc5Bytes.data()), static_cast<std::streamsize>(bc5Bytes.size()));
    }

    Engine::PackedTerrainSlice bc7Slice;
    ASSERT_TRUE(Engine::TerrainTexturePacker::LoadCompressedDDSSlice(bc7Path.string(), bc7Slice));
    EXPECT_TRUE(bc7Slice.IsCompressed());
    EXPECT_EQ(bc7Slice.Width, 16u);
    EXPECT_EQ(bc7Slice.Height, 16u);
    EXPECT_EQ(bc7Slice.MipCount, 3u);
    EXPECT_EQ(bc7Slice.CompressedGLFormat, GL_COMPRESSED_RGBA_BPTC_UNORM);
    ASSERT_EQ(bc7Slice.MipSizes.size(), 3u);

    Engine::PackedTerrainSlice bc5Slice;
    ASSERT_TRUE(Engine::TerrainTexturePacker::LoadCompressedDDSSlice(bc5Path.string(), bc5Slice));
    EXPECT_TRUE(bc5Slice.IsCompressed());
    EXPECT_EQ(bc5Slice.CompressedGLFormat, GL_COMPRESSED_RG_RGTC2);

    // Fallback compressed mip-chain generators match exact dimensions and mip counts
    Engine::PackedTerrainSlice solidBC7;
    Engine::TerrainTexturePacker::BuildSolidBC7MipChain(16u, 16u, 3u, GL_COMPRESSED_RGBA_BPTC_UNORM, { 62, 98, 66, 255 }, solidBC7);
    EXPECT_EQ(solidBC7.MipSizes, bc7Slice.MipSizes);

    Engine::PackedTerrainSlice flatBC5;
    Engine::TerrainTexturePacker::BuildFlatBC5MipChain(16u, 16u, 3u, GL_COMPRESSED_RG_RGTC2, flatBC5);
    EXPECT_EQ(flatBC5.MipSizes, bc5Slice.MipSizes);

    // Upload into compressed Texture2DArray (headless-safe)
    Engine::Texture2DArray compressedArray(16u, 16u, 8u, GL_COMPRESSED_RGBA_BPTC_UNORM, 3u, true, true);
    EXPECT_TRUE(compressedArray.IsCompressed());
    EXPECT_EQ(compressedArray.GetCompressedGLFormat(), GL_COMPRESSED_RGBA_BPTC_UNORM);
    EXPECT_EQ(compressedArray.GetMipCount(), 3u);
    for (uint32_t m = 0; m < bc7Slice.MipCount; ++m) {
        compressedArray.SetCompressedLayerData(0u, m, bc7Slice.MipDimensions[m].x, bc7Slice.MipDimensions[m].y,
                                               bc7Slice.MipSizes[m], bc7Slice.Data.data() + bc7Slice.MipOffsets[m]);
    }
    EXPECT_TRUE(compressedArray.HasUploadedLayer(0u));
    EXPECT_FALSE(compressedArray.HasUploadedLayer(1u));

    std::filesystem::remove_all(tempDir, ec);
}

} // namespace
