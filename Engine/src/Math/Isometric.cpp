#include "Engine/Math/Isometric.h"
#include "Engine/Utils/Logger.h"

#include <cmath>

namespace Engine {

glm::vec2 Isometric::WorldToScreen(const glm::vec3& worldPos) noexcept {
    if (!std::isfinite(worldPos.x) || !std::isfinite(worldPos.y) || !std::isfinite(worldPos.z)) {
        ENGINE_CORE_WARN("Isometric::WorldToScreen: Non-finite worldPos ({}, {}, {})",
                         worldPos.x, worldPos.y, worldPos.z);
    }
    return {
        (worldPos.x - worldPos.z) * TILE_W_HALF,
        (worldPos.x + worldPos.z) * TILE_H_HALF + worldPos.y
    };
}

glm::vec3 Isometric::ScreenToWorld(const glm::vec2& screenPos) noexcept {
    if (!std::isfinite(screenPos.x) || !std::isfinite(screenPos.y)) {
        ENGINE_CORE_WARN("Isometric::ScreenToWorld: Non-finite screenPos ({}, {})",
                         screenPos.x, screenPos.y);
    }
    return {
        (screenPos.x / TILE_W_HALF + screenPos.y / TILE_H_HALF) / 2.0f,
        0.0f, // Y is up, grid is flat on XZ plane
        (screenPos.y / TILE_H_HALF - screenPos.x / TILE_W_HALF) / 2.0f
    };
}

} // namespace Engine
