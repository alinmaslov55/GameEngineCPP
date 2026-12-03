#include "Engine/Math/Isometric.h"

namespace Engine {

glm::vec2 Isometric::WorldToScreen(const glm::vec3& worldPos) noexcept {
    return {
        (worldPos.x - worldPos.z) * TILE_W_HALF,
        (worldPos.x + worldPos.z) * TILE_H_HALF + worldPos.y
    };
}

glm::vec3 Isometric::ScreenToWorld(const glm::vec2& screenPos) noexcept {
    return {
        (screenPos.x / TILE_W_HALF + screenPos.y / TILE_H_HALF) / 2.0f,
        0.0f, // Y is up, grid is flat on XZ plane
        (screenPos.y / TILE_H_HALF - screenPos.x / TILE_W_HALF) / 2.0f
    };
}

} // namespace Engine
