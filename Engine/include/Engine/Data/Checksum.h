#ifndef DATA_CHECKSUM_H
#define DATA_CHECKSUM_H

#include <cstdint>
#include <string_view>

namespace Engine {

class Checksum {
public:
    [[nodiscard]] static uint32_t CRC32(std::string_view data) noexcept;
};

} // namespace Engine

#endif // DATA_CHECKSUM_H
