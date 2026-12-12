#include "Scripts/Utils/SplitMixRng.h"

#include <Engine/Utils/Logger.h>

namespace Sandbox {

SplitMixRng::SplitMixRng(uint64_t seed) noexcept {
    Seed(seed);
}

void SplitMixRng::Seed(uint64_t seed) noexcept {
    if (seed == 0ULL) {
        ENGINE_TRACE("SplitMixRng::Seed(0): substituting non-zero default state");
        m_State = 0x9E3779B97F4A7C15ULL;
    } else {
        m_State = seed;
    }
}

uint64_t SplitMixRng::NextU64() noexcept {
    uint64_t z = (m_State += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

uint32_t SplitMixRng::NextU32() noexcept {
    return static_cast<uint32_t>(NextU64() >> 32);
}

float SplitMixRng::NextFloat01() noexcept {
    return static_cast<float>(NextU64() >> 40) / static_cast<float>(1u << 24);
}

uint64_t SplitMixRng::GetState() const noexcept {
    return m_State;
}

} // namespace Sandbox
