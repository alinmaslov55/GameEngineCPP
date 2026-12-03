#include <gtest/gtest.h>
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Utils/CutoutProcessor.h"
#include <stb_image_write.h>
#include <filesystem>
#include <vector>
#include <atomic>
#include <thread>

namespace {

void WriteTestPng(const std::filesystem::path& path, uint32_t width, uint32_t height, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 4u);
    for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i) {
        pixels[i * 4 + 0] = r;
        pixels[i * 4 + 1] = g;
        pixels[i * 4 + 2] = b;
        pixels[i * 4 + 3] = a;
    }
    stbi_flip_vertically_on_write(0);
    stbi_write_png(path.string().c_str(), static_cast<int>(width), static_cast<int>(height), 4, pixels.data(), static_cast<int>(width * 4u));
}

TEST(AsyncTextureLoadingTest, ReturnsPlaceholderImmediatelyAndCompletesInBackground) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);
    EXPECT_TRUE(Engine::JobSystem::IsInitialized());

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_test_1";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path testPng = tempDir / "async_test_32x32.png";
    WriteTestPng(testPng, 32, 32, 200, 100, 50, 255);

    // 1. Immediately returns a valid 1x1 placeholder texture before background decode finishes
    auto tex = Engine::ResourceManager::LoadTextureAsync(testPng.string());
    ASSERT_NE(tex, nullptr);
    EXPECT_EQ(tex->GetFilepath(), Engine::ResourceManager::ResolvePath(testPng.string()));

    // 2. Wait for background worker threads to decode and flush to OpenGL / metadata
    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);

    // 3. Texture should now be fully populated with real dimensions
    EXPECT_TRUE(tex->IsLoaded());
    EXPECT_EQ(tex->GetWidth(), 32);
    EXPECT_EQ(tex->GetHeight(), 32);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, ConcurrentDuplicateRequestsReturnSamePlaceholder) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_test_2";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path testPng = tempDir / "duplicate_test.png";
    WriteTestPng(testPng, 64, 64, 40, 140, 240, 255);

    // Duplicate concurrent async loads must return the exact same shared_ptr placeholder
    auto tex1 = Engine::ResourceManager::LoadTextureAsync(testPng.string());
    auto tex2 = Engine::ResourceManager::LoadTextureAsync(testPng.string());
    EXPECT_EQ(tex1, tex2);

    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_TRUE(tex1->IsLoaded());
    EXPECT_TRUE(tex2->IsLoaded());
    EXPECT_EQ(tex1->GetWidth(), 64);
    EXPECT_EQ(tex2->GetWidth(), 64);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, IncrementalUploadBatchingBoundsFrameTime) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_test_3";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);

    const std::filesystem::path pngA = tempDir / "texA.png";
    const std::filesystem::path pngB = tempDir / "texB.png";
    const std::filesystem::path pngC = tempDir / "texC.png";
    WriteTestPng(pngA, 16, 16, 10, 20, 30);
    WriteTestPng(pngB, 16, 16, 40, 50, 60);
    WriteTestPng(pngC, 16, 16, 70, 80, 90);

    auto texA = Engine::ResourceManager::LoadTextureAsync(pngA.string());
    auto texB = Engine::ResourceManager::LoadTextureAsync(pngB.string());
    auto texC = Engine::ResourceManager::LoadTextureAsync(pngC.string());

    // Wait until background decoding jobs have placed their buffers in the pending upload queue
    while (Engine::ResourceManager::GetActiveAsyncLoadCount() > 0) {
        if (!Engine::JobSystem::ExecuteOneJob()) {
            std::this_thread::yield();
        }
    }

    // Process exactly 1 upload per frame tick to bound frame time
    size_t processedFirst = Engine::ResourceManager::ProcessPendingUploads(1);
    EXPECT_EQ(processedFirst, 1u);

    // Process remaining uploads (maxUploads = 0 flushes all available)
    size_t processedRemaining = Engine::ResourceManager::ProcessPendingUploads(0);
    EXPECT_EQ(processedRemaining, 2u);

    EXPECT_TRUE(texA->IsLoaded());
    EXPECT_TRUE(texB->IsLoaded());
    EXPECT_TRUE(texC->IsLoaded());

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(CutoutProcessorAsyncTest, ProcessFileAsyncExecutesInBackgroundAndInvokesCallback) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_cutout_async_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);

    const std::filesystem::path inPng = tempDir / "raw_banner_green.png";
    const std::filesystem::path outPng = tempDir / "banner_cutout.png";

    // 24x24 image with chroma green background and crimson rectangle
    const uint32_t w = 24u, h = 24u;
    std::vector<uint8_t> greenImg(static_cast<size_t>(w) * h * 4u, 0u);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4u;
            greenImg[idx + 0] = 0u;
            greenImg[idx + 1] = 255u; // Chroma green
            greenImg[idx + 2] = 0u;
            greenImg[idx + 3] = 255u;
        }
    }
    for (uint32_t y = 4; y <= 17; ++y) {
        for (uint32_t x = 8; x <= 15; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4u;
            greenImg[idx + 0] = 180u;
            greenImg[idx + 1] = 20u;
            greenImg[idx + 2] = 30u;
            greenImg[idx + 3] = 255u;
        }
    }

    stbi_flip_vertically_on_write(0);
    ASSERT_NE(stbi_write_png(inPng.string().c_str(), static_cast<int>(w), static_cast<int>(h), 4, greenImg.data(), static_cast<int>(w * 4u)), 0);

    Engine::CutoutProcessSettings settings;
    settings.BackgroundMode = Engine::CutoutKeyMode::ChromaGreen;
    settings.AutoTrimAndBottomFlush = true;

    std::atomic<bool> callbackFired{ false };
    Engine::CutoutProcessResult capturedResult;

    Engine::JobHandle handle = Engine::CutoutProcessor::ProcessFileAsync(
        inPng, outPng, settings, [&](const Engine::CutoutProcessResult& res) {
            capturedResult = res;
            callbackFired.store(true, std::memory_order_release);
        });

    EXPECT_TRUE(handle.IsValid());
    handle.Wait();

    EXPECT_TRUE(callbackFired.load(std::memory_order_acquire));
    EXPECT_TRUE(capturedResult.Success);
    EXPECT_TRUE(std::filesystem::exists(outPng, ec));
    EXPECT_GT(capturedResult.OutputWidth, 0u);
    EXPECT_GT(capturedResult.OutputHeight, 0u);

    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, FailedAsyncDecodeEvictsPlaceholderAndAllowsReload) {
    Engine::JobSystem::Shutdown();
    Engine::ResourceManager::ClearType<Engine::Texture>();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_fail_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path targetPng = tempDir / "delayed_asset.png";
    std::filesystem::remove(targetPng, ec);

    // Dispatch async load before the file exists -> decode must fail and evict failed placeholder
    auto failedPlaceholder = Engine::ResourceManager::LoadTextureAsync(targetPng.string());
    ASSERT_NE(failedPlaceholder, nullptr);
    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);
    EXPECT_EQ(Engine::ResourceManager::Get<Engine::Texture>(targetPng.string()), nullptr);

    // Create valid PNG and retry -> should now decode and upload cleanly
    WriteTestPng(targetPng, 16, 16, 40, 120, 220, 255);
    auto recovered = Engine::ResourceManager::LoadTextureAsync(targetPng.string());
    ASSERT_NE(recovered, nullptr);
    EXPECT_NE(recovered, failedPlaceholder);
    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_TRUE(recovered->IsLoaded());
    EXPECT_EQ(recovered->GetWidth(), 16);
    EXPECT_EQ(recovered->GetHeight(), 16);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, WaitForPendingUploadsReturnsCleanlyWhenJobSystemShutsDown) {
    Engine::JobSystem::Shutdown();
    Engine::ResourceManager::ClearType<Engine::Texture>();
    Engine::JobSystem::Init(2);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_shutdown_test";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    for (int i = 0; i < 6; ++i) {
        WriteTestPng(tempDir / ("img_" + std::to_string(i) + ".png"), 16, 16, 255, 0, 255, 255);
        (void)Engine::ResourceManager::LoadTextureAsync((tempDir / ("img_" + std::to_string(i) + ".png")).string());
    }

    Engine::JobSystem::Shutdown();
    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
}

TEST(CutoutProcessorAsyncTest, ParallelProcessFileAsyncBatchCompletesWithoutGlobalStateRace) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_cutout_parallel_test";
    std::error_code ec;
    std::filesystem::remove_all(tempDir, ec);
    std::filesystem::create_directories(tempDir, ec);

    constexpr int kCount = 12;
    constexpr uint32_t w = 24;
    constexpr uint32_t h = 24;
    std::vector<uint8_t> greenImg(static_cast<size_t>(w) * h * 4u, 0u);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4u;
            greenImg[idx + 1] = 255u;
            greenImg[idx + 3] = 255u;
        }
    }
    for (uint32_t y = 6; y <= 17; ++y) {
        for (uint32_t x = 6; x <= 17; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4u;
            greenImg[idx + 0] = 200u;
            greenImg[idx + 1] = 30u;
            greenImg[idx + 2] = 40u;
            greenImg[idx + 3] = 255u;
        }
    }

    stbi_flip_vertically_on_write(0);
    std::vector<Engine::JobHandle> handles;
    std::vector<Engine::CutoutProcessResult> results(kCount);
    handles.reserve(kCount);

    Engine::CutoutProcessSettings settings;
    settings.BackgroundMode = Engine::CutoutKeyMode::ChromaGreen;
    settings.AutoTrimAndBottomFlush = true;

    for (int i = 0; i < kCount; ++i) {
        const auto inPng = tempDir / ("in_" + std::to_string(i) + ".png");
        const auto outPng = tempDir / ("out_" + std::to_string(i) + ".png");
        ASSERT_NE(stbi_write_png(inPng.string().c_str(), static_cast<int>(w), static_cast<int>(h), 4, greenImg.data(), static_cast<int>(w * 4u)), 0);
        handles.push_back(Engine::CutoutProcessor::ProcessFileAsync(
            inPng, outPng, settings, [&results, i](const Engine::CutoutProcessResult& res) {
                results[i] = res;
            }));
    }

    for (int i = 0; i < kCount; ++i) {
        if (handles[i].IsValid()) {
            handles[i].Wait();
        }
        EXPECT_TRUE(results[i].Success);
        EXPECT_GT(results[i].OutputWidth, 0u);
        EXPECT_GT(results[i].OutputHeight, 0u);
        EXPECT_TRUE(std::filesystem::exists(tempDir / ("out_" + std::to_string(i) + ".png"), ec));
    }

    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, CorruptDdsFallsBackToSourcePng) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_test_fallback";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path testPng = tempDir / "fallback_image.png";
    const std::filesystem::path testDds = tempDir / "fallback_image.dds";

    // 1. Create a valid PNG
    WriteTestPng(testPng, 48, 48, 120, 200, 80, 255);

    // 2. Create a corrupt/truncated DDS sibling with equal or newer mtime
    {
        std::ofstream ddsOut(testDds, std::ios::binary);
        // Write invalid/truncated header (<128 bytes)
        const char garbage[32] = { 'D', 'D', 'S', ' ' };
        ddsOut.write(garbage, sizeof(garbage));
    }
    std::filesystem::last_write_time(testDds, std::filesystem::last_write_time(testPng));

    // 3. Load texture asynchronously: ResolveTextureDiskPath will pick the DDS sibling,
    // which fails to parse, but the worker falls back to fallback_image.png!
    auto tex = Engine::ResourceManager::LoadTextureAsync(testPng.string());
    ASSERT_NE(tex, nullptr);

    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);

    // Should have successfully loaded the PNG dimensions
    EXPECT_TRUE(tex->IsLoaded());
    EXPECT_EQ(tex->GetWidth(), 48);
    EXPECT_EQ(tex->GetHeight(), 48);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, WorkerThreadTextureTeardownSafety) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    // Discard the returned placeholder immediately so caller holds no reference
    {
        auto placeholder = Engine::ResourceManager::LoadTextureAsync("non_existent_texture_path_12345.png");
        EXPECT_NE(placeholder, nullptr);
    }

    // Wait for the background worker to fail and clean up
    Engine::ResourceManager::WaitForPendingUploads();
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);

    // Process pending uploads to verify deferred garbage drains cleanly on the main thread
    EXPECT_EQ(Engine::ResourceManager::ProcessPendingUploads(), 0u);

    Engine::ResourceManager::ClearType<Engine::Texture>();
    Engine::JobSystem::Shutdown();
}

TEST(AsyncTextureLoadingTest, AccuratePendingUploadCountTracksQueue) {
    Engine::JobSystem::Shutdown();
    Engine::JobSystem::Init(4);

    const std::filesystem::path tempDir = std::filesystem::temp_directory_path() / "engine_async_tex_test_count";
    std::error_code ec;
    std::filesystem::create_directories(tempDir, ec);
    const std::filesystem::path testPng = tempDir / "count_test.png";
    WriteTestPng(testPng, 16, 16, 255, 0, 0, 255);

    auto tex = Engine::ResourceManager::LoadTextureAsync(testPng.string());
    ASSERT_NE(tex, nullptr);

    // While in flight or waiting for upload, pending upload count should be >= 1
    // (either in-flight decode or queued in s_PendingUploads)
    // Wait for worker decode to complete
    Engine::ResourceManager::WaitForPendingUploads();
    // After WaitForPendingUploads, uploads have been processed to OpenGL and pending count is 0
    EXPECT_EQ(Engine::ResourceManager::GetPendingUploadCount(), 0u);
    EXPECT_TRUE(tex->IsLoaded());

    Engine::ResourceManager::ClearType<Engine::Texture>();
    std::filesystem::remove_all(tempDir, ec);
    Engine::JobSystem::Shutdown();
}

} // namespace

