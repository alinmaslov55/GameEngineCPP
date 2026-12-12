#include "Engine/Terrain/TerrainFireGrid.h"
#include "Engine/Utils/Logger.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cmath>

namespace Engine {

size_t FireCellCoordHash::operator()(const FireCellCoord& c) const noexcept {
    uint64_t packed = (static_cast<uint64_t>(static_cast<uint32_t>(c.x)) << 32) |
                       static_cast<uint64_t>(static_cast<uint32_t>(c.z));
    packed ^= packed >> 33;
    packed *= 0xff51afd7ed558ccdULL;
    packed ^= packed >> 33;
    return static_cast<size_t>(packed);
}

TerrainFireGrid::~TerrainFireGrid() {
    Clear();
}

void TerrainFireGrid::ConfigureCallbacks(FlammabilityQuery flammabilityQuery,
                                        PaintScorchedCallback paintScorched,
                                        SpawnVisualCallback spawnVisual,
                                        ReleaseVisualCallback releaseVisual) {
    ENGINE_CORE_TRACE_FUNC();
    m_FlammabilityQuery = std::move(flammabilityQuery);
    m_PaintScorched = std::move(paintScorched);
    m_SpawnVisual = std::move(spawnVisual);
    m_ReleaseVisual = std::move(releaseVisual);
    ENGINE_CORE_DEBUG("TerrainFireGrid: Configured callbacks (flam={}, scorch={}, spawn={}, release={})",
                      static_cast<bool>(m_FlammabilityQuery),
                      static_cast<bool>(m_PaintScorched),
                      static_cast<bool>(m_SpawnVisual),
                      static_cast<bool>(m_ReleaseVisual));
}

void TerrainFireGrid::IgniteAtXZ(const glm::vec2& centerXZ, float radius) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(centerXZ.x) || !std::isfinite(centerXZ.y) || !std::isfinite(radius) || radius <= 0.0f) {
        ENGINE_CORE_WARN("TerrainFireGrid::IgniteAtXZ ignored invalid args ({:.2f}, {:.2f}) r={:.2f}",
                         centerXZ.x, centerXZ.y, radius);
        return;
    }
    const float safeRadius = std::max(radius, 0.05f);
    const float radSq = safeRadius * safeRadius;

    const int32_t minX = static_cast<int32_t>(std::floor((centerXZ.x - safeRadius) / CellSize));
    const int32_t maxX = static_cast<int32_t>(std::floor((centerXZ.x + safeRadius) / CellSize));
    const int32_t minZ = static_cast<int32_t>(std::floor((centerXZ.y - safeRadius) / CellSize));
    const int32_t maxZ = static_cast<int32_t>(std::floor((centerXZ.y + safeRadius) / CellSize));

    uint32_t ignitedCount = 0;
    for (int32_t cz = minZ; cz <= maxZ; ++cz) {
        for (int32_t cx = minX; cx <= maxX; ++cx) {
            const FireCellCoord coord{ cx, cz };
            if (m_ActiveCells.contains(coord)) {
                continue;
            }

            const glm::vec2 cellMin{ static_cast<float>(cx) * CellSize, static_cast<float>(cz) * CellSize };
            const glm::vec2 cellMax{ cellMin.x + CellSize, cellMin.y + CellSize };
            const glm::vec2 closestPoint = glm::clamp(centerXZ, cellMin, cellMax);
            const glm::vec2 delta = closestPoint - centerXZ;
            if (glm::dot(delta, delta) > radSq) {
                continue;
            }

            const glm::vec2 center = CoordToWorldCenter(coord);

            const float flammability = m_FlammabilityQuery ? m_FlammabilityQuery(center.x, center.y) : 0.0f;
            if (flammability >= MinFlammability) {
                ActiveFireCell cell{};
                cell.Coord = coord;
                cell.BurnTime = 0.0f;
                cell.SpreadTimer = 0.0f;
                cell.HasSpread = false;
                m_ActiveCells.emplace(coord, cell);
                AcquireSuperCellVisual(coord);
                ++ignitedCount;
            }
        }
    }

    if (ignitedCount > 0) {
        ENGINE_CORE_DEBUG("TerrainFireGrid::IgniteAtXZ: Ignited {} cell(s) around ({:.2f}, {:.2f}) r={:.2f} (active total: {})",
                          ignitedCount, centerXZ.x, centerXZ.y, safeRadius, m_ActiveCells.size());
    } else {
        ENGINE_CORE_TRACE("TerrainFireGrid::IgniteAtXZ: No flammable cells ignited at ({:.2f}, {:.2f}) r={:.2f}",
                          centerXZ.x, centerXZ.y, safeRadius);
    }
}

void TerrainFireGrid::AcquireSuperCellVisual(FireCellCoord simCoord) {
    if (!m_SpawnVisual) return;
    const FireCellCoord superCoord = SimToSuperCoord(simCoord);
    auto& entry = m_SuperCellVisuals[superCoord];
    ++entry.RefCount;
    if (entry.RefCount == 1u) {
        entry.EntityUUID = m_SpawnVisual(SuperCoordToWorldCenter(superCoord));
        if (entry.EntityUUID == 0) {
            ENGINE_CORE_WARN("TerrainFireGrid: SpawnVisual returned UUID 0 for super-cell ({}, {})",
                             superCoord.x, superCoord.z);
        } else {
            ENGINE_CORE_TRACE("TerrainFireGrid: Acquired visual UUID {} for super-cell ({}, {})",
                              entry.EntityUUID, superCoord.x, superCoord.z);
        }
    }
}

void TerrainFireGrid::ReleaseSuperCellVisual(FireCellCoord simCoord) {
    const FireCellCoord superCoord = SimToSuperCoord(simCoord);
    auto it = m_SuperCellVisuals.find(superCoord);
    if (it == m_SuperCellVisuals.end()) return;
    if (it->second.RefCount > 1u) {
        --it->second.RefCount;
        return;
    }
    if (m_ReleaseVisual && it->second.EntityUUID != 0) {
        ENGINE_CORE_TRACE("TerrainFireGrid: Releasing visual UUID {} for super-cell ({}, {})",
                          it->second.EntityUUID, superCoord.x, superCoord.z);
        m_ReleaseVisual(it->second.EntityUUID);
    }
    m_SuperCellVisuals.erase(it);
}

void TerrainFireGrid::NotifyFlammableAreaXZ(const glm::vec2& centerXZ, float radius) {
    if (m_ActiveCells.empty() || !std::isfinite(centerXZ.x) || !std::isfinite(centerXZ.y) ||
        !std::isfinite(radius) || radius < 0.0f) {
        return;
    }
    const float checkRadius = radius + CellSize * 1.5f;
    const float radSq = checkRadius * checkRadius;
    const int32_t minX = static_cast<int32_t>(std::floor((centerXZ.x - checkRadius) / CellSize));
    const int32_t maxX = static_cast<int32_t>(std::floor((centerXZ.x + checkRadius) / CellSize));
    const int32_t minZ = static_cast<int32_t>(std::floor((centerXZ.y - checkRadius) / CellSize));
    const int32_t maxZ = static_cast<int32_t>(std::floor((centerXZ.y + checkRadius) / CellSize));
    const uint64_t rectArea = static_cast<uint64_t>(maxX - minX + 1) * static_cast<uint64_t>(maxZ - minZ + 1);

    auto resetIfNear = [&](const FireCellCoord& coord, ActiveFireCell& cell) {
        if (!cell.HasSpread) return;
        const glm::vec2 center = CoordToWorldCenter(coord);
        const glm::vec2 delta = center - centerXZ;
        if (glm::dot(delta, delta) <= radSq) {
            cell.HasSpread = false;
            cell.SpreadTimer = 0.0f;
        }
    };

    if (rectArea < m_ActiveCells.size()) {
        for (int32_t cz = minZ; cz <= maxZ; ++cz) {
            for (int32_t cx = minX; cx <= maxX; ++cx) {
                const FireCellCoord coord{ cx, cz };
                if (auto it = m_ActiveCells.find(coord); it != m_ActiveCells.end()) {
                    resetIfNear(coord, it->second);
                }
            }
        }
    } else {
        for (auto& [coord, cell] : m_ActiveCells) {
            resetIfNear(coord, cell);
        }
    }
}

void TerrainFireGrid::ExtinguishAtXZ(const glm::vec2& centerXZ, float radius) {
    if (!std::isfinite(centerXZ.x) || !std::isfinite(centerXZ.y) || !std::isfinite(radius) || radius <= 0.0f) {
        ENGINE_CORE_WARN("TerrainFireGrid::ExtinguishAtXZ ignored invalid args ({:.2f}, {:.2f}) r={:.2f}",
                         centerXZ.x, centerXZ.y, radius);
        return;
    }
    if (m_ActiveCells.empty()) {
        return;
    }
    ENGINE_CORE_TRACE_FUNC();
    const float safeRadius = std::max(radius, 0.05f);
    const float radSq = safeRadius * safeRadius;

    auto isWithinCircle = [&](const FireCellCoord& coord) noexcept -> bool {
        const glm::vec2 cellMin{ static_cast<float>(coord.x) * CellSize, static_cast<float>(coord.z) * CellSize };
        const glm::vec2 cellMax{ cellMin.x + CellSize, cellMin.y + CellSize };
        const glm::vec2 closestPoint = glm::clamp(centerXZ, cellMin, cellMax);
        const glm::vec2 delta = closestPoint - centerXZ;
        return glm::dot(delta, delta) <= radSq;
    };

    const int32_t minX = static_cast<int32_t>(std::floor((centerXZ.x - safeRadius) / CellSize));
    const int32_t maxX = static_cast<int32_t>(std::floor((centerXZ.x + safeRadius) / CellSize));
    const int32_t minZ = static_cast<int32_t>(std::floor((centerXZ.y - safeRadius) / CellSize));
    const int32_t maxZ = static_cast<int32_t>(std::floor((centerXZ.y + safeRadius) / CellSize));
    const uint64_t rectArea = static_cast<uint64_t>(maxX - minX + 1) * static_cast<uint64_t>(maxZ - minZ + 1);

    size_t removedCount = 0;
    if (rectArea < m_ActiveCells.size()) {
        for (int32_t cz = minZ; cz <= maxZ; ++cz) {
            for (int32_t cx = minX; cx <= maxX; ++cx) {
                const FireCellCoord coord{ cx, cz };
                if (!isWithinCircle(coord)) continue;
                auto it = m_ActiveCells.find(coord);
                if (it != m_ActiveCells.end()) {
                    ReleaseSuperCellVisual(coord);
                    m_ActiveCells.erase(it);
                    ++removedCount;
                }
            }
        }
    } else {
        for (auto it = m_ActiveCells.begin(); it != m_ActiveCells.end(); ) {
            if (isWithinCircle(it->first)) {
                ReleaseSuperCellVisual(it->first);
                it = m_ActiveCells.erase(it);
                ++removedCount;
            } else {
                ++it;
            }
        }
    }

    if (removedCount > 0) {
        ENGINE_CORE_DEBUG("TerrainFireGrid::ExtinguishAtXZ: Extinguished {} cell(s) around ({:.2f}, {:.2f}) r={:.2f} (remaining: {})",
                          removedCount, centerXZ.x, centerXZ.y, safeRadius, m_ActiveCells.size());
    }
}

void TerrainFireGrid::ExtinguishInBoundsXZ(const glm::vec2& minXZ, const glm::vec2& maxXZ) {
    if (!std::isfinite(minXZ.x) || !std::isfinite(minXZ.y) ||
        !std::isfinite(maxXZ.x) || !std::isfinite(maxXZ.y)) {
        ENGINE_CORE_WARN("TerrainFireGrid::ExtinguishInBoundsXZ ignored non-finite bounds");
        return;
    }
    if (m_ActiveCells.empty()) {
        return;
    }
    ENGINE_CORE_TRACE_FUNC();

    const float minX = std::min(minXZ.x, maxXZ.x);
    const float maxX = std::max(minXZ.x, maxXZ.x);
    const float minZ = std::min(minXZ.y, maxXZ.y);
    const float maxZ = std::max(minXZ.y, maxXZ.y);

    const int32_t minCx = static_cast<int32_t>(std::floor(minX / CellSize));
    const int32_t maxCx = static_cast<int32_t>(std::floor(maxX / CellSize));
    const int32_t minCz = static_cast<int32_t>(std::floor(minZ / CellSize));
    const int32_t maxCz = static_cast<int32_t>(std::floor(maxZ / CellSize));
    const uint64_t rectArea = static_cast<uint64_t>(maxCx - minCx + 1) * static_cast<uint64_t>(maxCz - minCz + 1);

    size_t removedCount = 0;
    if (rectArea < m_ActiveCells.size()) {
        for (int32_t cz = minCz; cz <= maxCz; ++cz) {
            for (int32_t cx = minCx; cx <= maxCx; ++cx) {
                const FireCellCoord coord{ cx, cz };
                const glm::vec2 center = CoordToWorldCenter(coord);
                if (center.x < minX || center.x >= maxX || center.y < minZ || center.y >= maxZ) {
                    continue;
                }
                auto it = m_ActiveCells.find(coord);
                if (it != m_ActiveCells.end()) {
                    ReleaseSuperCellVisual(coord);
                    m_ActiveCells.erase(it);
                    ++removedCount;
                }
            }
        }
    } else {
        for (auto it = m_ActiveCells.begin(); it != m_ActiveCells.end(); ) {
            const glm::vec2 center = CoordToWorldCenter(it->first);
            if (center.x >= minX && center.x < maxX && center.y >= minZ && center.y < maxZ) {
                ReleaseSuperCellVisual(it->first);
                it = m_ActiveCells.erase(it);
                ++removedCount;
            } else {
                ++it;
            }
        }
    }

    if (removedCount > 0) {
        ENGINE_CORE_DEBUG("TerrainFireGrid::ExtinguishInBoundsXZ: Extinguished {} cell(s) in bounds [{:.2f}, {:.2f}] - [{:.2f}, {:.2f}] (remaining: {})",
                          removedCount, minX, minZ, maxX, maxZ, m_ActiveCells.size());
    }
}

void TerrainFireGrid::Clear() {
    ENGINE_CORE_TRACE_FUNC();
    if (!m_ActiveCells.empty()) {
        ENGINE_CORE_DEBUG("TerrainFireGrid::Clear: Clearing {} active fire cell(s)", m_ActiveCells.size());
    }
    if (m_ReleaseVisual) {
        for (const auto& [superCoord, visual] : m_SuperCellVisuals) {
            (void)superCoord;
            if (visual.EntityUUID != 0) {
                m_ReleaseVisual(visual.EntityUUID);
            }
        }
    }
    m_SuperCellVisuals.clear();
    m_ActiveCells.clear();
    m_ScorchedCooldowns.clear();
    m_TickAccumulator = 0.0f;
}

bool TerrainFireGrid::IsBurningAtXZ(float worldX, float worldZ) const noexcept {
    if (m_ActiveCells.empty() || !std::isfinite(worldX) || !std::isfinite(worldZ)) {
        return false;
    }
    return m_ActiveCells.contains(WorldToCoord(worldX, worldZ));
}

size_t TerrainFireGrid::GetActiveFireCount() const noexcept {
    return m_ActiveCells.size();
}

size_t TerrainFireGrid::GetActiveVisualClusterCount() const noexcept {
    return m_SuperCellVisuals.size();
}

const std::unordered_map<FireCellCoord, ActiveFireCell, FireCellCoordHash>& TerrainFireGrid::GetActiveCells() const noexcept {
    return m_ActiveCells;
}

FireCellCoord TerrainFireGrid::WorldToCoord(float x, float z) noexcept {
    return {
        static_cast<int32_t>(std::floor(x / CellSize)),
        static_cast<int32_t>(std::floor(z / CellSize))
    };
}

glm::vec2 TerrainFireGrid::CoordToWorldCenter(FireCellCoord coord) noexcept {
    return {
        (static_cast<float>(coord.x) + 0.5f) * CellSize,
        (static_cast<float>(coord.z) + 0.5f) * CellSize
    };
}

FireCellCoord TerrainFireGrid::SimToSuperCoord(FireCellCoord coord) noexcept {
    auto floorDiv = [](int32_t v) noexcept -> int32_t {
        return (v >= 0) ? (v / VisualClusterCells) : ((v - (VisualClusterCells - 1)) / VisualClusterCells);
    };
    return { floorDiv(coord.x), floorDiv(coord.z) };
}

glm::vec2 TerrainFireGrid::SuperCoordToWorldCenter(FireCellCoord superCoord) noexcept {
    return {
        (static_cast<float>(superCoord.x) + 0.5f) * VisualSuperCellSize,
        (static_cast<float>(superCoord.z) + 0.5f) * VisualSuperCellSize
    };
}

void TerrainFireGrid::Update(float dt) {
    if (!std::isfinite(dt) || dt <= 0.0f || m_ActiveCells.empty()) {
        if (!std::isfinite(m_TickAccumulator)) {
            m_TickAccumulator = 0.0f;
        }
        return;
    }

    if (!std::isfinite(m_TickAccumulator)) {
        m_TickAccumulator = 0.0f;
    }

    m_TickAccumulator += dt;
    uint32_t ticksExecuted = 0;
    while (m_TickAccumulator >= TickInterval && ticksExecuted < MaxTicksPerFrame) {
        m_TickAccumulator -= TickInterval;
        SimulateTick(TickInterval);
        ++ticksExecuted;
        if (m_ActiveCells.empty()) {
            m_ScorchedCooldowns.clear();
            m_TickAccumulator = 0.0f;
            break;
        }
    }

    if (ticksExecuted >= MaxTicksPerFrame && m_TickAccumulator >= TickInterval) {
        ENGINE_CORE_WARN("TerrainFireGrid::Update: Hit MaxTicksPerFrame ({}); dropping excess accumulator",
                         MaxTicksPerFrame);
        m_TickAccumulator = 0.0f;
    }
}

void TerrainFireGrid::SimulateTick(float tickDt) {
    if (m_ActiveCells.empty()) {
        return;
    }

    static constexpr std::pair<int32_t, int32_t> kNeighbors[8] = {
        { -1, -1 }, {  0, -1 }, {  1, -1 },
        { -1,  0 },             {  1,  0 },
        { -1,  1 }, {  0,  1 }, {  1,  1 }
    };

    m_PendingIgnitionsScratch.clear();
    m_PendingDecaysScratch.clear();
    auto& pendingIgnitions = m_PendingIgnitionsScratch;
    auto& pendingDecays = m_PendingDecaysScratch;
    pendingIgnitions.reserve(m_ActiveCells.size() * 4);
    pendingDecays.reserve(m_ActiveCells.size());

    for (auto cdIt = m_ScorchedCooldowns.begin(); cdIt != m_ScorchedCooldowns.end();) {
        cdIt->second -= tickDt;
        if (cdIt->second <= 0.0f) {
            cdIt = m_ScorchedCooldowns.erase(cdIt);
        } else {
            ++cdIt;
        }
    }

    for (auto& [coord, cell] : m_ActiveCells) {
        cell.BurnTime += tickDt;

        if (!cell.HasSpread) {
            cell.SpreadTimer += tickDt;
            if (cell.SpreadTimer >= SpreadDelay) {
                cell.SpreadTimer -= SpreadDelay;
                cell.HasSpread = true;
                for (const auto& [dx, dz] : kNeighbors) {
                    const FireCellCoord nCoord{ coord.x + dx, coord.z + dz };
                    if (m_ActiveCells.contains(nCoord) || m_ScorchedCooldowns.contains(nCoord)) {
                        continue;
                    }
                    const glm::vec2 nCenter = CoordToWorldCenter(nCoord);
                    const float flam = m_FlammabilityQuery ? m_FlammabilityQuery(nCenter.x, nCenter.y) : 0.0f;
                    if (flam >= MinFlammability) {
                        pendingIgnitions.push_back(nCoord);
                    }
                }
            }
        }

        if (cell.BurnTime >= MaxBurnDuration) {
            pendingDecays.push_back(coord);
        }
    }

    // Process new ignitions (deduplicating)
    std::sort(pendingIgnitions.begin(), pendingIgnitions.end(), [](const FireCellCoord& a, const FireCellCoord& b) {
        if (a.x != b.x) return a.x < b.x;
        return a.z < b.z;
    });
    pendingIgnitions.erase(std::unique(pendingIgnitions.begin(), pendingIgnitions.end()), pendingIgnitions.end());

    for (const auto& coord : pendingIgnitions) {
        if (!m_ActiveCells.contains(coord)) {
            ActiveFireCell newCell{};
            newCell.Coord = coord;
            newCell.BurnTime = 0.0f;
            newCell.SpreadTimer = 0.0f;
            newCell.HasSpread = false;
            m_ActiveCells.emplace(coord, newCell);
            AcquireSuperCellVisual(coord);
        }
    }

    // Process decays: paint Scorched Ash (Layer 5) and release visual entities
    for (const auto& coord : pendingDecays) {
        auto it = m_ActiveCells.find(coord);
        if (it != m_ActiveCells.end()) {
            const glm::vec2 center = CoordToWorldCenter(coord);
            if (m_PaintScorched) {
                m_PaintScorched(center, CellSize * 1.1f, 0.85f);
            }
            ReleaseSuperCellVisual(coord);
            m_ScorchedCooldowns[coord] = MaxBurnDuration * 1.5f;
            m_ActiveCells.erase(it);
        }
    }

    if (!pendingIgnitions.empty() || !pendingDecays.empty()) {
        ENGINE_CORE_DEBUG("TerrainFireGrid::SimulateTick: +{} spread, -{} scorched (active total: {})",
                          pendingIgnitions.size(), pendingDecays.size(), m_ActiveCells.size());
    }
}

} // namespace Engine
