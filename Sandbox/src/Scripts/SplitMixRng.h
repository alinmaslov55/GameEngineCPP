#ifndef SANDBOX_SPLITMIX_RNG_H
#define SANDBOX_SPLITMIX_RNG_H

#include <cstdint>

namespace Sandbox {

/// @brief Deterministic SplitMix64 PRNG seeded from the active run seed.
class SplitMixRng {
public:
    explicit SplitMixRng(uint64_t seed = 0x9E3779B97F4A7C15ULL) noexcept {
        Seed(seed);
    }

    void Seed(uint64_t seed) noexcept {
        m_State = (seed != 0ULL) ? seed : 0x9E3779B97F4A7C15ULL;
    }

    [[nodiscard]] uint64_t NextU64() noexcept {
        uint64_t z = (m_State += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }

    [[nodiscard]] uint32_t NextU32() noexcept {
        return static_cast<uint32_t>(NextU64() >> 32);
    }

    [[nodiscard]] float NextFloat01() noexcept {
        return static_cast<float>(NextU64() >> 40) / static_cast<float>(1u << 24);
    }

    [[nodiscard]] uint64_t GetState() const noexcept { return m_State; }

private:
    uint64_t m_State = 0x9E3779B97F4A7C15ULL;
};

} // namespace Sandbox

#endif // SANDBOX_SPLITMIX_RNG_H
