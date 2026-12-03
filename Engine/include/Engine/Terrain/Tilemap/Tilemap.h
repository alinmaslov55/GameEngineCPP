#ifndef SCENE_TILEMAP_H
#define SCENE_TILEMAP_H
#include "Engine/Scene/ECS/Component.h"
#include "Engine/Physics/Handles/BodyHandle.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace Engine {

class TileSet;

struct Tile {
    uint32_t id = 0;
    bool walkable = true;
};

class Tilemap final : public Component {
public:
    Tilemap(uint32_t width, uint32_t height);

    void SetTile(uint32_t x, uint32_t y, uint32_t tileId, bool walkable = true);
    const Tile& GetTile(uint32_t x, uint32_t y) const;

    void OnEnable() override;
    void OnDisable() override;
    void OnDestroy() override;

    uint32_t GetWidth() const;
    uint32_t GetHeight() const;

    // Type-safe handle to internal Box2D static body during runtime
    BodyHandle RuntimeBody;

    std::shared_ptr<TileSet> tileSet;
private:
    uint32_t m_Width, m_Height;
    std::vector<Tile> m_Grid;
};
} // namespace Engine

#endif // SCENE_TILEMAP_H
