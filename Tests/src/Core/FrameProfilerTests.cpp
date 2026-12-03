#include <gtest/gtest.h>

#include "Engine/Core/Profiling/FrameProfiler.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

TEST(FrameProfilerTest, RingBufferWrapAndPercentileMath) {
    auto& prof = Engine::FrameProfiler::Get();
    prof.Reset();

    // Push 300 frames (> kHistoryFrames = 240); window should retain last 240 (60..299 -> values 1..240)
    for (int i = 0; i < 300; ++i) {
        prof.BeginFrame();
        const float val = (i < 60) ? 999.0f : static_cast<float>(i - 59); // 1.0f .. 240.0f
        prof.RecordMs(Engine::ProfileCategory::SceneUpdate, val);
        prof.EndFrame();
    }

    EXPECT_EQ(prof.GetRecordedFrameCount(), 300ULL);
    const auto sum = prof.GetSummary(Engine::ProfileCategory::SceneUpdate);
    EXPECT_EQ(sum.SampleCount, 240u);
    EXPECT_FLOAT_EQ(sum.LastMs, 240.0f);
    EXPECT_FLOAT_EQ(sum.MaxMs, 240.0f);
    EXPECT_NEAR(sum.AvgMs, 120.5f, 0.01f);
    EXPECT_NEAR(sum.P50Ms, 120.0f, 1.5f);
    EXPECT_NEAR(sum.P95Ms, 228.0f, 1.5f);
    EXPECT_NEAR(sum.P99Ms, 237.0f, 1.5f);

    std::array<float, 10> tail{};
    const size_t copied = prof.CopyChronologicalHistory(
        Engine::ProfileCategory::SceneUpdate, tail.data(), tail.size());
    ASSERT_EQ(copied, 10u);
    EXPECT_FLOAT_EQ(tail[0], 231.0f);
    EXPECT_FLOAT_EQ(tail[9], 240.0f);

    const std::string csvPath = "test_frame_profiler_out.csv";
    EXPECT_TRUE(prof.WriteCsv(csvPath));
    {
        std::ifstream in(csvPath);
        ASSERT_TRUE(in.is_open());
        std::string header;
        std::getline(in, header);
        EXPECT_NE(header.find("FrameTotal_ms"), std::string::npos);
        EXPECT_NE(header.find("SceneUpdate_ms"), std::string::npos);
    }
    std::error_code ec;
    std::filesystem::remove(csvPath, ec);
    prof.Reset();
}

} // namespace
