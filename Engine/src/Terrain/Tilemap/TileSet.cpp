#include "Engine/Terrain/Tilemap/TileSet.h"
#include "Engine/Renderer/Textures/SubTexture2D.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

void TileSet::AddTile(uint32_t id, const std::shared_ptr<SubTexture2D>& texture) {
    ENGINE_CORE_TRACE_FUNC();
    if (!texture) {
        ENGINE_CORE_WARN("TileSet::AddTile: Tile ID {} registered with null SubTexture2D", id);
    }
    ENGINE_CORE_DEBUG("TileSet: Added tile with ID {}", id);
    if (id < kDirectTableLimit) {
        if (id >= m_DirectTiles.size()) {
            m_DirectTiles.resize(static_cast<size_t>(id) + 1u);
        }
        m_DirectTiles[id] = texture;
    } else {
        ENGINE_CORE_DEBUG("TileSet: Tile ID {} exceeds direct table limit ({}); using map fallback",
                          id, kDirectTableLimit);
    }
    m_Tiles[id] = texture;
}

const std::shared_ptr<SubTexture2D>& TileSet::GetTileTexture(uint32_t id) const {
    static const std::shared_ptr<SubTexture2D> s_NullTexture = nullptr;
    if (id < m_DirectTiles.size()) {
        return m_DirectTiles[id] ? m_DirectTiles[id] : s_NullTexture;
    }
    auto it = m_Tiles.find(id);
    if (it != m_Tiles.end()) {
        return it->second;
    }
    return s_NullTexture;
}

const std::unordered_map<uint32_t, std::shared_ptr<SubTexture2D>>& TileSet::GetTiles() const {
    return m_Tiles;
}

} // namespace Engine
