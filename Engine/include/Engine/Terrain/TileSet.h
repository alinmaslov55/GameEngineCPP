#ifndef TERRAIN_TILESET_H
#define TERRAIN_TILESET_H

#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Engine {

class SubTexture2D;

class TileSet {
public:
    static constexpr uint32_t kDirectTableLimit = 4096;

    void AddTile(uint32_t id, const std::shared_ptr<SubTexture2D>& texture);
    const std::shared_ptr<SubTexture2D>& GetTileTexture(uint32_t id) const;
    const std::unordered_map<uint32_t, std::shared_ptr<SubTexture2D>>& GetTiles() const;

private:
    std::vector<std::shared_ptr<SubTexture2D>> m_DirectTiles;
    std::unordered_map<uint32_t, std::shared_ptr<SubTexture2D>> m_Tiles;
};

} // namespace Engine

#endif // TERRAIN_TILESET_H
