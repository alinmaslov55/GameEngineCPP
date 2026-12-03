#include "Engine/Renderer/SpriteRenderer.h"
#include "Engine/Utils/Logger.h"

#include <algorithm>
#include <cmath>

namespace Engine {

void SpriteRenderer::SetTexture(const std::shared_ptr<Texture>& texture) {
    m_Texture = texture;
    ENGINE_CORE_DEBUG("SpriteRenderer: SetTexture ID {}", texture ? texture->GetRendererID() : 0);
}

const std::shared_ptr<Texture>& SpriteRenderer::GetTexture() const {
    return m_Texture;
}

void SpriteRenderer::SetColor(const glm::vec4& color) {
    m_Color = color;
    ENGINE_CORE_DEBUG("SpriteRenderer: SetColor ({:.2f}, {:.2f}, {:.2f}, {:.2f})", color.r, color.g, color.b, color.a);
}

const glm::vec4& SpriteRenderer::GetColor() const {
    return m_Color;
}

glm::vec4& SpriteRenderer::GetColor() {
    return m_Color;
}

void SpriteRenderer::SetSubTexture(const std::shared_ptr<SubTexture2D>& subTexture) {
    m_SubTexture = subTexture;
    ENGINE_CORE_DEBUG("SpriteRenderer: SetSubTexture {}", subTexture ? "assigned" : "nullptr");
}

const std::shared_ptr<SubTexture2D>& SpriteRenderer::GetSubTexture() const {
    return m_SubTexture;
}

bool SpriteRenderer::GetFlipX() const noexcept {
    return m_FlipX;
}

void SpriteRenderer::SetFlipX(bool flip) noexcept {
    m_FlipX = flip;
}

bool SpriteRenderer::GetFlipY() const noexcept {
    return m_FlipY;
}

void SpriteRenderer::SetFlipY(bool flip) noexcept {
    m_FlipY = flip;
}

SpriteRenderer::BillboardMode SpriteRenderer::GetBillboardMode() const {
    return m_BillboardMode;
}

void SpriteRenderer::SetBillboardMode(BillboardMode mode) {
    m_BillboardMode = mode;
    ENGINE_CORE_DEBUG("SpriteRenderer: SetBillboardMode {}", static_cast<int>(mode));
}

float SpriteRenderer::GetAlphaCutoff() const {
    return m_AlphaCutoff;
}

void SpriteRenderer::SetAlphaCutoff(float cutoff) {
    m_AlphaCutoff = std::clamp(cutoff, 0.0f, 1.0f);
    ENGINE_CORE_TRACE("SpriteRenderer: SetAlphaCutoff {:.2f}", m_AlphaCutoff);
}

bool SpriteRenderer::GetCastShadows() const {
    return m_CastShadows;
}

void SpriteRenderer::SetCastShadows(bool castShadows) {
    m_CastShadows = castShadows;
    ENGINE_CORE_TRACE("SpriteRenderer: SetCastShadows {}", castShadows);
}

bool SpriteRenderer::GetReceiveLighting() const {
    return m_ReceiveLighting;
}

void SpriteRenderer::SetReceiveLighting(bool receiveLighting) {
    m_ReceiveLighting = receiveLighting;
    ENGINE_CORE_TRACE("SpriteRenderer: SetReceiveLighting {}", receiveLighting);
}

float SpriteRenderer::GetEmissive() const {
    return m_Emissive;
}

void SpriteRenderer::SetEmissive(float emissive) {
    m_Emissive = std::clamp(emissive, 0.0f, 5.0f);
    ENGINE_CORE_TRACE("SpriteRenderer: SetEmissive {:.2f}", m_Emissive);
}

float SpriteRenderer::GetWindSwayWeight() const {
    return m_WindSwayWeight;
}

void SpriteRenderer::SetWindSwayWeight(float weight) {
    m_WindSwayWeight = std::clamp(weight, 0.0f, 2.0f);
}

float SpriteRenderer::GetWindPhaseOffset() const {
    return m_WindPhaseOffset;
}

void SpriteRenderer::SetWindPhaseOffset(float offset) {
    m_WindPhaseOffset = offset;
}

float SpriteRenderer::GetDissolveAmount() const {
    return m_DissolveAmount;
}

void SpriteRenderer::SetDissolveAmount(float amount) {
    m_DissolveAmount = std::clamp(amount, 0.0f, 1.0f);
}

float SpriteRenderer::GetDissolveEdgeWidth() const {
    return m_DissolveEdgeWidth;
}

void SpriteRenderer::SetDissolveEdgeWidth(float width) {
    m_DissolveEdgeWidth = std::clamp(width, 0.001f, 0.5f);
}

float SpriteRenderer::GetFlashAmount() const {
    return m_FlashAmount;
}

void SpriteRenderer::SetFlashAmount(float amount) {
    m_FlashAmount = std::clamp(amount, 0.0f, 1.0f);
}

float SpriteRenderer::GetFlashColorMode() const {
    return m_FlashColorMode;
}

void SpriteRenderer::SetFlashColorMode(float mode) {
    m_FlashColorMode = mode;
}

void SpriteRenderer::SetFlashMode(FlashMode mode) {
    m_FlashColorMode = static_cast<float>(mode);
}

void SpriteRenderer::SetFlashColor(const glm::vec3& rgb) {
    if (rgb == glm::vec3(1.0f, 1.0f, 1.0f)) {
        m_FlashColorMode = -1.0f;
    } else if (rgb == glm::vec3(1.0f, 0.15f, 0.15f)) {
        m_FlashColorMode = -2.0f;
    } else if (rgb == glm::vec3(0.35f, 0.75f, 1.5f)) {
        m_FlashColorMode = -3.0f;
    } else if (rgb == glm::vec3(1.5f, 1.2f, 0.25f)) {
        m_FlashColorMode = -4.0f;
    } else {
        const auto r = static_cast<uint32_t>(std::clamp(rgb.r, 0.0f, 1.0f) * 255.0f);
        const auto g = static_cast<uint32_t>(std::clamp(rgb.g, 0.0f, 1.0f) * 255.0f);
        const auto b = static_cast<uint32_t>(std::clamp(rgb.b, 0.0f, 1.0f) * 255.0f);
        const uint32_t packed = ((r << 16) | (g << 8) | b) & 0x00FFFFFFu;
        m_FlashColorMode = static_cast<float>(packed < 4u ? 4u : packed);
    }
}

glm::vec3 SpriteRenderer::GetFlashColor() const {
    if (!std::isfinite(m_FlashColorMode)) {
        return glm::vec3(1.0f, 1.0f, 1.0f);
    }
    // Negative presets (-1: Pure White, -2: Crimson, -3: Spectral Blue, -4: Divine Gold)
    if (m_FlashColorMode <= -0.5f) {
        const int32_t preset = static_cast<int32_t>(std::round(-m_FlashColorMode));
        if (preset == 1) return glm::vec3(1.0f, 1.0f, 1.0f);
        if (preset == 2) return glm::vec3(1.0f, 0.15f, 0.15f);
        if (preset == 3) return glm::vec3(0.35f, 0.75f, 1.5f);
        if (preset == 4) return glm::vec3(1.5f, 1.2f, 0.25f);
        return glm::vec3(1.0f, 1.0f, 1.0f);
    }
    // Legacy non-negative preset modes (0.0 .. 3.0), matching Batch2D.glsl getFlashTargetRGB
    if (m_FlashColorMode < 0.5f) return glm::vec3(1.0f, 1.0f, 1.0f);
    if (m_FlashColorMode < 1.5f) return glm::vec3(1.0f, 0.15f, 0.15f);
    if (m_FlashColorMode < 2.5f) return glm::vec3(0.35f, 0.75f, 1.5f);
    if (m_FlashColorMode < 3.5f) return glm::vec3(1.5f, 1.2f, 0.25f);

    // Exact 24-bit packed RGB [0, 16777215]
    const float clamped = std::clamp(m_FlashColorMode, 0.0f, 16777215.0f);
    const auto packed = static_cast<uint32_t>(std::round(clamped));
    const float r = static_cast<float>((packed >> 16) & 0xFF) / 255.0f;
    const float g = static_cast<float>((packed >> 8) & 0xFF) / 255.0f;
    const float b = static_cast<float>(packed & 0xFF) / 255.0f;
    return glm::vec3(r, g, b);
}

bool SpriteRenderer::GetRenderSilhouette() const {
    return m_RenderSilhouette;
}

void SpriteRenderer::SetRenderSilhouette(bool render) {
    m_RenderSilhouette = render;
}

const glm::vec4& SpriteRenderer::GetSilhouetteColor() const {
    return m_SilhouetteColor;
}

void SpriteRenderer::SetSilhouetteColor(const glm::vec4& color) {
    m_SilhouetteColor = color;
}

glm::vec4 SpriteRenderer::GetCutoutFX() const noexcept {
    return glm::vec4(m_DissolveAmount, m_FlashAmount, m_FlashColorMode, m_DissolveEdgeWidth);
}

void SpriteRenderer::ResetCombatFX() noexcept {
    m_DissolveAmount = 0.0f;
    m_DissolveEdgeWidth = 0.08f;
    m_FlashAmount = 0.0f;
    m_FlashColorMode = 0.0f;
    m_FlipX = false;
    m_FlipY = false;
    m_RenderSilhouette = false;
}

void SpriteRenderer::OnPoolAcquire() {
    ResetCombatFX();
}

void SpriteRenderer::OnPoolRelease() {
    ResetCombatFX();
}

} // namespace Engine
