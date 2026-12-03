#ifndef SCENE_POSTPROCESSCOMPONENT_H
#define SCENE_POSTPROCESSCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <glm/glm.hpp>

namespace Engine {

class PostProcessComponent final : public Component {
public:
    enum class ToneMapMode {
        ACESFilmic = 0,
        StorybookNeutral = 1,
        Reinhard = 2,
        None = 3
    };

    enum class Preset {
        CultStorybook = 0,
        GoldenClearing = 1,
        BloodMoonRitual = 2,
        MidnightSanctum = 3,
        CrispNeutral = 4
    };

    bool Enabled = true;
    glm::vec3 BackdropColor = { 0.05f, 0.04f, 0.08f };

    // Multi-Mip HDR Bloom
    bool BloomEnabled = true;
    float BloomThreshold = 1.05f;
    float BloomKnee = 0.45f;
    float BloomIntensity = 0.42f;
    float BloomScatter = 0.72f;

    // Exposure & Tone Mapping
    ToneMapMode ToneMapping = ToneMapMode::StorybookNeutral;
    float Exposure = 0.05f; // EV stops: scales linear radiance by exp2(Exposure)

    // Storybook Color Grading & Split Toning
    float Temperature = 0.06f; // [-1, 1] cool blue to warm amber
    float Tint = 0.0f;         // [-1, 1] green to magenta
    float Contrast = 1.06f;    // [0.5, 2.0]
    float Saturation = 1.08f;  // [0.0, 2.0]
    glm::vec3 ShadowTint = { 0.92f, 0.90f, 1.04f };    // Subtle plum-indigo shadow lift
    glm::vec3 HighlightTint = { 1.03f, 1.00f, 0.94f }; // Warm ivory highlight gain

    // Atmospheric Diorama Vignette
    bool VignetteEnabled = true;
    float VignetteIntensity = 0.36f;
    float VignetteSmoothness = 0.62f;
    glm::vec3 VignetteColor = { 0.06f, 0.04f, 0.10f };

    void ApplyPreset(Preset preset);

    // Quadratic soft-knee bright-pass filter matching the GPU Mip-0 prefilter shader
    glm::vec3 EvaluateSoftKneePrefilter(const glm::vec3& hdrColor) const;

    // CPU reference implementation of the shader tone-mapping operators
    glm::vec3 ApplyToneMapCPU(const glm::vec3& linearHDR) const;
};

} // namespace Engine

#endif // SCENE_POSTPROCESSCOMPONENT_H

