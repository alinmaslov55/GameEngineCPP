#pragma once

#include <cstddef>
#include <cstdint>

namespace Engine {

/// @brief Type-safe, 64-bit value wrapper around Box2D runtime body identifier.
/// Eliminates raw void* casting and avoids leaking Box2D headers into Engine public API.
struct BodyHandle {
    uint64_t Value = 0;

    constexpr BodyHandle() noexcept = default;
    constexpr explicit BodyHandle(uint64_t val) noexcept : Value(val) {}
    constexpr BodyHandle(std::nullptr_t) noexcept : Value(0) {}

    [[nodiscard]] constexpr bool IsValid() const noexcept { return Value != 0; }
    constexpr explicit operator bool() const noexcept { return IsValid(); }

    constexpr bool operator==(const BodyHandle& other) const noexcept = default;
    constexpr bool operator==(std::nullptr_t) const noexcept { return Value == 0; }
    constexpr bool operator!=(std::nullptr_t) const noexcept { return Value != 0; }

    void Reset() noexcept;
    BodyHandle& operator=(std::nullptr_t) noexcept;
};

} // namespace Engine
