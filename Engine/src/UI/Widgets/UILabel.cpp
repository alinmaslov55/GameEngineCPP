#include "Engine/UI/Widgets/UILabel.h"
#include "Engine/Utils/Logger.h"

#include <cmath>

namespace Engine {

UILabel::UILabel(const std::string& str, const std::shared_ptr<Font>& f, const UIRectTransform& rect, const glm::vec4& col)
    : text(str), font(f), rectTransform(rect), useRectTransform(true), color(col) {
    ENGINE_CORE_DEBUG("UILabel created (rect) with text '{}' (hasFont={})", str, static_cast<bool>(f));
}

UILabel::UILabel(const std::string& str, const std::shared_ptr<Font>& f, const glm::vec2& pos)
    : text(str), font(f), position(pos), useRectTransform(false) {
    rectTransform.Anchor = UIAnchor::BottomLeft;
    rectTransform.Pivot = { 0.0f, 0.0f };
    rectTransform.AnchoredOffset = pos;
    ENGINE_CORE_DEBUG("UILabel created with text '{}' at ({:.1f}, {:.1f})", str, pos.x, pos.y);
}

const TextLayoutResult& UILabel::GetOrComputeLayout(const glm::vec2& startPos,
                                                    float effectiveScale,
                                                    float maxWrap) const {
    if (!font) {
        ENGINE_CORE_ERROR("UILabel::GetOrComputeLayout failed: null Font for text '{}'", text);
        return m_CachedLayout;
    }
    if (!std::isfinite(startPos.x) || !std::isfinite(startPos.y) ||
        !std::isfinite(effectiveScale) || effectiveScale <= 0.0f || !std::isfinite(maxWrap)) {
        ENGINE_CORE_WARN("UILabel::GetOrComputeLayout received invalid params (start=({}, {}), scale={}, wrap={})",
                         startPos.x, startPos.y, effectiveScale, maxWrap);
    }
    if (!m_LayoutValid ||
        m_CachedFont != font.get() ||
        m_CachedScale != effectiveScale ||
        m_CachedWrapWidth != maxWrap ||
        m_CachedAlignment != alignment ||
        m_CachedStartPos != startPos ||
        m_CachedText != text) {
        m_CachedLayout = font->ComputeLayout(text, startPos, effectiveScale, maxWrap, alignment);
        m_CachedText = text;
        m_CachedFont = font.get();
        m_CachedStartPos = startPos;
        m_CachedScale = effectiveScale;
        m_CachedWrapWidth = maxWrap;
        m_CachedAlignment = alignment;
        m_LayoutValid = true;
        ++m_LayoutRebuildCount;
        ENGINE_CORE_TRACE("UILabel: Rebuilt layout (rebuilds={}, glyphs={}, lines={})",
                          m_LayoutRebuildCount, m_CachedLayout.glyphs.size(), m_CachedLayout.lineCount);
    }
    return m_CachedLayout;
}

uint32_t UILabel::GetLayoutRebuildCount() const noexcept {
    return m_LayoutRebuildCount;
}

} // namespace Engine
