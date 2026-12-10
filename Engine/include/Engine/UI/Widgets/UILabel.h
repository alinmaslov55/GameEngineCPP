#ifndef UI_UILABEL_H
#define UI_UILABEL_H

#include "Engine/Scene/ECS/Component.h"
#include "Engine/UI/Font.h"
#include "Engine/UI/Widgets/UICanvas.h"
#include "Engine/Utils/Logger.h"
#include <string>
#include <memory>
#include <glm/glm.hpp>

namespace Engine {

class UILabel final : public Component {
public:
    std::string text = "";
    std::shared_ptr<Font> font = nullptr;

    UIRectTransform rectTransform;
    bool useRectTransform = false;
    
    glm::vec2 position = { 0.0f, 0.0f };
    float scale = 1.0f;
    glm::vec4 color = { 1.0f, 1.0f, 1.0f, 1.0f };

    TextAlignH alignment = TextAlignH::Left;
    TextAlignV alignmentV = TextAlignV::Top;
    float maxWrapWidth = 0.0f; // > 0 enables greedy word-wrapping in Reference Units
    bool dropShadow = true;
    glm::vec2 shadowOffset{ 2.0f, -2.0f };
    glm::vec4 shadowColor{ 0.04f, 0.02f, 0.06f, 0.85f };

    UILabel() = default;

    UILabel(const std::string& str, const std::shared_ptr<Font>& f, const UIRectTransform& rect, const glm::vec4& col = glm::vec4(1.0f));

    UILabel(const std::string& str, const std::shared_ptr<Font>& f, const glm::vec2& pos);

    [[nodiscard]] const TextLayoutResult& GetOrComputeLayout(const glm::vec2& startPos,
                                                             float effectiveScale,
                                                             float maxWrap) const;

    [[nodiscard]] uint32_t GetLayoutRebuildCount() const noexcept;

private:
    mutable TextLayoutResult m_CachedLayout;
    mutable std::string m_CachedText;
    mutable const Font* m_CachedFont = nullptr;
    mutable glm::vec2 m_CachedStartPos{ 0.0f };
    mutable float m_CachedScale = -1.0f;
    mutable float m_CachedWrapWidth = -1.0f;
    mutable TextAlignH m_CachedAlignment = TextAlignH::Left;
    mutable bool m_LayoutValid = false;
    mutable uint32_t m_LayoutRebuildCount = 0;
};

} // namespace Engine

#endif // UI_UILABEL_H

