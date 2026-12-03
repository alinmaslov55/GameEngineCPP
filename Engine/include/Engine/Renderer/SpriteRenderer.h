#ifndef RENDERER_SPRITERENDERER_H
#define RENDERER_SPRITERENDERER_H

#include "Engine/Scene/ECS/Component.h"
#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/SubTexture2D.h"

#include <cstdint>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <memory>

namespace Engine {
class SpriteRenderer final : public Component {
public:
    enum class BillboardMode {
        ViewPlane = 0,    // Parallel to camera view plane (Cult of the Lamb cutout standee)
        CylindricalY = 1, // Upright vertical (+Y), rotates around Y to face camera yaw
        FlatGround = 2,   // Laid flat on XZ ground plane (rugs, soil plots, ground decals)
        None = 3          // Uses 3D Transform rotation directly
    };

    SpriteRenderer() = default;
    ~SpriteRenderer() override = default;

    void SetTexture(const std::shared_ptr<Texture>& texture);
    const std::shared_ptr<Texture>& GetTexture() const;

    void SetColor(const glm::vec4& color);
    const glm::vec4& GetColor() const;
    glm::vec4& GetColor();

    void SetSubTexture(const std::shared_ptr<SubTexture2D>& subTexture);
    const std::shared_ptr<SubTexture2D>& GetSubTexture() const;

    [[nodiscard]] bool GetFlipX() const noexcept;
    void SetFlipX(bool flip) noexcept;

    [[nodiscard]] bool GetFlipY() const noexcept;
    void SetFlipY(bool flip) noexcept;

    BillboardMode GetBillboardMode() const;
    void SetBillboardMode(BillboardMode mode);

    float GetAlphaCutoff() const;
    void SetAlphaCutoff(float cutoff);

    bool GetCastShadows() const;
    void SetCastShadows(bool castShadows);

    bool GetReceiveLighting() const;
    void SetReceiveLighting(bool receiveLighting);

    float GetEmissive() const;
    void SetEmissive(float emissive);

    float GetWindSwayWeight() const;
    void SetWindSwayWeight(float weight);

    float GetWindPhaseOffset() const;
    void SetWindPhaseOffset(float offset);

    // Ash Dissolve, Hit-Flash & Canopy Occlusion Silhouette
    // Presets are encoded as negative float modes (-1.0f .. -4.0f) or legacy 0.0f .. 3.0f,
    // while custom 24-bit RGB values are encoded as positive floats in [1000.0f, 16777215.0f + 1000.0f]
    // or negative floats (-1.0f .. -4.0f) for presets.
    // To fit exactly within IEEE-754 24-bit mantissa [0, 16777215]:
    // Presets: -1.0f (PureWhite), -2.0f (CrimsonImpact), -3.0f (SpectralBlue), -4.0f (DivineGold)
    // Custom: raw 24-bit integer packed as float in [0.0f, 16777215.0f]
    enum class FlashMode : int32_t {
        PureWhite = -1,
        Crimson = -2,
        CrimsonImpact = -2,
        SpectralBlue = -3,
        DivineGold = -4,
        Custom = 0
    };

    float GetDissolveAmount() const;
    void SetDissolveAmount(float amount);

    float GetDissolveEdgeWidth() const;
    void SetDissolveEdgeWidth(float width);

    float GetFlashAmount() const;
    void SetFlashAmount(float amount);

    float GetFlashColorMode() const;
    void SetFlashColorMode(float mode);
    void SetFlashMode(FlashMode mode);

    void SetFlashColor(const glm::vec3& rgb);
    [[nodiscard]] glm::vec3 GetFlashColor() const;

    bool GetRenderSilhouette() const;
    void SetRenderSilhouette(bool render);

    const glm::vec4& GetSilhouetteColor() const;
    void SetSilhouetteColor(const glm::vec4& color);

    [[nodiscard]] glm::vec4 GetCutoutFX() const noexcept;

    void ResetCombatFX() noexcept;

    void OnPoolAcquire() override;
    void OnPoolRelease() override;

private:
    std::shared_ptr<Texture> m_Texture = nullptr;
    std::shared_ptr<SubTexture2D> m_SubTexture = nullptr;
    glm::vec4 m_Color{ 1.0f, 1.0f, 1.0f, 1.0f };
    BillboardMode m_BillboardMode = BillboardMode::ViewPlane;
    float m_AlphaCutoff = 0.15f;
    bool m_CastShadows = true;
    bool m_ReceiveLighting = true;
    float m_Emissive = 0.0f;
    float m_WindSwayWeight = 0.0f;
    float m_WindPhaseOffset = 0.0f;
    float m_DissolveAmount = 0.0f;
    float m_DissolveEdgeWidth = 0.08f;
    float m_FlashAmount = 0.0f;
    float m_FlashColorMode = 0.0f;
    bool m_RenderSilhouette = false;
    glm::vec4 m_SilhouetteColor{ 0.25f, 0.35f, 0.85f, 0.28f };
    bool m_FlipX = false;
    bool m_FlipY = false;
};
} // namespace Engine

#endif // RENDERER_SPRITERENDERER_H
