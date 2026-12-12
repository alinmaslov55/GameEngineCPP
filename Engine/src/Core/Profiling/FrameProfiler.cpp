#include "Engine/Core/Profiling/FrameProfiler.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>

namespace Engine {

FrameProfiler& FrameProfiler::Get() noexcept {
    static FrameProfiler s_Instance;
    return s_Instance;
}

const char* FrameProfiler::GetCategoryName(ProfileCategory cat) noexcept {
    switch (cat) {
        case ProfileCategory::FrameTotal:      return "FrameTotal";
        case ProfileCategory::SceneUpdate:     return "SceneUpdate";
        case ProfileCategory::PhysicsStep:     return "PhysicsStep";
        case ProfileCategory::TerrainFireGrid: return "TerrainFireGrid";
        case ProfileCategory::RendererSubmit:  return "RendererSubmit";
        case ProfileCategory::EditorUI:        return "EditorUI";
        case ProfileCategory::SwapBuffers:     return "SwapBuffers";
        default:                               return "Unknown";
    }
}

void FrameProfiler::BeginFrame() noexcept {
    m_CurrentFrameMs.fill(0.0f);
    m_FrameStartTime = std::chrono::steady_clock::now();
    m_FrameActive = true;
}

void FrameProfiler::RecordMs(ProfileCategory cat, float ms) noexcept {
    const size_t idx = static_cast<size_t>(cat);
    if (idx < kCategoryCount && std::isfinite(ms) && ms >= 0.0f) {
        m_CurrentFrameMs[idx] += ms;
    } else {
        ENGINE_CORE_WARN("FrameProfiler::RecordMs ignored invalid sample (cat={}, ms={})",
                         static_cast<int>(cat), ms);
    }
}

void FrameProfiler::EndFrame() noexcept {
    if (m_FrameActive) {
        const auto end = std::chrono::steady_clock::now();
        m_CurrentFrameMs[static_cast<size_t>(ProfileCategory::FrameTotal)] =
            std::chrono::duration<float, std::milli>(end - m_FrameStartTime).count();
        m_FrameActive = false;
    }

    for (size_t c = 0; c < kCategoryCount; ++c) {
        m_HistoryMs[c][m_WriteIndex] = m_CurrentFrameMs[c];
    }
    m_WriteIndex = (m_WriteIndex + 1u) % kHistoryFrames;
    ++m_RecordedFrames;
}

void FrameProfiler::Reset() noexcept {
    ENGINE_CORE_TRACE_FUNC();
#ifndef NDEBUG
    const uint64_t prevRecorded = m_RecordedFrames;
#endif
    m_CurrentFrameMs.fill(0.0f);
    for (auto& ring : m_HistoryMs) {
        ring.fill(0.0f);
    }
    m_WriteIndex = 0;
    m_RecordedFrames = 0;
    m_FrameActive = false;
    ENGINE_CORE_DEBUG("FrameProfiler: Reset history ({} frames cleared)", prevRecorded);
}

void FrameProfiler::SetCounters(const ProfileCounters& counters) noexcept {
    m_Counters = counters;
}

const ProfileCounters& FrameProfiler::GetCounters() const noexcept {
    return m_Counters;
}

uint64_t FrameProfiler::GetRecordedFrameCount() const noexcept {
    return m_RecordedFrames;
}

ProfileSummary FrameProfiler::GetSummary(ProfileCategory cat) const noexcept {
    ProfileSummary summary{};
    const size_t cIdx = static_cast<size_t>(cat);
    if (cIdx >= kCategoryCount || m_RecordedFrames == 0) {
        return summary;
    }

    const size_t count = static_cast<size_t>(std::min<uint64_t>(m_RecordedFrames, kHistoryFrames));
    std::array<float, kHistoryFrames> sorted{};
    double sum = 0.0;
    float maxVal = 0.0f;

    const size_t start = (m_RecordedFrames <= kHistoryFrames) ? 0u : m_WriteIndex;
    for (size_t i = 0; i < count; ++i) {
        const size_t ringIdx = (start + i) % kHistoryFrames;
        const float val = m_HistoryMs[cIdx][ringIdx];
        sorted[i] = val;
        sum += static_cast<double>(val);
        maxVal = std::max(maxVal, val);
    }

    const size_t lastIdx = (m_WriteIndex + kHistoryFrames - 1u) % kHistoryFrames;
    summary.LastMs = m_HistoryMs[cIdx][lastIdx];
    summary.MaxMs = maxVal;
    summary.AvgMs = static_cast<float>(sum / static_cast<double>(count));
    summary.SampleCount = static_cast<uint32_t>(count);

    std::sort(sorted.begin(), sorted.begin() + count);
    auto percentile = [&](float q) noexcept -> float {
        const size_t pos = static_cast<size_t>(q * static_cast<float>(count - 1u));
        return sorted[std::min(pos, count - 1u)];
    };
    summary.P50Ms = percentile(0.50f);
    summary.P95Ms = percentile(0.95f);
    summary.P99Ms = percentile(0.99f);
    return summary;
}

size_t FrameProfiler::CopyChronologicalHistory(ProfileCategory cat, float* outDst, size_t maxCount) const noexcept {
    const size_t cIdx = static_cast<size_t>(cat);
    if (cIdx >= kCategoryCount) {
        ENGINE_CORE_WARN("FrameProfiler::CopyChronologicalHistory: Invalid category {}", static_cast<int>(cat));
        return 0;
    }
    if (!outDst || maxCount == 0 || m_RecordedFrames == 0) {
        return 0;
    }
    const size_t available = static_cast<size_t>(std::min<uint64_t>(m_RecordedFrames, kHistoryFrames));
    const size_t toCopy = std::min(available, maxCount);
    const size_t start = (m_RecordedFrames <= kHistoryFrames)
        ? (available - toCopy)
        : ((m_WriteIndex + kHistoryFrames - toCopy) % kHistoryFrames);

    for (size_t i = 0; i < toCopy; ++i) {
        outDst[i] = m_HistoryMs[cIdx][(start + i) % kHistoryFrames];
    }
    return toCopy;
}

bool FrameProfiler::WriteCsv(const std::string& filePath) const {
    ENGINE_CORE_TRACE_FUNC();
    if (filePath.empty()) {
        ENGINE_CORE_ERROR("FrameProfiler::WriteCsv: Empty file path");
        return false;
    }
    std::ofstream out(filePath, std::ios::trunc);
    if (!out.is_open()) {
        ENGINE_CORE_ERROR("FrameProfiler::WriteCsv: Failed to open '{}' for writing", filePath);
        return false;
    }

    out << "FrameIndex";
    for (size_t c = 0; c < kCategoryCount; ++c) {
        out << ',' << GetCategoryName(static_cast<ProfileCategory>(c)) << "_ms";
    }
    out << '\n';

    const size_t count = static_cast<size_t>(std::min<uint64_t>(m_RecordedFrames, kHistoryFrames));
    const size_t start = (m_RecordedFrames <= kHistoryFrames) ? 0u : m_WriteIndex;
    const uint64_t baseFrame = (m_RecordedFrames <= kHistoryFrames) ? 0ULL : (m_RecordedFrames - count);

    out << std::fixed << std::setprecision(4);
    for (size_t i = 0; i < count; ++i) {
        const size_t ringIdx = (start + i) % kHistoryFrames;
        out << (baseFrame + i);
        for (size_t c = 0; c < kCategoryCount; ++c) {
            out << ',' << m_HistoryMs[c][ringIdx];
        }
        out << '\n';
    }
    if (!out.good()) {
        ENGINE_CORE_ERROR("FrameProfiler::WriteCsv: Stream write error on '{}'", filePath);
        return false;
    }
    ENGINE_CORE_INFO("FrameProfiler: Wrote {} frame rows to '{}'", count, filePath);
    return true;
}

} // namespace Engine
