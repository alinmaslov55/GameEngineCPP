#ifndef UI_FONT_H
#define UI_FONT_H

#include "Engine/Renderer/Textures/Texture.h"
#include "Engine/Renderer/Textures/SubTexture2D.h"
#include "Engine/Utils/Logger.h"
#include <glm/glm.hpp>
#include <unordered_map>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Engine {

enum class TextAlignH : uint8_t {
    Left = 0,
    Center = 1,
    Right = 2
};

enum class TextAlignV : uint8_t {
    Top = 0,
    Middle = 1,
    Bottom = 2
};

struct Character {
    std::shared_ptr<SubTexture2D> subTexture{nullptr};
    glm::vec2 size{0.0f};       // Width and height of the glyph
    glm::vec2 bearing{0.0f};    // Offset from baseline to left/top of glyph
    float advance{0.0f};        // Horizontal distance to the next character
};

struct GlyphLayout {
    uint32_t codepoint = 0;
    glm::vec2 position{ 0.0f }; // Screen coordinates (bottom-left of glyph quad)
    glm::vec2 size{ 0.0f };
    std::shared_ptr<SubTexture2D> subTexture{ nullptr };
};

struct TextLayoutResult {
    std::vector<GlyphLayout> glyphs;
    glm::vec2 bounds{ 0.0f }; // (totalWidth, totalHeight)
    uint32_t lineCount = 0;
};

class Font {
public:
    // The single atlas texture containing all characters
    std::shared_ptr<Texture> atlasTexture{nullptr};

    void AddCharacter(char c, const Character& characterData);

    void AddCharacter(uint32_t codepoint, const Character& characterData);

    const Character& GetCharacter(char c) const;

    const Character& GetCharacter(uint32_t codepoint) const;

    const std::unordered_map<char, Character>& GetCharacters() const;

    void AddKerning(uint32_t firstCodepoint, uint32_t secondCodepoint, float amount);

    [[nodiscard]] float GetKerning(uint32_t firstCodepoint, uint32_t secondCodepoint) const noexcept;

    [[nodiscard]] const std::string& GetFilepath() const noexcept;
    void SetFilepath(std::string_view path);

    [[nodiscard]] float GetLineHeight() const noexcept;
    void SetLineHeight(float lineHeight) noexcept;

    [[nodiscard]] float GetBase() const noexcept;
    void SetBase(float base) noexcept;

    [[nodiscard]] glm::vec2 MeasureText(std::string_view utf8Text, float scale, float maxWrapWidth = 0.0f) const;

    [[nodiscard]] TextLayoutResult ComputeLayout(std::string_view utf8Text,
                                                 const glm::vec2& startPos,
                                                 float scale,
                                                 float maxWrapWidth = 0.0f,
                                                 TextAlignH alignment = TextAlignH::Left) const;

    // Parses AngelCode BMFont text (.fnt) format (`info`, `common`, `page`, `char id=...`, `kerning first=...`)
    static std::shared_ptr<Font> LoadBMFont(const std::string& fntFilepath);
    static std::shared_ptr<Font> LoadBMFontFromMemory(std::string_view fntContent,
                                                      const std::shared_ptr<Texture>& atlasTexture = nullptr);

    // Returns cached default UI font (Sandbox/assets/fonts/ui_default.fnt with embedded 8x8 ASCII fallback)
    [[nodiscard]] static std::shared_ptr<Font> GetDefault();
    static void ClearDefaultCache() noexcept;

private:
    std::string m_Filepath;
    float m_LineHeight = 32.0f;
    float m_Base = 26.0f;
    float m_ScaleW = 512.0f;
    float m_ScaleH = 512.0f;

    std::unordered_map<char, Character> m_Characters;
    std::unordered_map<uint32_t, Character> m_ExtendedCharacters;
    std::array<Character, 256> m_AsciiTable{};
    std::array<bool, 256> m_HasAsciiChar{ false };
    std::unordered_map<uint64_t, float> m_KerningTable;
};

} // namespace Engine

#endif // UI_FONT_H
