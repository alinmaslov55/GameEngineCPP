#include "Engine/UI/MinimapFogSystem.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Components/LightComponents.h"
#include "Engine/Scene/ECS/GameObject.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <cmath>

namespace Engine {

namespace {
[[nodiscard]] uint64_t HashLightSources(const std::vector<glm::vec3>& lights) noexcept {
    uint64_t h = 14695981039346656037ULL ^ static_cast<uint64_t>(lights.size());
    for (const auto& l : lights) {
        const auto qx = static_cast<uint32_t>(static_cast<int32_t>(std::round(l.x * 2.0f)));
        const auto qz = static_cast<uint32_t>(static_cast<int32_t>(std::round(l.y * 2.0f)));
        const auto qr = static_cast<uint32_t>(static_cast<int32_t>(std::round(l.z * 2.0f)));
        h ^= qx; h *= 1099511628211ULL;
        h ^= qz; h *= 1099511628211ULL;
        h ^= qr; h *= 1099511628211ULL;
    }
    return h;
}
} // namespace

MinimapFogSystem::MinimapFogSystem() {
    ENGINE_CORE_TRACE_FUNC();
    m_ToroidalGrid.resize(TextureSize * TextureSize);
    m_DisplayBuffer.resize(TextureSize * TextureSize * 4, 0);

    // Create GPU texture (safe even in headless mode without GL context)
    m_FogTexture = std::make_shared<Texture>(TextureSize, TextureSize, m_DisplayBuffer.data(), /*linearFilter=*/true, /*repeatWrap=*/false);
    Reset();
    ENGINE_CORE_DEBUG("MinimapFogSystem initialized ({}x{} toroidal grid, texel={}m)",
                      TextureSize, TextureSize, TexelWorldSize);
}

void MinimapFogSystem::Reset() {
    ENGINE_CORE_TRACE_FUNC();
    for (auto& cell : m_ToroidalGrid) {
        cell.BiomeColorID = BiomeToColorID(BiomeType::BlackwoodThickets);
        cell.Discovered = 0;
        cell.LiveLit = 0;
    }

    m_CurrentViewerWorldXZ = { 0.0f, 0.0f };
    m_CurrentGridCenter = { 0, 0 };
    m_ActivePins.clear();
    RebuildDisplayBuffer();
    m_TextureDirty = true;
    m_GridContentDirty = true;
    m_HasUpdatedOnce = false;
    m_LastTorchRadius = -1.0f;
    m_LastLightsHash = 0;
    ENGINE_CORE_DEBUG("MinimapFogSystem::Reset: Cleared fog discovery grid and active POI pins");
}

uint8_t MinimapFogSystem::BiomeToColorID(BiomeType biome) noexcept {
    switch (biome) {
        case BiomeType::BlackwoodThickets: return 35;  // Deep emerald forest
        case BiomeType::AshBarrens:        return 110; // Ash grey
        case BiomeType::TarBogs:           return 20;  // Tar dark violet
        case BiomeType::ChalkHighlands:    return 220; // Chalk bone white
        case BiomeType::SanctuaryCobble:   return 180; // Cobblestone amber
        default:                           return 40;
    }
}

glm::ivec2 MinimapFogSystem::WorldToGridCoord(const glm::vec2& worldXZ) noexcept {
    const int gx = static_cast<int>(std::floor(worldXZ.x / TexelWorldSize));
    const int gz = static_cast<int>(std::floor(worldXZ.y / TexelWorldSize));
    return { gx, gz };
}

glm::ivec2 MinimapFogSystem::GridToToroidalTexel(const glm::ivec2& gridCoord) noexcept {
    static_assert((TextureSize & (TextureSize - 1u)) == 0u, "TextureSize must be a power of 2 for bitmasking");
    return { gridCoord.x & 255, gridCoord.y & 255 };
}

void MinimapFogSystem::Update(const glm::vec2& viewerWorldXZ,
                             float heroTorchRadius,
                             const std::vector<glm::vec3>& lightSources,
                             const WorldBiomeGenerator* biomeGen) {
    if (!std::isfinite(viewerWorldXZ.x) || !std::isfinite(viewerWorldXZ.y) || !std::isfinite(heroTorchRadius)) {
        ENGINE_CORE_WARN("MinimapFogSystem::Update ignored non-finite input (viewer=({}, {}), torchRadius={})",
                         viewerWorldXZ.x, viewerWorldXZ.y, heroTorchRadius);
        return;
    }
    const glm::ivec2 newCenter = WorldToGridCoord(viewerWorldXZ);
    const glm::ivec2 oldCenter = m_CurrentGridCenter;
    const uint64_t lightsHash = HashLightSources(lightSources);

    if (m_HasUpdatedOnce && !m_GridContentDirty &&
        newCenter == oldCenter &&
        std::abs(heroTorchRadius - m_LastTorchRadius) <= 0.5f &&
        lightsHash == m_LastLightsHash) {
        return;
    }

    // 1. Toroidal window scrolling: update biomes and clear wrapped-out territory
    if (!m_HasUpdatedOnce && biomeGen != nullptr && newCenter == oldCenter) {
        for (int rz = -128; rz < 128; ++rz) {
            for (int rx = -128; rx < 128; ++rx) {
                const glm::ivec2 gCoord(newCenter.x + rx, newCenter.y + rz);
                const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
            }
        }
    }

    if (newCenter != oldCenter) {
        const int deltaX = newCenter.x - oldCenter.x;
        const int deltaZ = newCenter.y - oldCenter.y;

        // If moved more than the full window, reset all cells
        if (std::abs(deltaX) >= static_cast<int>(TextureSize) || std::abs(deltaZ) >= static_cast<int>(TextureSize)) {
            ENGINE_CORE_DEBUG("MinimapFogSystem: Viewer jumped ({}, {}) texels; resetting toroidal fog window to ({}, {})",
                              deltaX, deltaZ, newCenter.x, newCenter.y);
            for (int rz = -128; rz < 128; ++rz) {
                for (int rx = -128; rx < 128; ++rx) {
                    const glm::ivec2 gCoord(newCenter.x + rx, newCenter.y + rz);
                    const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                    auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                    cell.Discovered = 0;
                    cell.LiveLit = 0;
                    if (biomeGen) {
                        cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                        static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
                    }
                }
            }
        } else {
            // Scroll X columns
            if (deltaX > 0) {
                for (int gx = oldCenter.x + 128; gx <= newCenter.x + 127; ++gx) {
                    for (int rz = -128; rz < 128; ++rz) {
                        const glm::ivec2 gCoord(gx, newCenter.y + rz);
                        const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                        auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                        cell.Discovered = 0;
                        cell.LiveLit = 0;
                        if (biomeGen) {
                            cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                            static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
                        }
                    }
                }
            } else if (deltaX < 0) {
                for (int gx = newCenter.x - 128; gx <= oldCenter.x - 129; ++gx) {
                    for (int rz = -128; rz < 128; ++rz) {
                        const glm::ivec2 gCoord(gx, newCenter.y + rz);
                        const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                        auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                        cell.Discovered = 0;
                        cell.LiveLit = 0;
                        if (biomeGen) {
                            cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                            static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
                        }
                    }
                }
            }

            // Scroll Z rows
            if (deltaZ > 0) {
                for (int gz = oldCenter.y + 128; gz <= newCenter.y + 127; ++gz) {
                    for (int rx = -128; rx < 128; ++rx) {
                        const glm::ivec2 gCoord(newCenter.x + rx, gz);
                        const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                        auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                        cell.Discovered = 0;
                        cell.LiveLit = 0;
                        if (biomeGen) {
                            cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                            static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
                        }
                    }
                }
            } else if (deltaZ < 0) {
                for (int gz = newCenter.y - 128; gz <= oldCenter.y - 129; ++gz) {
                    for (int rx = -128; rx < 128; ++rx) {
                        const glm::ivec2 gCoord(newCenter.x + rx, gz);
                        const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                        auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
                        cell.Discovered = 0;
                        cell.LiveLit = 0;
                        if (biomeGen) {
                            cell.BiomeColorID = BiomeToColorID(biomeGen->EvaluateBiomeAtXZ(static_cast<float>(gCoord.x) * TexelWorldSize,
                                                                                            static_cast<float>(gCoord.y) * TexelWorldSize).DominantBiome);
                        }
                    }
                }
            }
        }
        m_CurrentGridCenter = newCenter;
    }

    m_CurrentViewerWorldXZ = viewerWorldXZ;

    // 2. Clear live illumination linearly across the 256x256 toroidal grid
    for (auto& cell : m_ToroidalGrid) {
        cell.LiveLit = 0;
    }

    // 3. Stamp Hero Torch live light and permanent discovery
    if (heroTorchRadius > 0.0f) {
        StampExploration(viewerWorldXZ, heroTorchRadius, /*isLiveLit=*/true);
    }

    // 4. Stamp additional light sources (Flare Pegs, Ignited Braziers)
    for (const auto& light : lightSources) {
        // light.x = worldX, light.y = worldZ, light.z = radius
        if (light.z > 0.0f) {
            StampExploration(glm::vec2(light.x, light.y), light.z, /*isLiveLit=*/true);
        }
    }

    // 5. Rebuild display buffer with circular vignette
    RebuildDisplayBuffer();
    m_TextureDirty = true;
    m_GridContentDirty = false;
    m_HasUpdatedOnce = true;
    m_LastTorchRadius = heroTorchRadius;
    m_LastLightsHash = lightsHash;
}

void MinimapFogSystem::StampExploration(const glm::vec2& worldXZ, float radiusMeters, bool isLiveLit) {
    if (!std::isfinite(worldXZ.x) || !std::isfinite(worldXZ.y) || !std::isfinite(radiusMeters)) {
        ENGINE_CORE_WARN("MinimapFogSystem::StampExploration ignored non-finite input (pos=({}, {}), radius={})",
                         worldXZ.x, worldXZ.y, radiusMeters);
        return;
    }
    if (radiusMeters <= 0.0f) return;

    const float radSq = radiusMeters * radiusMeters;
    const int radiusTexels = static_cast<int>(std::ceil(radiusMeters / TexelWorldSize));
    const glm::ivec2 centerGrid = WorldToGridCoord(worldXZ);

    for (int dz = -radiusTexels; dz <= radiusTexels; ++dz) {
        for (int dx = -radiusTexels; dx <= radiusTexels; ++dx) {
            const glm::ivec2 gCoord = centerGrid + glm::ivec2(dx, dz);

            // Check if within window around current viewer [-128, 127]
            if (!IsInActiveWindow(gCoord)) {
                continue;
            }

            const glm::vec2 cellWorldPos(static_cast<float>(gCoord.x) * TexelWorldSize + TexelWorldSize * 0.5f,
                                         static_cast<float>(gCoord.y) * TexelWorldSize + TexelWorldSize * 0.5f);
            const glm::vec2 delta = cellWorldPos - worldXZ;
            const float distSq = glm::dot(delta, delta);

            if (distSq <= radSq) {
                const float dist = std::sqrt(distSq);
                const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
                auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];

                // Permanent discovery
                cell.Discovered = kDiscoveredAlphaByte;

                if (isLiveLit) {
                    const float factor = std::clamp(1.0f - (dist / radiusMeters), 0.0f, 1.0f);
                    const uint8_t litVal = static_cast<uint8_t>(factor * 255.0f);
                    cell.LiveLit = std::max(cell.LiveLit, litVal);
                }
                m_GridContentDirty = true;
            }
        }
    }
}

bool MinimapFogSystem::IsInActiveWindow(const glm::ivec2& gridCoord) const noexcept {
    const int dx = gridCoord.x - m_CurrentGridCenter.x;
    const int dz = gridCoord.y - m_CurrentGridCenter.y;
    return dx >= -128 && dx < 128 && dz >= -128 && dz < 128;
}

void MinimapFogSystem::SetBiomeAtWorld(const glm::vec2& worldXZ, BiomeType biome) {
    if (!std::isfinite(worldXZ.x) || !std::isfinite(worldXZ.y)) {
        ENGINE_CORE_WARN("MinimapFogSystem::SetBiomeAtWorld ignored non-finite worldXZ ({}, {})",
                         worldXZ.x, worldXZ.y);
        return;
    }
    const glm::ivec2 gCoord = WorldToGridCoord(worldXZ);
    if (!IsInActiveWindow(gCoord)) return;
    const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
    m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x].BiomeColorID = BiomeToColorID(biome);
    m_TextureDirty = true;
    m_GridContentDirty = true;
}

glm::u8vec4 MinimapFogSystem::GetTexelAtWorld(const glm::vec2& worldXZ) const noexcept {
    const glm::ivec2 gCoord = WorldToGridCoord(worldXZ);
    return GetTexelAtGrid(gCoord.x, gCoord.y);
}

glm::u8vec4 MinimapFogSystem::GetTexelAtGrid(int gx, int gz) const noexcept {
    if (!IsInActiveWindow({ gx, gz })) {
        return { 0, 0, 0, 255 };
    }
    const glm::ivec2 tCoord = GridToToroidalTexel({ gx, gz });
    const auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];
    return { cell.BiomeColorID, cell.Discovered, cell.LiveLit, 255 };
}

bool MinimapFogSystem::IsDiscovered(const glm::vec2& worldXZ) const noexcept {
    const glm::ivec2 gCoord = WorldToGridCoord(worldXZ);
    if (!IsInActiveWindow(gCoord)) {
        return false;
    }
    const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
    return m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x].Discovered >= kDiscoveredAlphaByte;
}

float MinimapFogSystem::GetLiveIllumination(const glm::vec2& worldXZ) const noexcept {
    const glm::ivec2 gCoord = WorldToGridCoord(worldXZ);
    if (!IsInActiveWindow(gCoord)) {
        return 0.0f;
    }
    const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
    return static_cast<float>(m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x].LiveLit) / 255.0f;
}

glm::vec2 MinimapFogSystem::ProjectAndClampPOIPin(const glm::vec2& poiWorldXZ,
                                                  const glm::vec2& viewerWorldXZ,
                                                  float maxWorldRadius,
                                                  bool& outIsClamped) noexcept {
    if (!std::isfinite(poiWorldXZ.x) || !std::isfinite(poiWorldXZ.y) ||
        !std::isfinite(viewerWorldXZ.x) || !std::isfinite(viewerWorldXZ.y) ||
        !std::isfinite(maxWorldRadius) || maxWorldRadius <= 0.0f) {
        ENGINE_CORE_WARN("MinimapFogSystem::ProjectAndClampPOIPin ignored invalid input (maxWorldRadius={})", maxWorldRadius);
        outIsClamped = false;
        return glm::vec2(0.0f);
    }
    // -Z in 3D world (North) maps to +Y (upper half) on the minimap
    const glm::vec2 delta(poiWorldXZ.x - viewerWorldXZ.x, viewerWorldXZ.y - poiWorldXZ.y);
    const float dist = glm::length(delta);

    if (dist <= 1e-4f) {
        outIsClamped = false;
        return glm::vec2(0.0f);
    }

    if (dist <= maxWorldRadius) {
        outIsClamped = false;
        return delta / maxWorldRadius;
    }

    outIsClamped = true;
    return (delta / dist) * 1.0f; // Clamped onto the circular border rim
}

const std::vector<uint8_t>& MinimapFogSystem::GetPixelBuffer() const noexcept {
    return m_DisplayBuffer;
}

const std::shared_ptr<Texture>& MinimapFogSystem::GetFogTexture() const noexcept {
    return m_FogTexture;
}

bool MinimapFogSystem::IsTextureDirty() const noexcept {
    return m_TextureDirty;
}

const std::vector<MinimapPOIPin>& MinimapFogSystem::GetActivePins() const noexcept {
    return m_ActivePins;
}

void MinimapFogSystem::AddPin(const MinimapPOIPin& pin) {
    m_ActivePins.push_back(pin);
}

void MinimapFogSystem::ClearPins() {
    m_ActivePins.clear();
}

void MinimapFogSystem::RebuildDisplayBuffer() {
    static const std::array<uint8_t, TextureSize * TextureSize> kVignetteAlphaLUT = []() {
        std::array<uint8_t, TextureSize * TextureSize> lut{};
        constexpr float kInnerRadius = 120.0f;
        constexpr float kOuterRadius = 126.0f;
        for (uint32_t vy = 0; vy < TextureSize; ++vy) {
            const int dz = 127 - static_cast<int>(vy);
            for (uint32_t vx = 0; vx < TextureSize; ++vx) {
                const int dx = static_cast<int>(vx) - 128;
                const float r = std::sqrt(static_cast<float>(dx * dx + dz * dz));
                float alpha = 0.0f;
                if (r <= kInnerRadius) {
                    alpha = 1.0f;
                } else if (r < kOuterRadius) {
                    alpha = 1.0f - (r - kInnerRadius) / (kOuterRadius - kInnerRadius);
                }
                lut[static_cast<size_t>(vy) * TextureSize + vx] = static_cast<uint8_t>(alpha * 255.0f);
            }
        }
        return lut;
    }();

    for (uint32_t vy = 0; vy < TextureSize; ++vy) {
        // OpenGL texture V=0 is bottom (South, +Z, dz=+127); V=255 is top (North, -Z, dz=-128)
        const int dz = 127 - static_cast<int>(vy);
        for (uint32_t vx = 0; vx < TextureSize; ++vx) {
            const int dx = static_cast<int>(vx) - 128;

            const glm::ivec2 gCoord(m_CurrentGridCenter.x + dx, m_CurrentGridCenter.y + dz);
            const glm::ivec2 tCoord = GridToToroidalTexel(gCoord);
            const auto& cell = m_ToroidalGrid[tCoord.y * TextureSize + tCoord.x];

            const size_t texIdx = static_cast<size_t>(vy) * TextureSize + vx;
            const size_t outIdx = texIdx * 4;
            m_DisplayBuffer[outIdx + 0] = cell.BiomeColorID;
            m_DisplayBuffer[outIdx + 1] = cell.Discovered;
            m_DisplayBuffer[outIdx + 2] = cell.LiveLit;
            m_DisplayBuffer[outIdx + 3] = kVignetteAlphaLUT[texIdx];
        }
    }
}

void MinimapFogSystem::SyncGpuTexture() {
    if (!m_TextureDirty) {
        return;
    }
    if (m_FogTexture && m_FogTexture->GetRendererID() != 0) {
        m_FogTexture->SetData(m_DisplayBuffer.data(), static_cast<uint32_t>(m_DisplayBuffer.size()));
    }
    m_TextureDirty = false;
}

void MinimapFogSystem::UpdateFromScene(const Scene& scene, const glm::vec2& viewerWorldXZ) {
    m_SceneLightsScratch.clear();
    m_CandidatePinsScratch.clear();
    m_ActivePins.clear();

    // 1. Query O(1) biome generator & O(N_lights) active PointLight entities
    float heroTorchRadius = 0.0f;
    const WorldBiomeGenerator* biomeGen = scene.GetActiveBiomeGenerator();

    for (GameObject* go : scene.GetPointLightEntities()) {
        if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
            continue;
        }
        const auto* pointLight = go->GetComponent<PointLightComponent>();
        if (!pointLight || !pointLight->IsEnabled() || pointLight->Intensity <= 0.0f) {
            continue;
        }
        if (pointLight->Priority == LightPriority::Critical_HeroTorch) {
            heroTorchRadius = pointLight->Radius;
        } else if (pointLight->Semantic == LightSemantic::SafeLifeline) {
            const glm::vec3 worldPos = go->GetTransform() ? go->GetTransform()->GetWorldPosition() : glm::vec3(0.0f);
            m_SceneLightsScratch.emplace_back(worldPos.x, worldPos.z, pointLight->Radius);
        }
    }

    // 2. Query O(N_pois) tagged POI buckets directly
    auto collectTaggedPOIs = [&](EntityTag tag, bool isShrine) {
        for (GameObject* go : scene.GetActiveEntitiesWithTag(tag)) {
            if (!go || go->IsPendingDestroy() || !go->IsActiveInHierarchy()) {
                continue;
            }
            const glm::vec3 worldPos = go->GetTransform() ? go->GetTransform()->GetWorldPosition() : glm::vec3(0.0f);
            const glm::vec2 worldXZ(worldPos.x, worldPos.z);

            MinimapPOIPin pin{};
            pin.EntityUUID = go->GetUUID();
            pin.WorldXZ = worldXZ;
            pin.Label = go->GetName();
            if (isShrine) {
                pin.Type = POIType::UmbralShrine;
                pin.IconColor = glm::vec4(0.3f, 0.85f, 0.95f, 1.0f);
            } else {
                const auto* pointLight = go->GetComponent<PointLightComponent>();
                const bool isIgnited = (pointLight && pointLight->IsEnabled() &&
                                        pointLight->Intensity > 0.1f &&
                                        pointLight->Semantic == LightSemantic::SafeLifeline);
                pin.Type = isIgnited ? POIType::IgnitedBrazier : POIType::DormantBrazier;
                pin.IconColor = isIgnited ? glm::vec4(1.0f, 0.75f, 0.2f, 1.0f) : glm::vec4(0.45f, 0.45f, 0.5f, 0.8f);
            }
            pin.MinimapLocalPos = ProjectAndClampPOIPin(worldXZ, viewerWorldXZ, WorldRadius, pin.IsClampedToRim);
            m_CandidatePinsScratch.push_back(std::move(pin));
        }
    };

    collectTaggedPOIs(EntityTag::SafeZoneBrazier, false);
    collectTaggedPOIs(EntityTag::Shrine, true);

    // 3. Stamp exploration & illumination first so discovery state is up to date
    Update(viewerWorldXZ, heroTorchRadius, m_SceneLightsScratch, biomeGen);

    // 4. Emit only discovered POI pins (excluding undiscovered shrines/braziers)
    for (auto& pin : m_CandidatePinsScratch) {
        if (IsDiscovered(pin.WorldXZ)) {
            pin.Discovered = true;
            AddPin(pin);
        }
    }

    SyncGpuTexture();
}

} // namespace Engine
