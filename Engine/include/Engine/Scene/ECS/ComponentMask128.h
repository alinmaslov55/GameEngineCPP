#ifndef SCENE_COMPONENT_MASK128_H
#define SCENE_COMPONENT_MASK128_H

#include <array>
#include <cstdint>

namespace Engine {

struct ComponentMask256 {
    std::array<uint64_t, 4> words{ 0ULL, 0ULL, 0ULL, 0ULL };

    constexpr ComponentMask256() noexcept = default;
    constexpr ComponentMask256(uint64_t w0, uint64_t w1, uint64_t w2 = 0ULL, uint64_t w3 = 0ULL) noexcept
        : words{ w0, w1, w2, w3 } {}

    [[nodiscard]] constexpr bool Intersects(const ComponentMask256& o) const noexcept {
        return ((words[0] & o.words[0]) | (words[1] & o.words[1]) |
                (words[2] & o.words[2]) | (words[3] & o.words[3])) != 0;
    }

    [[nodiscard]] constexpr bool IsEmpty() const noexcept {
        return (words[0] | words[1] | words[2] | words[3]) == 0;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return !IsEmpty();
    }

    constexpr ComponentMask256 operator&(const ComponentMask256& o) const noexcept {
        return { words[0] & o.words[0], words[1] & o.words[1],
                 words[2] & o.words[2], words[3] & o.words[3] };
    }

    constexpr ComponentMask256 operator|(const ComponentMask256& o) const noexcept {
        return { words[0] | o.words[0], words[1] | o.words[1],
                 words[2] | o.words[2], words[3] | o.words[3] };
    }

    constexpr ComponentMask256 operator^(const ComponentMask256& o) const noexcept {
        return { words[0] ^ o.words[0], words[1] ^ o.words[1],
                 words[2] ^ o.words[2], words[3] ^ o.words[3] };
    }

    constexpr ComponentMask256 operator~() const noexcept {
        return { ~words[0], ~words[1], ~words[2], ~words[3] };
    }

    constexpr ComponentMask256& operator&=(const ComponentMask256& o) noexcept {
        for (size_t i = 0; i < 4; ++i) {
            words[i] &= o.words[i];
        }
        return *this;
    }

    constexpr ComponentMask256& operator|=(const ComponentMask256& o) noexcept {
        for (size_t i = 0; i < 4; ++i) {
            words[i] |= o.words[i];
        }
        return *this;
    }

    constexpr ComponentMask256& operator^=(const ComponentMask256& o) noexcept {
        for (size_t i = 0; i < 4; ++i) {
            words[i] ^= o.words[i];
        }
        return *this;
    }

    [[nodiscard]] constexpr bool operator==(const ComponentMask256& o) const noexcept {
        return words == o.words;
    }

    [[nodiscard]] constexpr bool operator!=(const ComponentMask256& o) const noexcept {
        return !(*this == o);
    }

    [[nodiscard]] constexpr bool operator==(int /*zero*/) const noexcept {
        return IsEmpty();
    }

    [[nodiscard]] constexpr bool operator!=(int /*zero*/) const noexcept {
        return !IsEmpty();
    }

    static constexpr ComponentMask256 FromBit(uint32_t bitIndex) noexcept {
        ComponentMask256 m;
        if (bitIndex < 256) {
            m.words[bitIndex / 64] = (1ULL << (bitIndex % 64));
        }
        return m;
    }
};

struct ComponentMask128 {
    uint64_t lo = 0;
    uint64_t hi = 0;

    constexpr ComponentMask128() noexcept = default;
    constexpr ComponentMask128(uint64_t l, uint64_t h) noexcept : lo(l), hi(h) {}

    [[nodiscard]] constexpr bool Intersects(const ComponentMask128& o) const noexcept {
        return ((lo & o.lo) | (hi & o.hi)) != 0;
    }

    [[nodiscard]] constexpr bool IsEmpty() const noexcept {
        return (lo | hi) == 0;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return (lo | hi) != 0;
    }

    constexpr ComponentMask128 operator&(const ComponentMask128& o) const noexcept {
        return { lo & o.lo, hi & o.hi };
    }

    constexpr ComponentMask128 operator|(const ComponentMask128& o) const noexcept {
        return { lo | o.lo, hi | o.hi };
    }

    constexpr ComponentMask128 operator^(const ComponentMask128& o) const noexcept {
        return { lo ^ o.lo, hi ^ o.hi };
    }

    constexpr ComponentMask128 operator~() const noexcept {
        return { ~lo, ~hi };
    }

    constexpr ComponentMask128& operator&=(const ComponentMask128& o) noexcept {
        lo &= o.lo;
        hi &= o.hi;
        return *this;
    }

    constexpr ComponentMask128& operator|=(const ComponentMask128& o) noexcept {
        lo |= o.lo;
        hi |= o.hi;
        return *this;
    }

    constexpr ComponentMask128& operator^=(const ComponentMask128& o) noexcept {
        lo ^= o.lo;
        hi ^= o.hi;
        return *this;
    }

    [[nodiscard]] constexpr bool operator==(const ComponentMask128& o) const noexcept {
        return lo == o.lo && hi == o.hi;
    }

    [[nodiscard]] constexpr bool operator!=(const ComponentMask128& o) const noexcept {
        return !(*this == o);
    }

    [[nodiscard]] constexpr bool operator==(int /*zero*/) const noexcept {
        return (lo | hi) == 0;
    }

    [[nodiscard]] constexpr bool operator!=(int /*zero*/) const noexcept {
        return (lo | hi) != 0;
    }

    static constexpr ComponentMask128 FromBit(uint32_t bitIndex) noexcept {
        if (bitIndex < 64) {
            return { 1ULL << bitIndex, 0ULL };
        } else if (bitIndex < 128) {
            return { 0ULL, 1ULL << (bitIndex - 64) };
        }
        return { 0ULL, 0ULL };
    }
};

} // namespace Engine

#endif // SCENE_COMPONENT_MASK128_H
