#ifndef SANDBOX_TILEPALETTEPANEL_H
#define SANDBOX_TILEPALETTEPANEL_H

#include <Engine/Scene/ECS/GameObject.h>
#include <Engine/Scene/Scene.h>
#include <Engine/Terrain/TerrainComponent.h>

#include <cstdint>
#include <memory>

namespace Sandbox {

enum class GroundPaintMode {
    TerrainSplat = 0,
    TileGrid = 1
};

class TilePalettePanel {
public:
    void OnImGuiRender(const std::shared_ptr<Engine::Scene>& activeScene,
                       Engine::GameObject* selectedEntity,
                       bool* pOpen);

    GroundPaintMode GetPaintMode() const;
    void SetPaintMode(GroundPaintMode mode);

    // Terrain Splatmap Brush Settings
    uint32_t GetSelectedSplatLayer() const;
    float GetBrushRadius() const;
    void SetBrushRadius(float radius);
    float GetBrushFalloff() const;
    float GetBrushStrength() const;

    // Discrete Tilemap Brush Settings
    uint32_t GetSelectedTileID() const;
    bool IsSelectedTileWalkable() const;

    static Engine::GameObject* ResolveTargetTerrainEntity(const std::shared_ptr<Engine::Scene>& activeScene,
                                                          Engine::GameObject* selectedEntity);

private:
    GroundPaintMode m_PaintMode = GroundPaintMode::TerrainSplat;
    uint64_t m_LastObservedSelectionUUID = 0;

    uint32_t m_SelectedSplatLayer = 1; // Default to Dirt Path so first stroke is immediately visible on Grass
    float m_BrushRadius = 1.25f;
    float m_BrushFalloff = 0.65f;
    float m_BrushStrength = 0.85f;

    uint32_t m_SelectedTileID = 1;
    bool m_SelectedTileWalkable = true;
};

} // namespace Sandbox

#endif // SANDBOX_TILEPALETTEPANEL_H
