#include "Engine/Particles/DecalManager.h"
#include "Engine/Renderer/Renderer2D.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <utility>

namespace Engine {

DecalManager::DecalManager(uint32_t maxDecals)
    : m_Capacity(maxDecals) {
    ENGINE_CORE_TRACE_FUNC();
    m_Decals.resize(m_Capacity);
    if (m_Capacity == 0u) {
        ENGINE_CORE_WARN("DecalManager created with ring capacity 0; all spawned decals will be dropped");
    } else {
        ENGINE_CORE_DEBUG("DecalManager created with ring capacity of {} ground decals", m_Capacity);
    }
}

void DecalManager::SpawnDecal(const GroundDecal& decal) {
    if (m_Capacity == 0u) {
        ENGINE_CORE_WARN("DecalManager::SpawnDecal ignored: ring capacity is 0");
        return;
    }
    if (!std::isfinite(decal.Position.x) || !std::isfinite(decal.Position.y) || !std::isfinite(decal.Position.z) ||
        !std::isfinite(decal.SizeXZ.x) || !std::isfinite(decal.SizeXZ.y)) {
        ENGINE_CORE_WARN("DecalManager::SpawnDecal ignored: non-finite position ({}, {}, {}) or size ({}, {})",
                         decal.Position.x, decal.Position.y, decal.Position.z, decal.SizeXZ.x, decal.SizeXZ.y);
        return;
    }

    GroundDecal entry = decal;
    if (!std::isfinite(entry.RotationYRadians)) {
        ENGINE_CORE_WARN("DecalManager::SpawnDecal: Non-finite RotationYRadians sanitized to 0");
        entry.RotationYRadians = 0.0f;
    }
    if (!std::isfinite(entry.MaxLifetime)) {
        ENGINE_CORE_WARN("DecalManager::SpawnDecal: Non-finite MaxLifetime sanitized to 0");
        entry.MaxLifetime = 0.0f;
    }
    if (!std::isfinite(entry.FadeOutDuration)) {
        ENGINE_CORE_WARN("DecalManager::SpawnDecal: Non-finite FadeOutDuration sanitized to 0");
        entry.FadeOutDuration = 0.0f;
    }
    entry.BoundingRadius = 0.5f * std::sqrt(entry.SizeXZ.x * entry.SizeXZ.x +
                                            entry.SizeXZ.y * entry.SizeXZ.y);
    entry.Position.y += kBaseLiftY + static_cast<float>(m_SpawnSequence & 0xFFu) * kMicroOffsetStepY;
    ++m_SpawnSequence;

    uint32_t writeSlot = 0u;
    if (m_Count < m_Capacity) {
        writeSlot = (m_Head + m_Count) % m_Capacity;
        ++m_Count;
    } else {
        // Pool full: overwrite the oldest decal in strict O(1)
        writeSlot = m_Head;
        m_Head = (m_Head + 1u) % m_Capacity;
    }

    m_Decals[writeSlot] = std::move(entry);
}

void DecalManager::Update(float deltaTime) {
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f) {
        ENGINE_CORE_WARN("DecalManager::Update ignored invalid deltaTime={}", deltaTime);
        return;
    }
    if (deltaTime == 0.0f || m_Count == 0u || m_Capacity == 0u) {
        return;
    }

    // Step 1: Drain expired decals from m_Head in strict O(1) amortized time
    while (m_Count > 0u) {
        GroundDecal& headDecal = m_Decals[m_Head];
        headDecal.Age += deltaTime;
        if (headDecal.MaxLifetime > 0.0f && headDecal.Age >= headDecal.MaxLifetime) {
            headDecal = GroundDecal{};
            m_Head = (m_Head + 1u) % m_Capacity;
            --m_Count;
        } else {
            // Head decal remains alive; age was advanced
            break;
        }
    }

    if (m_Count == 0u) {
        m_Head = 0u;
        return;
    }

    // Step 2: For remaining decals (from logical slot 1 onwards), advance age and compact if out-of-order expired
    bool hasOutOfOrderExpiration = false;
    for (uint32_t k = 1u; k < m_Count; ++k) {
        const uint32_t idx = (m_Head + k) % m_Capacity;
        m_Decals[idx].Age += deltaTime;
        if (m_Decals[idx].MaxLifetime > 0.0f && m_Decals[idx].Age >= m_Decals[idx].MaxLifetime) {
            hasOutOfOrderExpiration = true;
        }
    }

    if (!hasOutOfOrderExpiration) {
        return;
    }

    // Out-of-order expiration occurred: compact active elements contiguously starting from m_Head
    uint32_t writeK = 0u;
    for (uint32_t k = 0u; k < m_Count; ++k) {
        const uint32_t srcIdx = (m_Head + k) % m_Capacity;
        GroundDecal& decal = m_Decals[srcIdx];
        const bool expired = (decal.MaxLifetime > 0.0f && decal.Age >= decal.MaxLifetime);
        if (!expired) {
            if (writeK != k) {
                const uint32_t dstIdx = (m_Head + writeK) % m_Capacity;
                m_Decals[dstIdx] = std::move(decal);
            }
            ++writeK;
        }
    }

    // Release SubTexture2D shared_ptr references on compacted tail slots
    for (uint32_t k = writeK; k < m_Count; ++k) {
        const uint32_t deadIdx = (m_Head + k) % m_Capacity;
        m_Decals[deadIdx] = GroundDecal{};
    }

    m_Count = writeK;
    if (m_Count == 0u) {
        m_Head = 0u;
    }
}

void DecalManager::Render(const Frustum& camFrustum) {
    m_LastRenderedCount = 0u;
    m_LastCulledCount = 0u;

    if (m_Count == 0u || m_Capacity == 0u) {
        return;
    }

    // Draw oldest-to-newest so fresh splatters layer cleanly over older ones
    for (uint32_t k = 0u; k < m_Count; ++k) {
        const uint32_t idx = (m_Head + k) % m_Capacity;
        const GroundDecal& decal = m_Decals[idx];

        const float alpha = ComputeEffectiveAlpha(decal);
        if (alpha <= 1e-4f) {
            ++m_LastCulledCount;
            continue;
        }

        const float radius = decal.BoundingRadius;
        if (!camFrustum.IntersectsSphere(decal.Position, radius)) {
            ++m_LastCulledCount;
            continue;
        }

        glm::vec4 fadedColor = decal.Color;
        fadedColor.a = alpha;

        Renderer2D::DrawGroundTile(
            decal.Position,
            decal.SizeXZ,
            decal.SubTex,
            fadedColor,
            /*alphaCutoff=*/0.0f,
            /*emissive=*/0.0f,
            /*shadowReceiverOffset=*/0.02f,
            decal.RotationYRadians
        );
        ++m_LastRenderedCount;
    }
}

void DecalManager::ClearInChunk(int32_t cx, int32_t cz, float chunkSize) {
    ENGINE_CORE_TRACE_FUNC();
    if (!std::isfinite(chunkSize) || chunkSize <= 0.0f) {
        ENGINE_CORE_WARN("DecalManager::ClearInChunk({}, {}) ignored invalid chunkSize={}", cx, cz, chunkSize);
        return;
    }
    if (m_Count == 0u || m_Capacity == 0u) {
        return;
    }

    const float minX = static_cast<float>(cx) * chunkSize;
    const float maxX = static_cast<float>(cx + 1) * chunkSize;
    const float minZ = static_cast<float>(cz) * chunkSize;
    const float maxZ = static_cast<float>(cz + 1) * chunkSize;

    uint32_t writeK = 0u;
    for (uint32_t k = 0u; k < m_Count; ++k) {
        const uint32_t srcIdx = (m_Head + k) % m_Capacity;
        GroundDecal& decal = m_Decals[srcIdx];

        const bool inChunk = (decal.Position.x >= minX && decal.Position.x < maxX &&
                              decal.Position.z >= minZ && decal.Position.z < maxZ);
        if (!inChunk) {
            if (writeK != k) {
                const uint32_t dstIdx = (m_Head + writeK) % m_Capacity;
                m_Decals[dstIdx] = std::move(decal);
            }
            ++writeK;
        }
    }

    for (uint32_t k = writeK; k < m_Count; ++k) {
        const uint32_t deadIdx = (m_Head + k) % m_Capacity;
        m_Decals[deadIdx] = GroundDecal{};
    }

    if (writeK != m_Count) {
        ENGINE_CORE_DEBUG("DecalManager::ClearInChunk({}, {}): Evicted {} decals ({} remaining)",
                          cx, cz, m_Count - writeK, writeK);
    }
    m_Count = writeK;
    if (m_Count == 0u) {
        m_Head = 0u;
    }
}

void DecalManager::Clear() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    if (m_Count > 0u) {
        ENGINE_CORE_DEBUG("DecalManager::Clear: Clearing {} active decals", m_Count);
    }
    for (uint32_t k = 0u; k < m_Count; ++k) {
        const uint32_t idx = (m_Head + k) % m_Capacity;
        m_Decals[idx] = GroundDecal{};
    }
    m_Head = 0u;
    m_Count = 0u;
    m_LastRenderedCount = 0u;
    m_LastCulledCount = 0u;
}

uint32_t DecalManager::GetActiveCount() const noexcept {
    return m_Count;
}

uint32_t DecalManager::GetCapacity() const noexcept {
    return m_Capacity;
}

const GroundDecal& DecalManager::GetActiveDecal(uint32_t logicalIndex) const noexcept {
    assert(logicalIndex < m_Count && "DecalManager::GetActiveDecal index out of bounds");
    return m_Decals[(m_Head + logicalIndex) % m_Capacity];
}

uint32_t DecalManager::GetLastRenderedCount() const noexcept {
    return m_LastRenderedCount;
}

uint32_t DecalManager::GetLastCulledCount() const noexcept {
    return m_LastCulledCount;
}

float DecalManager::ComputeEffectiveAlpha(const GroundDecal& decal) noexcept {
    if (decal.MaxLifetime <= 0.0f) {
        return std::clamp(decal.Color.a, 0.0f, 1.0f);
    }

    const float remaining = decal.MaxLifetime - decal.Age;
    if (remaining <= 0.0f) {
        return 0.0f;
    }

    if (decal.FadeOutDuration <= 0.0f || remaining >= decal.FadeOutDuration) {
        return std::clamp(decal.Color.a, 0.0f, 1.0f);
    }

    const float fadeFactor = std::clamp(remaining / decal.FadeOutDuration, 0.0f, 1.0f);
    return std::clamp(decal.Color.a * fadeFactor, 0.0f, 1.0f);
}

} // namespace Engine
