#ifndef MATH_ISOMETRIC_H
#define MATH_ISOMETRIC_H
#include <glm/glm.hpp>

namespace Engine {
class Isometric {
public:
    static constexpr float TILE_WIDTH = 1.0f;
    static constexpr float TILE_HEIGHT = 0.5f;
    static constexpr float TILE_W_HALF = TILE_WIDTH / 2.0f;
    static constexpr float TILE_H_HALF = TILE_HEIGHT / 2.0f;

    [[nodiscard]] static glm::vec2 WorldToScreen(const glm::vec3& worldPos) noexcept;

    [[nodiscard]] static glm::vec3 ScreenToWorld(const glm::vec2& screenPos) noexcept;
};
} // namespace Engine

#endif // MATH_ISOMETRIC_H
