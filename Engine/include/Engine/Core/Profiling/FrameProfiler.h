#ifndef CORE_FRAMEPROFILER_H
#define CORE_FRAMEPROFILER_H

#include <array>
#include <chrono>
#include <cstdint>
#include <string>

namespace Engine {

enum class ProfileCategory : uint8_t {
    FrameTotal = 0,
    SceneUpdate,
    PhysicsStep,
    TerrainFireGrid,
    RendererSubmit,
    EditorUI,
    SwapBuffers,
    Count
};

struct ProfileSummary {
    float AvgMs = 0.0f;
    float P50Ms = 0.0f;
    float P95Ms = 0.0f;
    float P99Ms = 0.0f;
    float MaxMs = 0.0f;
    float LastMs = 0.0f;
    uint32_t SampleCount = 0;
};

struct ProfileCounters {
    uint32_t TotalEntities = 0;
    uint32_t UpdateComponents = 0;
    uint32_t LateUpdateComponents = 0;
    uint32_t FixedUpdateEntities = 0;
    uint32_t FireCells = 0;
    uint32_t FireVisualClusters = 0;
    uint32_t DrawCalls = 0;
    uint32_t Quads = 0;
};

/// @brief Fixed-capacity main-thread frame & subsystem profiler with zero per-frame allocations.
class FrameProfiler {
public:
    static constexpr size_t kCategoryCount = static_cast<size_t>(ProfileCategory::Count);
    static constexpr size_t kHistoryFrames = 240;

    static FrameProfiler& Get() noexcept;
    [[nodiscard]] static const char* GetCategoryName(ProfileCategory cat) noexcept;

    void BeginFrame() noexcept;
    void RecordMs(ProfileCategory cat, float ms) noexcept;
    void EndFrame() noexcept;
    void Reset() noexcept;

    void SetCounters(const ProfileCounters& counters) noexcept;
    [[nodiscard]] const ProfileCounters& GetCounters() const noexcept;

    [[nodiscard]] ProfileSummary GetSummary(ProfileCategory cat) const noexcept;
    [[nodiscard]] size_t CopyChronologicalHistory(ProfileCategory cat, float* outDst, size_t maxCount) const noexcept;
    [[nodiscard]] uint64_t GetRecordedFrameCount() const noexcept;

    bool WriteCsv(const std::string& filePath) const;

private:
    FrameProfiler() = default;

    std::array<float, kCategoryCount> m_CurrentFrameMs{};
    std::array<std::array<float, kHistoryFrames>, kCategoryCount> m_HistoryMs{};
    ProfileCounters m_Counters{};
    size_t m_WriteIndex = 0;
    uint64_t m_RecordedFrames = 0;
    std::chrono::steady_clock::time_point m_FrameStartTime{};
    bool m_FrameActive = false;
};

} // namespace Engine

#endif // CORE_FRAMEPROFILER_H
