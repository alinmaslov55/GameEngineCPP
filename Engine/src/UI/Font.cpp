#include "Engine/UI/Font.h"
#include "Engine/Core/Assets/ResourceManager.h"
#include "Engine/Utils/Logger.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace Engine {

namespace {

inline std::string_view Trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
        s.remove_prefix(1);
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
        s.remove_suffix(1);
    }
    return s;
}

inline bool FindKeyValue(std::string_view line, std::string_view key, std::string& outValue) {
    size_t pos = line.find(key);
    if (pos == std::string_view::npos) return false;
    pos += key.length();
    if (pos >= line.length()) return false;

    if (line[pos] == '"') {
        pos++;
        size_t end = line.find('"', pos);
        if (end == std::string_view::npos) return false;
        outValue = std::string(line.substr(pos, end - pos));
    } else {
        size_t end = pos;
        while (end < line.length() && !std::isspace(static_cast<unsigned char>(line[end]))) {
            end++;
        }
        outValue = std::string(line.substr(pos, end - pos));
    }
    return true;
}

inline bool FindKeyInt(std::string_view line, std::string_view key, int& outValue) {
    std::string valStr;
    if (FindKeyValue(line, key, valStr)) {
        try {
            outValue = std::stoi(valStr);
            return true;
        } catch (...) {}
    }
    return false;
}

inline bool FindKeyFloat(std::string_view line, std::string_view key, float& outValue) {
    std::string valStr;
    if (FindKeyValue(line, key, valStr)) {
        try {
            outValue = std::stof(valStr);
            return std::isfinite(outValue);
        } catch (...) {}
    }
    return false;
}

inline uint32_t DecodeNextUTF8(std::string_view text, size_t& index) noexcept {
    if (index >= text.size()) {
        return 0;
    }
    const uint8_t b0 = static_cast<uint8_t>(text[index]);
    if (b0 < 0x80u) {
        ++index;
        return b0;
    }
    if ((b0 & 0xE0u) == 0xC0u) {
        if (b0 >= 0xC2u && index + 1 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[index + 1]);
            if ((b1 & 0xC0u) == 0x80u) {
                index += 2;
                return (static_cast<uint32_t>(b0 & 0x1Fu) << 6) |
                       static_cast<uint32_t>(b1 & 0x3Fu);
            }
        }
    } else if ((b0 & 0xF0u) == 0xE0u) {
        if (index + 2 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[index + 1]);
            const uint8_t b2 = static_cast<uint8_t>(text[index + 2]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u) {
                const uint32_t cp = (static_cast<uint32_t>(b0 & 0x0Fu) << 12) |
                                    (static_cast<uint32_t>(b1 & 0x3Fu) << 6) |
                                    static_cast<uint32_t>(b2 & 0x3Fu);
                if (cp >= 0x800u && !(cp >= 0xD800u && cp <= 0xDFFFu)) {
                    index += 3;
                    return cp;
                }
            }
        }
    } else if ((b0 & 0xF8u) == 0xF0u) {
        if (b0 <= 0xF4u && index + 3 < text.size()) {
            const uint8_t b1 = static_cast<uint8_t>(text[index + 1]);
            const uint8_t b2 = static_cast<uint8_t>(text[index + 2]);
            const uint8_t b3 = static_cast<uint8_t>(text[index + 3]);
            if ((b1 & 0xC0u) == 0x80u && (b2 & 0xC0u) == 0x80u && (b3 & 0xC0u) == 0x80u) {
                const uint32_t cp = (static_cast<uint32_t>(b0 & 0x07u) << 18) |
                                    (static_cast<uint32_t>(b1 & 0x3Fu) << 12) |
                                    (static_cast<uint32_t>(b2 & 0x3Fu) << 6) |
                                    static_cast<uint32_t>(b3 & 0x3Fu);
                if (cp >= 0x10000u && cp <= 0x10FFFFu) {
                    index += 4;
                    return cp;
                }
            }
        }
    }
    ++index;
    return 0xFFFDu;
}

inline bool IsAsciiSpaceOrTab(char c) noexcept {
    return c == ' ' || c == '\t';
}

std::mutex s_DefaultFontMutex;
std::weak_ptr<Font> s_DefaultFontCache;

constexpr std::array<std::array<uint8_t, 8>, 95> kAscii8x8 = {{
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00}, // ' ' (32)
    {0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00}, // '!'
    {0x6C,0x6C,0x24,0x00,0x00,0x00,0x00,0x00}, // '"'
    {0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0x00}, // '#'
    {0x18,0x3E,0x60,0x3C,0x06,0x7C,0x18,0x00}, // '$'
    {0x00,0xC6,0xCC,0x18,0x30,0x66,0xC6,0x00}, // '%'
    {0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0x00}, // '&'
    {0x18,0x18,0x30,0x00,0x00,0x00,0x00,0x00}, // '''
    {0x0C,0x18,0x30,0x30,0x30,0x18,0x0C,0x00}, // '('
    {0x30,0x18,0x0C,0x0C,0x0C,0x18,0x30,0x00}, // ')'
    {0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00}, // '*'
    {0x00,0x18,0x18,0x7E,0x18,0x18,0x00,0x00}, // '+'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x30}, // ','
    {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}, // '-'
    {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}, // '.'
    {0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0x00}, // '/'
    {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}, // '0'
    {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}, // '1'
    {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}, // '2'
    {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}, // '3'
    {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}, // '4'
    {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}, // '5'
    {0x1C,0x30,0x60,0x7C,0x66,0x66,0x3C,0x00}, // '6'
    {0x7E,0x06,0x0C,0x18,0x30,0x30,0x30,0x00}, // '7'
    {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}, // '8'
    {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}, // '9'
    {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}, // ':'
    {0x00,0x18,0x18,0x00,0x18,0x18,0x30,0x00}, // ';'
    {0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x00}, // '<'
    {0x00,0x00,0x7E,0x00,0x7E,0x00,0x00,0x00}, // '='
    {0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x00}, // '>'
    {0x3C,0x66,0x0C,0x18,0x18,0x00,0x18,0x00}, // '?'
    {0x3C,0x66,0x6E,0x6A,0x6E,0x60,0x3C,0x00}, // '@'
    {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}, // 'A'
    {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}, // 'B'
    {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}, // 'C'
    {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}, // 'D'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x7E,0x00}, // 'E'
    {0x7E,0x60,0x60,0x7C,0x60,0x60,0x60,0x00}, // 'F'
    {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}, // 'G'
    {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}, // 'H'
    {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 'I'
    {0x1E,0x0C,0x0C,0x0C,0x6C,0x6C,0x38,0x00}, // 'J'
    {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}, // 'K'
    {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}, // 'L'
    {0xC6,0xEE,0xFE,0xD6,0xC6,0xC6,0xC6,0x00}, // 'M'
    {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}, // 'N'
    {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 'O'
    {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}, // 'P'
    {0x3C,0x66,0x66,0x66,0x6A,0x6C,0x36,0x00}, // 'Q'
    {0x7C,0x66,0x66,0x7C,0x6C,0x66,0x66,0x00}, // 'R'
    {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}, // 'S'
    {0x7E,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // 'T'
    {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}, // 'U'
    {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}, // 'V'
    {0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0x00}, // 'W'
    {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}, // 'X'
    {0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x00}, // 'Y'
    {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}, // 'Z'
    {0x3C,0x30,0x30,0x30,0x30,0x30,0x3C,0x00}, // '['
    {0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0x00}, // '\'
    {0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0x00}, // ']'
    {0x18,0x3C,0x66,0x00,0x00,0x00,0x00,0x00}, // '^'
    {0x00,0x00,0x00,0x00,0x00,0x00,0xFE,0x00}, // '_'
    {0x30,0x18,0x0C,0x00,0x00,0x00,0x00,0x00}, // '`'
    {0x00,0x00,0x3C,0x06,0x3E,0x66,0x3E,0x00}, // 'a'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x7C,0x00}, // 'b'
    {0x00,0x00,0x3C,0x66,0x60,0x66,0x3C,0x00}, // 'c'
    {0x06,0x06,0x3E,0x66,0x66,0x66,0x3E,0x00}, // 'd'
    {0x00,0x00,0x3C,0x66,0x7E,0x60,0x3C,0x00}, // 'e'
    {0x1C,0x36,0x30,0x7C,0x30,0x30,0x30,0x00}, // 'f'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x7C}, // 'g'
    {0x60,0x60,0x7C,0x66,0x66,0x66,0x66,0x00}, // 'h'
    {0x18,0x00,0x38,0x18,0x18,0x18,0x3C,0x00}, // 'i'
    {0x0C,0x00,0x1C,0x0C,0x0C,0x6C,0x6C,0x38}, // 'j'
    {0x60,0x60,0x66,0x6C,0x78,0x6C,0x66,0x00}, // 'k'
    {0x38,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}, // 'l'
    {0x00,0x00,0xEC,0xFE,0xD6,0xC6,0xC6,0x00}, // 'm'
    {0x00,0x00,0x7C,0x66,0x66,0x66,0x66,0x00}, // 'n'
    {0x00,0x00,0x3C,0x66,0x66,0x66,0x3C,0x00}, // 'o'
    {0x00,0x00,0x7C,0x66,0x66,0x7C,0x60,0x60}, // 'p'
    {0x00,0x00,0x3E,0x66,0x66,0x3E,0x06,0x06}, // 'q'
    {0x00,0x00,0x6E,0x72,0x60,0x60,0x60,0x00}, // 'r'
    {0x00,0x00,0x3E,0x60,0x3C,0x06,0x7C,0x00}, // 's'
    {0x30,0x30,0x7C,0x30,0x30,0x36,0x1C,0x00}, // 't'
    {0x00,0x00,0x66,0x66,0x66,0x66,0x3E,0x00}, // 'u'
    {0x00,0x00,0x66,0x66,0x66,0x3C,0x18,0x00}, // 'v'
    {0x00,0x00,0xC6,0xC6,0xD6,0xFE,0x6C,0x00}, // 'w'
    {0x00,0x00,0x66,0x3C,0x18,0x3C,0x66,0x00}, // 'x'
    {0x00,0x00,0x66,0x66,0x66,0x3E,0x06,0x7C}, // 'y'
    {0x00,0x00,0x7E,0x0C,0x18,0x30,0x7E,0x00}, // 'z'
    {0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0x00}, // '{'
    {0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x00}, // '|'
    {0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0x00}, // '}'
    {0x76,0xDC,0x00,0x00,0x00,0x00,0x00,0x00}  // '~' (126)
}};

std::shared_ptr<Font> BuildEmbeddedFallbackFont() {
    ENGINE_CORE_TRACE_FUNC();
    constexpr uint32_t kCols = 16u;
    constexpr uint32_t kRows = 6u;
    constexpr uint32_t kCell = 8u;
    constexpr uint32_t kTexW = kCols * kCell; // 128
    constexpr uint32_t kTexH = kRows * kCell; // 48

    std::vector<uint8_t> rgba(kTexW * kTexH * 4u, 0u);
    for (uint32_t idx = 0; idx < kAscii8x8.size(); ++idx) {
        const uint32_t col = idx % kCols;
        const uint32_t row = idx / kCols;
        const auto& glyph = kAscii8x8[idx];
        for (uint32_t y = 0; y < kCell; ++y) {
            const uint8_t bits = glyph[y];
            const uint32_t texY = (kTexH - 1u) - (row * kCell + y);
            for (uint32_t x = 0; x < kCell; ++x) {
                if ((bits & (0x80u >> x)) != 0u) {
                    const uint32_t texX = col * kCell + x;
                    const size_t p = (static_cast<size_t>(texY) * kTexW + texX) * 4u;
                    rgba[p + 0] = 255u;
                    rgba[p + 1] = 255u;
                    rgba[p + 2] = 255u;
                    rgba[p + 3] = 255u;
                }
            }
        }
    }

    auto atlas = std::make_shared<Texture>(kTexW, kTexH, rgba.data(), /*linearFilter=*/false);
    auto font = std::make_shared<Font>();
    font->atlasTexture = atlas;
    font->SetLineHeight(24.0f);
    font->SetBase(19.0f);

    for (uint32_t idx = 0; idx < kAscii8x8.size(); ++idx) {
        const uint32_t code = 32u + idx;
        const uint32_t col = idx % kCols;
        const uint32_t row = idx / kCols;
        const float uMin = static_cast<float>(col * kCell) / static_cast<float>(kTexW);
        const float uMax = static_cast<float>((col + 1u) * kCell) / static_cast<float>(kTexW);
        const float vMin = 1.0f - static_cast<float>((row + 1u) * kCell) / static_cast<float>(kTexH);
        const float vMax = 1.0f - static_cast<float>(row * kCell) / static_cast<float>(kTexH);

        Character ch;
        ch.size = (code == 32u) ? glm::vec2(0.0f, 0.0f) : glm::vec2(14.0f, 16.0f);
        ch.bearing = { 0.0f, 17.0f };
        ch.advance = (code == 32u) ? 8.0f : 14.0f;
        ch.subTexture = std::make_shared<SubTexture2D>(atlas, glm::vec2(uMin, vMin), glm::vec2(uMax, vMax));
        font->AddCharacter(code, ch);
    }
    ENGINE_CORE_INFO("Font: Built embedded 8x8 ASCII fallback font ({}x{} atlas, {} glyphs)",
                     kTexW, kTexH, kAscii8x8.size());
    return font;
}

} // namespace

void Font::AddCharacter(char c, const Character& characterData) {
    AddCharacter(static_cast<uint32_t>(static_cast<uint8_t>(c)), characterData);
}

void Font::AddCharacter(uint32_t codepoint, const Character& characterData) {
    if (codepoint < 256) {
        m_AsciiTable[codepoint] = characterData;
        m_HasAsciiChar[codepoint] = true;
        m_Characters[static_cast<char>(codepoint)] = characterData;
    } else {
        m_ExtendedCharacters[codepoint] = characterData;
    }
}

const Character& Font::GetCharacter(char c) const {
    return GetCharacter(static_cast<uint32_t>(static_cast<uint8_t>(c)));
}

const Character& Font::GetCharacter(uint32_t codepoint) const {
    if (codepoint < 256) {
        if (m_HasAsciiChar[codepoint]) {
            return m_AsciiTable[codepoint];
        }
    } else {
        auto it = m_ExtendedCharacters.find(codepoint);
        if (it != m_ExtendedCharacters.end()) {
            return it->second;
        }
    }

    // Silent fallback to '?' if present, avoiding disk flushes from log warnings
    const auto qIdx = static_cast<uint8_t>('?');
    if (m_HasAsciiChar[qIdx]) {
        return m_AsciiTable[qIdx];
    }

    static const Character s_EmptyCharacter{};
    return s_EmptyCharacter;
}

const std::unordered_map<char, Character>& Font::GetCharacters() const {
    return m_Characters;
}

void Font::AddKerning(uint32_t firstCodepoint, uint32_t secondCodepoint, float amount) {
    const uint64_t key = (static_cast<uint64_t>(firstCodepoint) << 32) | static_cast<uint64_t>(secondCodepoint);
    m_KerningTable[key] = amount;
}

float Font::GetKerning(uint32_t firstCodepoint, uint32_t secondCodepoint) const noexcept {
    const uint64_t key = (static_cast<uint64_t>(firstCodepoint) << 32) | static_cast<uint64_t>(secondCodepoint);
    auto it = m_KerningTable.find(key);
    return (it != m_KerningTable.end()) ? it->second : 0.0f;
}

const std::string& Font::GetFilepath() const noexcept {
    return m_Filepath;
}

void Font::SetFilepath(std::string_view path) {
    m_Filepath = path;
}

float Font::GetLineHeight() const noexcept {
    return m_LineHeight;
}

void Font::SetLineHeight(float lineHeight) noexcept {
    m_LineHeight = lineHeight;
}

float Font::GetBase() const noexcept {
    return m_Base;
}

void Font::SetBase(float base) noexcept {
    m_Base = base;
}

std::shared_ptr<Font> Font::LoadBMFont(const std::string& fntFilepath) {
    ENGINE_CORE_TRACE_FUNC();
    if (fntFilepath.empty()) {
        ENGINE_CORE_ERROR("Font::LoadBMFont failed: empty filepath");
        return nullptr;
    }
    std::ifstream stream(fntFilepath);
    if (!stream.is_open()) {
        ENGINE_CORE_ERROR("Font::LoadBMFont failed to open file: '{}'", fntFilepath);
        return nullptr;
    }

    std::stringstream buffer;
    buffer << stream.rdbuf();
    const std::string content = buffer.str();

    // Check for page image filename
    std::string pageFile;
    std::istringstream lineStream(content);
    std::string line;
    while (std::getline(lineStream, line)) {
        std::string_view sv = Trim(line);
        if (sv.starts_with("page")) {
            FindKeyValue(sv, "file=", pageFile);
            break;
        }
    }

    std::shared_ptr<Texture> atlas = nullptr;
    if (!pageFile.empty()) {
        std::filesystem::path fntPath(fntFilepath);
        std::filesystem::path texPath = fntPath.parent_path() / pageFile;
        atlas = ResourceManager::LoadTexture(texPath.string());
        if (!atlas) {
            ENGINE_CORE_WARN("Font::LoadBMFont: Failed to load atlas texture '{}' for font '{}'",
                             texPath.string(), fntFilepath);
        }
    } else {
        ENGINE_CORE_WARN("Font::LoadBMFont: No 'page file=' entry found in '{}'", fntFilepath);
    }

    auto font = LoadBMFontFromMemory(content, atlas);
    if (font) {
        font->SetFilepath(fntFilepath);
        ENGINE_CORE_INFO("Font::LoadBMFont: Loaded '{}' (lineHeight={:.1f}, base={:.1f}, atlas='{}')",
                         fntFilepath, font->GetLineHeight(), font->GetBase(),
                         pageFile.empty() ? "<none>" : pageFile.c_str());
    }
    return font;
}

std::shared_ptr<Font> Font::LoadBMFontFromMemory(std::string_view fntContent,
                                                 const std::shared_ptr<Texture>& atlasTexture) {
    ENGINE_CORE_TRACE_FUNC();
    if (fntContent.empty()) {
        ENGINE_CORE_WARN("Font::LoadBMFontFromMemory received empty BMFont content");
    }
    if (!atlasTexture) {
        ENGINE_CORE_DEBUG("Font::LoadBMFontFromMemory: Parsing BMFont without atlas texture");
    }
    auto font = std::make_shared<Font>();
    font->atlasTexture = atlasTexture;

    std::istringstream stream{ std::string(fntContent) };
    std::string line;

    while (std::getline(stream, line)) {
        std::string_view sv = Trim(line);
        if (sv.empty()) continue;

        if (sv.starts_with("common")) {
            int lineHeight = 32, base = 26, scaleW = 512, scaleH = 512;
            if (FindKeyInt(sv, "lineHeight=", lineHeight) && lineHeight > 0) font->m_LineHeight = static_cast<float>(lineHeight);
            if (FindKeyInt(sv, "base=", base) && base >= 0)                  font->m_Base = static_cast<float>(base);
            if (FindKeyInt(sv, "scaleW=", scaleW) && scaleW > 0)             font->m_ScaleW = static_cast<float>(scaleW);
            if (FindKeyInt(sv, "scaleH=", scaleH) && scaleH > 0)             font->m_ScaleH = static_cast<float>(scaleH);
        } else if (sv.starts_with("char ")) {
            int id = 0, x = 0, y = 0, width = 0, height = 0, xoffset = 0, yoffset = 0, xadvance = 0;
            if (!FindKeyInt(sv, "id=", id) || id < 0 ||
                !FindKeyInt(sv, "x=", x) || x < 0 ||
                !FindKeyInt(sv, "y=", y) || y < 0 ||
                !FindKeyInt(sv, "width=", width) || width < 0 ||
                !FindKeyInt(sv, "height=", height) || height < 0 ||
                !FindKeyInt(sv, "xadvance=", xadvance) || xadvance < 0) {
                ENGINE_CORE_WARN("Font::LoadBMFontFromMemory: Skipping malformed char line '{}'", sv);
                continue;
            }
            FindKeyInt(sv, "xoffset=", xoffset);
            FindKeyInt(sv, "yoffset=", yoffset);

            if (font->m_ScaleW > 0.0f && font->m_ScaleH > 0.0f) {
                const uint64_t xEnd = static_cast<uint64_t>(x) + static_cast<uint64_t>(width);
                const uint64_t yEnd = static_cast<uint64_t>(y) + static_cast<uint64_t>(height);
                if (static_cast<float>(xEnd) > font->m_ScaleW ||
                    static_cast<float>(yEnd) > font->m_ScaleH) {
                    ENGINE_CORE_WARN("Font::LoadBMFontFromMemory: Skipping out-of-bounds glyph id={} ({}..{}, {}..{}) for atlas {}x{}",
                                     id, x, xEnd, y, yEnd, font->m_ScaleW, font->m_ScaleH);
                    continue;
                }
            }

            Character ch;
            ch.size = { static_cast<float>(width), static_cast<float>(height) };
            ch.bearing = { static_cast<float>(xoffset), font->m_Base - static_cast<float>(yoffset) };
            ch.advance = static_cast<float>(xadvance);

            if (font->m_ScaleW > 0.0f && font->m_ScaleH > 0.0f) {
                const float uMin = static_cast<float>(x) / font->m_ScaleW;
                const float uMax = static_cast<float>(x + width) / font->m_ScaleW;
                const float vMin = 1.0f - static_cast<float>(y + height) / font->m_ScaleH;
                const float vMax = 1.0f - static_cast<float>(y) / font->m_ScaleH;
                ch.subTexture = std::make_shared<SubTexture2D>(font->atlasTexture,
                                                              glm::vec2(uMin, vMin),
                                                              glm::vec2(uMax, vMax));
            }

            font->AddCharacter(static_cast<uint32_t>(id), ch);
        } else if (sv.starts_with("kerning ")) {
            int first = 0, second = 0;
            float amount = 0.0f;
            if (!FindKeyInt(sv, "first=", first) || first < 0) continue;
            if (!FindKeyInt(sv, "second=", second) || second < 0) continue;
            if (!FindKeyFloat(sv, "amount=", amount)) continue;
            font->AddKerning(static_cast<uint32_t>(first), static_cast<uint32_t>(second), amount);
        }
    }

    ENGINE_CORE_DEBUG("Font::LoadBMFontFromMemory: Parsed {} glyphs and {} kerning pairs (atlas {}x{})",
                      font->m_Characters.size() + font->m_ExtendedCharacters.size(),
                      font->m_KerningTable.size(),
                      font->m_ScaleW, font->m_ScaleH);
    return font;
}

TextLayoutResult Font::ComputeLayout(std::string_view utf8Text,
                                     const glm::vec2& startPos,
                                     float scale,
                                     float maxWrapWidth,
                                     TextAlignH alignment) const {
    TextLayoutResult result;
    if (!std::isfinite(startPos.x) || !std::isfinite(startPos.y) ||
        !std::isfinite(scale) || scale <= 0.0f || !std::isfinite(maxWrapWidth)) {
        ENGINE_CORE_WARN("Font::ComputeLayout ignored invalid layout params (start=({}, {}), scale={}, wrap={})",
                         startPos.x, startPos.y, scale, maxWrapWidth);
        return result;
    }
    if (utf8Text.empty()) {
        return result;
    }

    struct GlyphItem {
        uint32_t codepoint = 0;
        Character ch;
        float localX = 0.0f; // offset from start of line
    };

    struct Line {
        std::vector<GlyphItem> glyphs;
        float width = 0.0f;
    };

    std::vector<Line> lines;
    Line currentLine;
    float currentCursorX = 0.0f;
    float lastVisibleEndX = 0.0f;
    uint32_t prevCodepoint = 0;

    // Helper to finish current line (trimming trailing whitespace from line width)
    auto finishLine = [&]() {
        currentLine.width = currentLine.glyphs.empty() ? 0.0f : lastVisibleEndX;
        lines.push_back(std::move(currentLine));
        currentLine = Line{};
        currentCursorX = 0.0f;
        lastVisibleEndX = 0.0f;
        prevCodepoint = 0;
    };

    // Helper to measure token width (with UTF-8 decoding and kerning)
    auto measureWord = [&](std::string_view word, uint32_t startPrevCode) -> float {
        float w = 0.0f;
        uint32_t pCode = startPrevCode;
        size_t wi = 0;
        while (wi < word.size()) {
            const uint32_t code = DecodeNextUTF8(word, wi);
            if (pCode != 0) {
                w += GetKerning(pCode, code) * scale;
            }
            w += GetCharacter(code).advance * scale;
            pCode = code;
        }
        return w;
    };

    size_t i = 0;
    while (i < utf8Text.size()) {
        const char c = utf8Text[i];
        if (c == '\r') {
            i++;
            continue;
        }

        if (c == '\n') {
            finishLine();
            i++;
            continue;
        }

        if (IsAsciiSpaceOrTab(c)) {
            const uint32_t code = static_cast<uint32_t>(static_cast<uint8_t>(c));
            if (prevCodepoint != 0) {
                currentCursorX += GetKerning(prevCodepoint, code) * scale;
            }
            const auto& ch = GetCharacter(code);
            currentCursorX += (ch.advance > 0.0f ? ch.advance : 8.0f) * scale;
            prevCodepoint = code;
            i++;
            continue;
        }

        // Extract word (up to next ASCII space/tab/newline)
        const size_t wordStart = i;
        while (i < utf8Text.size() && !IsAsciiSpaceOrTab(utf8Text[i]) && utf8Text[i] != '\n' && utf8Text[i] != '\r') {
            i++;
        }
        const std::string_view word = utf8Text.substr(wordStart, i - wordStart);
        const float wordWidth = measureWord(word, prevCodepoint);

        // Word-wrap check: if adding word exceeds maxWrapWidth, and currentLine has characters
        if (maxWrapWidth > 0.0f && !currentLine.glyphs.empty() && (currentCursorX + wordWidth > maxWrapWidth)) {
            finishLine();
        }

        // Append decoded UTF-8 word glyphs to currentLine
        size_t wi = 0;
        while (wi < word.size()) {
            const uint32_t code = DecodeNextUTF8(word, wi);
            if (prevCodepoint != 0) {
                currentCursorX += GetKerning(prevCodepoint, code) * scale;
            }

            const auto& ch = GetCharacter(code);
            GlyphItem item;
            item.codepoint = code;
            item.ch = ch;
            item.localX = currentCursorX;
            currentLine.glyphs.push_back(item);

            currentCursorX += ch.advance * scale;
            lastVisibleEndX = currentCursorX;
            prevCodepoint = code;
        }
    }

    // Commit any trailing line (trimming trailing whitespace)
    if (!currentLine.glyphs.empty() || lines.empty()) {
        currentLine.width = currentLine.glyphs.empty() ? 0.0f : lastVisibleEndX;
        lines.push_back(std::move(currentLine));
    }

    result.lineCount = static_cast<uint32_t>(lines.size());

    // Calculate maximum line width
    float maxLineWidth = 0.0f;
    for (const auto& lineItem : lines) {
        if (lineItem.width > maxLineWidth) {
            maxLineWidth = lineItem.width;
        }
    }

    const float containerWidth = (maxWrapWidth > 0.0f) ? maxWrapWidth : maxLineWidth;
    const float scaledLineHeight = m_LineHeight * scale;
    result.bounds = { maxLineWidth, static_cast<float>(lines.size()) * scaledLineHeight };

    // Layout each glyph with alignment offset and multi-line baseline
    for (size_t lineIdx = 0; lineIdx < lines.size(); ++lineIdx) {
        const auto& lineItem = lines[lineIdx];

        float xOffset = 0.0f;
        if (alignment == TextAlignH::Center) {
            xOffset = std::max(0.0f, 0.5f * (containerWidth - lineItem.width));
        } else if (alignment == TextAlignH::Right) {
            xOffset = std::max(0.0f, containerWidth - lineItem.width);
        }

        const float baselineY = startPos.y - static_cast<float>(lineIdx) * scaledLineHeight;

        for (const auto& g : lineItem.glyphs) {
            GlyphLayout layout;
            layout.codepoint = g.codepoint;
            layout.size = g.ch.size * scale;
            layout.subTexture = g.ch.subTexture;

            const float glyphX = startPos.x + xOffset + g.localX + (g.ch.bearing.x * scale);
            const float glyphY = baselineY - ((g.ch.size.y - g.ch.bearing.y) * scale);
            layout.position = { glyphX, glyphY };

            result.glyphs.push_back(layout);
        }
    }

    return result;
}

glm::vec2 Font::MeasureText(std::string_view utf8Text, float scale, float maxWrapWidth) const {
    auto layout = ComputeLayout(utf8Text, glm::vec2(0.0f), scale, maxWrapWidth, TextAlignH::Left);
    return layout.bounds;
}

std::shared_ptr<Font> Font::GetDefault() {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard<std::mutex> lock(s_DefaultFontMutex);
    if (auto existing = s_DefaultFontCache.lock()) {
        if (!existing->atlasTexture || existing->atlasTexture->GetFilepath().empty() || existing->atlasTexture->IsLoaded()) {
            return existing;
        }
    }

    const std::string resolved = ResourceManager::ResolvePath("assets/fonts/ui_default.fnt");
    const std::string candidates[2] = { resolved, "Sandbox/assets/fonts/ui_default.fnt" };
    std::error_code ec;
    for (const auto& candidate : candidates) {
        if (!candidate.empty() && std::filesystem::exists(candidate, ec)) {
            if (auto loaded = LoadBMFont(candidate)) {
                s_DefaultFontCache = loaded;
                ENGINE_CORE_INFO("Font::GetDefault: Loaded default UI font from '{}'", candidate);
                return loaded;
            }
        }
    }

    ENGINE_CORE_WARN("Font::GetDefault: Default UI font asset not found; falling back to embedded ASCII font");
    auto fallback = BuildEmbeddedFallbackFont();
    s_DefaultFontCache = fallback;
    return fallback;
}

void Font::ClearDefaultCache() noexcept {
    ENGINE_CORE_TRACE_FUNC();
    std::lock_guard<std::mutex> lock(s_DefaultFontMutex);
    s_DefaultFontCache.reset();
    ENGINE_CORE_DEBUG("Font::ClearDefaultCache: Cleared cached default font");
}

} // namespace Engine
