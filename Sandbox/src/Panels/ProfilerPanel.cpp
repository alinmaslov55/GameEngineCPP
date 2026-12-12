#include "Panels/ProfilerPanel.h"

#include <Engine/Core/Profiling/FrameProfiler.h>
#include <Engine/Renderer/Renderer2D.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Terrain/TerrainFireGrid.h>
#include <Engine/Utils/Logger.h>
#include <imgui.h>

#include <array>

namespace Sandbox {

void ProfilerPanel::OnImGuiRender(bool* pOpen, const std::shared_ptr<Engine::Scene>& activeScene) {
    if (pOpen && !*pOpen) {
        return;
    }

    auto& profiler = Engine::FrameProfiler::Get();
    const auto frameSummary = profiler.GetSummary(Engine::ProfileCategory::FrameTotal);

    ImGui::Begin("Profiler", pOpen);
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)",
                1000.0f / ImGui::GetIO().Framerate,
                ImGui::GetIO().Framerate);
    if (frameSummary.SampleCount > 0) {
        ImGui::Text("Windowed (%u frames): Avg %.2f ms | P50 %.2f | P95 %.2f | P99 %.2f | Max %.2f",
                    frameSummary.SampleCount,
                    frameSummary.AvgMs,
                    frameSummary.P50Ms,
                    frameSummary.P95Ms,
                    frameSummary.P99Ms,
                    frameSummary.MaxMs);

        std::array<float, Engine::FrameProfiler::kHistoryFrames> history{};
        const size_t n = profiler.CopyChronologicalHistory(
            Engine::ProfileCategory::FrameTotal, history.data(), history.size());
        if (n > 0) {
            ImGui::PlotLines("Frame Time (ms)", history.data(), static_cast<int>(n), 0, nullptr, 0.0f, 33.33f, ImVec2(0, 60));
        }
    }

    if (ImGui::Button("Reset History")) {
        profiler.Reset();
        m_LastCsvSaved = false;
        ENGINE_INFO("Profiler: Reset frame history");
    }
    ImGui::SameLine();
    if (ImGui::Button("Export CSV (perf_capture.csv)")) {
        m_LastCsvSaved = profiler.WriteCsv("perf_capture.csv");
        if (m_LastCsvSaved) {
            ENGINE_INFO("Profiler: Exported performance capture to 'perf_capture.csv'");
        } else {
            ENGINE_ERROR("Profiler: Failed to export performance capture to 'perf_capture.csv'");
        }
    }
    if (m_LastCsvSaved) {
        ImGui::SameLine();
        ImGui::TextUnformatted("Saved perf_capture.csv");
    }

    ImGui::Separator();
    ImGui::Text("CPU Subsystem Timings (ms):");
    if (ImGui::BeginTable("SubsystemTimings", 5, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Category");
        ImGui::TableSetupColumn("Last");
        ImGui::TableSetupColumn("Avg");
        ImGui::TableSetupColumn("P95");
        ImGui::TableSetupColumn("Max");
        ImGui::TableHeadersRow();
        for (size_t c = 0; c < Engine::FrameProfiler::kCategoryCount; ++c) {
            const auto cat = static_cast<Engine::ProfileCategory>(c);
            const auto sum = profiler.GetSummary(cat);
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(Engine::FrameProfiler::GetCategoryName(cat));
            ImGui::TableNextColumn(); ImGui::Text("%.3f", sum.LastMs);
            ImGui::TableNextColumn(); ImGui::Text("%.3f", sum.AvgMs);
            ImGui::TableNextColumn(); ImGui::Text("%.3f", sum.P95Ms);
            ImGui::TableNextColumn(); ImGui::Text("%.3f", sum.MaxMs);
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    const auto stats = Engine::Renderer2D::GetStats();
    ImGui::Text("Renderer2D Stats:");
    ImGui::Text("  Draw Calls: %u | Quads: %u | Vertices: %u | Indices: %u",
                stats.DrawCalls, stats.QuadCount, stats.GetTotalVertexCount(), stats.GetTotalIndexCount());

    if (activeScene) {
        ImGui::Separator();
        ImGui::Text("Scene Telemetry:");
        ImGui::Text("  Entities: %zu (FixedUpdate: %zu, UpdateScripts: %zu, LateScripts: %zu)",
                    activeScene->GetGameObjects().size(),
                    activeScene->GetFixedUpdateEntities().size(),
                    activeScene->GetUpdatePhaseCount(),
                    activeScene->GetLateUpdatePhaseCount());
        ImGui::Text("  PointLights: %zu | Active Fire Cells: %zu",
                    activeScene->GetPointLightEntities().size(),
                    activeScene->GetFiniteFireGrid() ? activeScene->GetFiniteFireGrid()->GetActiveFireCount() : 0u);
    }

    ImGui::End();
}

} // namespace Sandbox

