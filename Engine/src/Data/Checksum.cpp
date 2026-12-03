#include "Engine/Data/Checksum.h"

#include <array>
#include <cstddef>

namespace Engine {

uint32_t Checksum::CRC32(std::string_view data) noexcept {
    static constexpr auto table = []() constexpr {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (size_t j = 0; j < 8; ++j) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            t[i] = c;
        }
        return t;
    }();

    uint32_t crc = 0xFFFFFFFFu;
    for (char ch : data) {
        const uint8_t byte = static_cast<uint8_t>(ch);
        crc = table[(crc ^ byte) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

} // namespace Engine
