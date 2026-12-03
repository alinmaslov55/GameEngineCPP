#include "Engine/UI/Widgets/UILabel.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

UILabel::UILabel(const std::string& str, const std::shared_ptr<Font>& f, const UIRectTransform& rect, const glm::vec4& col)
    : text(str), font(f), rectTransform(rect), useRectTransform(true), color(col) {}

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
    }
    return m_CachedLayout;
}

uint32_t UILabel::GetLayoutRebuildCount() const noexcept {
    return m_LayoutRebuildCount;
}

} // namespace Engine
