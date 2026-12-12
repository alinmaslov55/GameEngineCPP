#include "Engine/Terrain/Streaming/TerrainChunk.h"
#include "Engine/Terrain/TerrainHelpers.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>

namespace Engine {

size_t ChunkCoordHash::operator()(const ChunkCoord& coord) const noexcept {
    const uint64_t packed = (static_cast<uint64_t>(static_cast<uint32_t>(coord.cx)) << 32) |
                             static_cast<uint64_t>(static_cast<uint32_t>(coord.cz));
    uint64_t z = packed + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z = z ^ (z >> 31);
    return static_cast<size_t>(z);
}

bool TerrainChunk::IsGpuDirty() const noexcept {
    return GpuDirty0 || GpuDirty1;
}

glm::vec3 TerrainChunk::GetWorldOrigin(float groundY) const noexcept {
    return {
        static_cast<float>(Coord.cx) * ChunkSizeMeters,
        groundY,
        static_cast<float>(Coord.cz) * ChunkSizeMeters
    };
}

glm::u8vec4 TerrainChunk::GetSplatTexel(uint32_t px, uint32_t pz) const noexcept {
    return TerrainHelpers::ReadSplatRgbaTexel(SplatData, SplatResolution, SplatResolution, px, pz, { 255, 0, 0, 0 });
}

glm::u8vec4 TerrainChunk::GetSplatTexel1(uint32_t px, uint32_t pz) const noexcept {
    return TerrainHelpers::ReadSplatRgbaTexel(SplatData1, SplatResolution, SplatResolution, px, pz, { 0, 0, 0, 0 });
}

std::array<uint8_t, TerrainComponent::MaxLayers> TerrainChunk::GetSplatTexel8(uint32_t px, uint32_t pz) const noexcept {
    return TerrainHelpers::ReadSplatTexel8(SplatData, SplatData1, SplatResolution, SplatResolution, px, pz);
}

void TerrainChunk::SetSplatTexel(uint32_t px, uint32_t pz, const glm::u8vec4& weights) noexcept {
    SetSplatTexel8(px, pz, { weights.r, weights.g, weights.b, weights.a, 0u, 0u, 0u, 0u });
}

void TerrainChunk::SetSplatTexel8(uint32_t px, uint32_t pz, const std::array<uint8_t, TerrainComponent::MaxLayers>& weights) noexcept {
    if (TerrainHelpers::WriteSplatTexel8(SplatData, SplatData1, SplatResolution, SplatResolution, px, pz, weights)) {
        MarkDirtyRect(px, pz, px, pz, true);
    } else {
        ENGINE_CORE_WARN("TerrainChunk ({}, {}): SetSplatTexel8 out of bounds ({}, {}) for res={}",
                         Coord.cx, Coord.cz, px, pz, SplatResolution);
    }
}

void TerrainChunk::MarkDirtyRect(uint32_t minX, uint32_t minY, uint32_t maxX, uint32_t maxY, bool markModified, uint8_t dirtyLayerMask) noexcept {
    if (!IsGpuDirty()) {
        DirtyMinX = minX;
        DirtyMinY = minY;
        DirtyMaxX = maxX;
        DirtyMaxY = maxY;
    } else {
        DirtyMinX = std::min(DirtyMinX, minX);
        DirtyMinY = std::min(DirtyMinY, minY);
        DirtyMaxX = std::max(DirtyMaxX, maxX);
        DirtyMaxY = std::max(DirtyMaxY, maxY);
    }

    if ((dirtyLayerMask & 0x1u) != 0u) {
        GpuDirty0 = true;
    }
    if ((dirtyLayerMask & 0x2u) != 0u) {
        GpuDirty1 = true;
    }

    if (markModified) {
        UserModified = true;
    }
}

const std::shared_ptr<Texture>& TerrainChunk::SyncGpuSplatTexture() {
    if (GpuDirty0 || !GpuSplatTexture || GpuDirty1 || !GpuSplatTexture1) {
        if (GpuDirty0 || !GpuSplatTexture) {
            TerrainComponent::SyncRgbaGpuTexture(
                GpuSplatTexture,
                UploadScratch,
                SplatData,
                SplatResolution,
                SplatResolution,
                GpuDirty0,
                DirtyMinX,
                DirtyMinY,
                DirtyMaxX,
                DirtyMaxY
            );
        }
        if (GpuDirty1 || !GpuSplatTexture1) {
            TerrainComponent::SyncRgbaGpuTexture(
                GpuSplatTexture1,
                UploadScratch,
                SplatData1,
                SplatResolution,
                SplatResolution,
                GpuDirty1,
                DirtyMinX,
                DirtyMinY,
                DirtyMaxX,
                DirtyMaxY
            );
        }
        ENGINE_CORE_TRACE("TerrainChunk ({}, {}): Synced GPU splat textures (res={}x{}, id0={}, id1={})",
                          Coord.cx, Coord.cz, SplatResolution, SplatResolution,
                          GpuSplatTexture ? GpuSplatTexture->GetRendererID() : 0u,
                          GpuSplatTexture1 ? GpuSplatTexture1->GetRendererID() : 0u);
    }
    return GpuSplatTexture;
}

std::pair<std::shared_ptr<Texture>, std::shared_ptr<Texture>> TerrainChunk::SyncGpuSplatTextures() {
    SyncGpuSplatTexture();
    return { GpuSplatTexture, GpuSplatTexture1 };
}

const std::vector<uint8_t>& TerrainChunk::GetSplatData() const noexcept {
    return SplatData;
}

const std::vector<uint8_t>& TerrainChunk::GetSplatData1() const noexcept {
    return SplatData1;
}

bool TerrainChunk::IsResident() const noexcept {
    return State == ChunkLoadState::ReadyForGpuUpload || State == ChunkLoadState::Resident;
}

bool TerrainChunk::HasGpuTexture() const noexcept {
    return GpuSplatTexture != nullptr && GpuSplatTexture->GetRendererID() != 0;
}

} // namespace Engine
