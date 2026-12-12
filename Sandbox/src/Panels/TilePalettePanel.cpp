#include "Panels/TilePalettePanel.h"

#include <Engine/Terrain/Tilemap/Tilemap.h>
#include <Engine/Terrain/Streaming/TerrainChunkManager.h>
#include <Engine/Utils/Logger.h>

#include <imgui.h>
#include <algorithm>
#include <cstdint>

namespace Sandbox {

GroundPaintMode TilePalettePanel::GetPaintMode() const {
    return m_PaintMode;
}

void TilePalettePanel::SetPaintMode(GroundPaintMode mode) {
    m_PaintMode = mode;
}

uint32_t TilePalettePanel::GetSelectedSplatLayer() const {
    return m_SelectedSplatLayer;
}

float TilePalettePanel::GetBrushRadius() const {
    return m_BrushRadius;
}

void TilePalettePanel::SetBrushRadius(float radius) {
    m_BrushRadius = std::clamp(radius, 0.20f, 6.0f);
}

float TilePalettePanel::GetBrushFalloff() const {
    return m_BrushFalloff;
}

float TilePalettePanel::GetBrushStrength() const {
    return m_BrushStrength;
}

uint32_t TilePalettePanel::GetSelectedTileID() const {
    return m_SelectedTileID;
}

bool TilePalettePanel::IsSelectedTileWalkable() const {
    return m_SelectedTileWalkable;
}

Engine::GameObject* TilePalettePanel::ResolveTargetTerrainEntity(const std::shared_ptr<Engine::Scene>& activeScene,
                                                                 Engine::GameObject* selectedEntity) {
    if (selectedEntity && (selectedEntity->GetComponent<Engine::TerrainComponent>() ||
                           selectedEntity->GetComponent<Engine::TerrainChunkManager>())) {
        return selectedEntity;
    }
    if (!activeScene) {
        return nullptr;
    }

    static std::weak_ptr<Engine::Scene> s_CachedScene;
    static uint64_t s_CachedTerrainUUID = 0;

    if (s_CachedScene.lock().get() == activeScene.get() && s_CachedTerrainUUID != 0) {
        if (Engine::GameObject* cached = activeScene->FindGameObjectByUUID(s_CachedTerrainUUID)) {
            if (cached->GetComponent<Engine::TerrainChunkManager>() ||
                cached->GetComponent<Engine::TerrainComponent>()) {
                return cached;
            }
        }
        s_CachedTerrainUUID = 0;
    }

    for (const auto& go : activeScene->GetGameObjects()) {
        if (go->GetComponent<Engine::TerrainChunkManager>() ||
            go->GetComponent<Engine::TerrainComponent>()) {
            s_CachedScene = activeScene;
            s_CachedTerrainUUID = go->GetUUID();
            return go.get();
        }
    }
    s_CachedScene = activeScene;
    s_CachedTerrainUUID = 0;
    return nullptr;
}

void TilePalettePanel::OnImGuiRender(const std::shared_ptr<Engine::Scene>& activeScene,
                                     Engine::GameObject* selectedEntity,
                                     bool* pOpen) {
    if (pOpen && !*pOpen) {
        return;
    }

    // Automatically switch mode when the user explicitly selects a Terrain vs Tilemap entity
    const uint64_t selectedUUID = selectedEntity ? selectedEntity->GetUUID() : 0;
    if (selectedUUID != m_LastObservedSelectionUUID) {
        m_LastObservedSelectionUUID = selectedUUID;
        if (selectedEntity) {
            if (selectedEntity->GetComponent<Engine::TerrainComponent>() ||
                selectedEntity->GetComponent<Engine::TerrainChunkManager>()) {
                if (m_PaintMode != GroundPaintMode::TerrainSplat) {
                    ENGINE_DEBUG("Tile Palette: Auto-switched to Terrain Splat mode for '{}'", selectedEntity->GetName());
                }
                m_PaintMode = GroundPaintMode::TerrainSplat;
            } else if (selectedEntity->GetComponent<Engine::Tilemap>()) {
                if (m_PaintMode != GroundPaintMode::TileGrid) {
                    ENGINE_DEBUG("Tile Palette: Auto-switched to Tile Grid mode for '{}'", selectedEntity->GetName());
                }
                m_PaintMode = GroundPaintMode::TileGrid;
            }
        }
    }

    ImGui::Begin("Tile Palette", pOpen);

    // Mode Toggle Header
    const bool isSplat = (m_PaintMode == GroundPaintMode::TerrainSplat);
    if (isSplat) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.52f, 0.34f, 1.0f));
    }
    if (ImGui::Button("Splat Brush", ImVec2(108.0f, 24.0f))) {
        m_PaintMode = GroundPaintMode::TerrainSplat;
        ENGINE_DEBUG("Tile Palette: Switched to Terrain Splat mode");
    }
    if (isSplat) {
        ImGui::PopStyleColor();
    }

    ImGui::SameLine();
    if (!isSplat) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.24f, 0.44f, 0.64f, 1.0f));
    }
    if (ImGui::Button("Tile Grid", ImVec2(108.0f, 24.0f))) {
        m_PaintMode = GroundPaintMode::TileGrid;
        ENGINE_DEBUG("Tile Palette: Switched to Tile Grid mode");
    }
    if (!isSplat) {
        ImGui::PopStyleColor();
    }
    ImGui::Separator();

    if (m_PaintMode == GroundPaintMode::TerrainSplat) {
        Engine::GameObject* terrainEntity = ResolveTargetTerrainEntity(activeScene, selectedEntity);
        Engine::TerrainChunkManager* chunkMgr = terrainEntity
            ? terrainEntity->GetComponent<Engine::TerrainChunkManager>()
            : nullptr;
        Engine::TerrainComponent* terrain = (!chunkMgr && terrainEntity)
            ? terrainEntity->GetComponent<Engine::TerrainComponent>()
            : nullptr;

        if (!terrain && !chunkMgr) {
            ImGui::TextDisabled("No TerrainComponent or TerrainChunkManager in scene.");
        } else {
            if (chunkMgr) {
                ImGui::TextDisabled("Target: %s (Infinite %ux%u stitched chunks)",
                                    terrainEntity->GetName().c_str(),
                                    chunkMgr->SplatResolution,
                                    chunkMgr->SplatResolution);
            } else {
                ImGui::TextDisabled("Target: %s (%ux%u splat)",
                                    terrainEntity->GetName().c_str(),
                                    terrain->GetSplatWidth(),
                                    terrain->GetSplatHeight());
            }

            const char* layerNames[Engine::TerrainComponent::MaxLayers] = {
                "0: Grass (Blackwood Thickets)",
                "1: Ash (Ash Barrens)",
                "2: Tar (Tar Bogs)",
                "3: Chalk (Chalk Highlands)",
                "4: Cobble (Sanctuary Cobble)",
                "5: Scorched Ash",
                "6: Spare Layer 1",
                "7: Spare Layer 2"
            };

            for (uint32_t i = 0; i < Engine::TerrainComponent::MaxLayers; ++i) {
                ImGui::PushID(static_cast<int>(i));
                const bool selected = (m_SelectedSplatLayer == i);
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.26f, 0.58f, 0.36f, 1.0f));
                }

                const auto& layerTex = chunkMgr
                    ? chunkMgr->GetLayer(i).LayerTexture
                    : terrain->GetLayer(i).LayerTexture;
                if (layerTex && layerTex->GetRendererID() != 0) {
                    ImGui::Image(reinterpret_cast<void*>(static_cast<uintptr_t>(layerTex->GetRendererID())),
                                 ImVec2(24.0f, 24.0f),
                                 ImVec2(0.0f, 1.0f),
                                 ImVec2(1.0f, 0.0f));
                    ImGui::SameLine();
                }

                if (ImGui::Button(layerNames[i], ImVec2(175.0f, 26.0f))) {
                    m_SelectedSplatLayer = i;
                    ENGINE_DEBUG("Terrain Brush: Selected Layer {} ({})", i, layerNames[i]);
                }

                if (selected) {
                    ImGui::PopStyleColor();
                }
                ImGui::PopID();
            }

            ImGui::Spacing();
            ImGui::SliderFloat("Radius", &m_BrushRadius, 0.25f, 5.0f, "%.2f m");
            ImGui::SliderFloat("Falloff", &m_BrushFalloff, 0.05f, 1.0f, "%.2f");
            ImGui::SliderFloat("Strength", &m_BrushStrength, 0.05f, 1.0f, "%.2f");

            if (terrain && ImGui::Button("Fill All With Selected Layer", ImVec2(210.0f, 24.0f))) {
                terrain->FillLayer(m_SelectedSplatLayer);
                ENGINE_INFO("Terrain Brush: Filled '{}' with layer {}", terrainEntity->GetName(), m_SelectedSplatLayer);
            }
            ImGui::TextDisabled("Tip: [ / ] keys resize brush in Scene");
        }
    } else {
        ImGui::Text("Select a discrete tile brush:");
        if (ImGui::Button("Eraser / Invisible (ID 0)", ImVec2(195.0f, 26.0f))) {
            m_SelectedTileID = 0;
            m_SelectedTileWalkable = false;
            ENGINE_DEBUG("Tile Palette: Selected Eraser (ID 0, Non-walkable)");
        }
        if (ImGui::Button("Meadow Grass (ID 1)", ImVec2(195.0f, 26.0f))) {
            m_SelectedTileID = 1;
            m_SelectedTileWalkable = true;
            ENGINE_DEBUG("Tile Palette: Selected Meadow Grass (ID 1)");
        }
        if (ImGui::Button("Cobblestone (ID 2)", ImVec2(195.0f, 26.0f))) {
            m_SelectedTileID = 2;
            m_SelectedTileWalkable = true;
            ENGINE_DEBUG("Tile Palette: Selected Cobblestone (ID 2)");
        }
        if (ImGui::Button("Tilled Soil (ID 3)", ImVec2(195.0f, 26.0f))) {
            m_SelectedTileID = 3;
            m_SelectedTileWalkable = true;
            ENGINE_DEBUG("Tile Palette: Selected Tilled Soil (ID 3)");
        }
        if (ImGui::Button("Dirt Path (ID 4)", ImVec2(195.0f, 26.0f))) {
            m_SelectedTileID = 4;
            m_SelectedTileWalkable = true;
            ENGINE_DEBUG("Tile Palette: Selected Dirt Path (ID 4)");
        }

        ImGui::Spacing();
        if (ImGui::Checkbox("Walkable Tile", &m_SelectedTileWalkable)) {
            ENGINE_DEBUG("Tile Palette: Walkable tile flag set to {}", m_SelectedTileWalkable);
        }
        ImGui::TextDisabled("Current Brush: ID %u (%s)",
                            m_SelectedTileID,
                            m_SelectedTileWalkable ? "Walkable" : "Blocked");
    }

    ImGui::End();
}

} // namespace Sandbox
