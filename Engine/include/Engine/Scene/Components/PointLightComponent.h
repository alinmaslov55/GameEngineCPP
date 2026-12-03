#ifndef SCENE_POINTLIGHTCOMPONENT_H
#define SCENE_POINTLIGHTCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <cstdint>
#include <glm/glm.hpp>

namespace Engine {

enum class LightPriority : uint8_t {
    Low_VFX = 0,           // Fire sparks, transient flashes
    Normal_World = 1,      // Will-o'-the-Wisps, Umbral Shrines, Tar Firewall segments
    High_Tactical = 2,     // Flare Pegs, Ignited Dead Braziers
    Critical_HeroTorch = 3 // Player's Lifeline Torch (always slot 0 when CastShadows = true)
};

enum class LightSemantic : uint8_t {
    SafeLifeline = 0,   // Hero Torch, Flare Peg, Ignited Dead Brazier (prevents Umbral death)
    NeutralShrine = 1,  // Faint Shrine ambiance (visible, not lethal-safe unless specified)
    DeceptiveHazard = 2 // Will-o'-the-Wisp false campfire lure!
};

class PointLightComponent final : public Component {
public:
    glm::vec3 Color = { 1.0f, 0.62f, 0.24f };
    float Intensity = 1.75f;
    float Radius = 4.5f;
    float Falloff = 1.8f;
    float HeightOffset = 0.85f; // Elevates light source above Y=0 entity anchor

    LightPriority Priority = LightPriority::Normal_World;
    LightSemantic Semantic = LightSemantic::NeutralShrine;
    bool CastShadows = false;
    float ShadowSoftness = 1.6f;
    float ShadowBias = 0.0025f;

    bool Flicker = true;
    float FlickerSpeed = 7.5f;
    float FlickerAmount = 0.14f;

    void OnEnable() override;
    void OnDisable() override;

    /// @brief Computes smoothstep radial attenuation matching Batch2D.glsl / TerrainSplatmap.glsl.
    [[nodiscard]] static float EvaluateSmoothstepAttenuation(float distance, float radius, float falloff) noexcept;

    /// @brief Evaluates 2D XZ smoothstep attenuation from a light origin to an XZ sample point.
    [[nodiscard]] static float EvaluateAttenuationXZ(glm::vec2 lightXZ,
                                                     glm::vec2 queryXZ,
                                                     float radius,
                                                     float falloff) noexcept;

    float EvaluateEffectiveIntensity(float timeSeconds, uint32_t phaseSeed = 0u) const;
};

} // namespace Engine

#endif // SCENE_POINTLIGHTCOMPONENT_H
