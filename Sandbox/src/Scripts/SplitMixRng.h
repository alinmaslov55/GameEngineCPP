#ifndef SANDBOX_SPLITMIX_RNG_H
#define SANDBOX_SPLITMIX_RNG_H

#include <cstdint>

namespace Sandbox {

/// @brief Deterministic SplitMix64 PRNG seeded from the active run seed.
class SplitMixRng {
public:
    explicit SplitMixRng(uint64_t seed = 0x9E3779B97F4A7C15ULL) noexcept;

    void Seed(uint64_t seed) noexcept;
    [[nodiscard]] uint64_t NextU64() noexcept;
    [[nodiscard]] uint32_t NextU32() noexcept;
    [[nodiscard]] float NextFloat01() noexcept;
    [[nodiscard]] uint64_t GetState() const noexcept;

private:
    uint64_t m_State = 0x9E3779B97F4A7C15ULL;
};

} // namespace Sandbox

#endif // SANDBOX_SPLITMIX_RNG_H
