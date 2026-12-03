#include "Engine/Terrain/Streaming/WorldGenTypes.h"
#include "Engine/Terrain/TerrainComponent.h"

namespace Engine {

glm::u8vec4 BiomeSample::ToSplatRGBA8() const noexcept {
    // Canonical 4-layer mapping:
    // R: Grass (BlackwoodThickets), G: Ash (AshBarrens), B: Tar (TarBogs), A: Chalk (ChalkHighlands)
    const float r = Weights[static_cast<size_t>(BiomeType::BlackwoodThickets)];
    const float g = Weights[static_cast<size_t>(BiomeType::AshBarrens)];
    const float b = Weights[static_cast<size_t>(BiomeType::TarBogs)];
    const float a = Weights[static_cast<size_t>(BiomeType::ChalkHighlands)] +
                    Weights[static_cast<size_t>(BiomeType::SanctuaryCobble)];
    return TerrainComponent::NormalizeWeights(r, g, b, a);
}

std::array<uint8_t, 8> BiomeSample::ToSplat8() const noexcept {
    // 1-to-1 canonical TER-03 mapping:
    // 0: Grass (BlackwoodThickets), 1: Ash (AshBarrens), 2: Tar (TarBogs),
    // 3: Chalk (ChalkHighlands), 4: Cobblestone (SanctuaryCobble)
    std::array<float, TerrainComponent::MaxLayers> w{};
    w[0] = Weights[static_cast<size_t>(BiomeType::BlackwoodThickets)];
    w[1] = Weights[static_cast<size_t>(BiomeType::AshBarrens)];
    w[2] = Weights[static_cast<size_t>(BiomeType::TarBogs)];
    w[3] = Weights[static_cast<size_t>(BiomeType::ChalkHighlands)];
    w[4] = Weights[static_cast<size_t>(BiomeType::SanctuaryCobble)];
    return TerrainComponent::NormalizeWeights8(w, 0u);
}

} // namespace Engine
