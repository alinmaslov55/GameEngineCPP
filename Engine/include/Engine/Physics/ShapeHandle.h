#pragma once

#include <cstddef>
#include <cstdint>

namespace Engine {

/// @brief Type-safe, 64-bit value wrapper around Box2D runtime shape identifier.
/// Eliminates raw void* casting and distinguishes shape handles from body handles at compile time.
struct ShapeHandle {
    uint64_t Value = 0;

    constexpr ShapeHandle() noexcept = default;
    constexpr explicit ShapeHandle(uint64_t val) noexcept : Value(val) {}
    constexpr ShapeHandle(std::nullptr_t) noexcept : Value(0) {}

    [[nodiscard]] constexpr bool IsValid() const noexcept { return Value != 0; }
    constexpr explicit operator bool() const noexcept { return IsValid(); }

    constexpr bool operator==(const ShapeHandle& other) const noexcept = default;
    constexpr bool operator==(std::nullptr_t) const noexcept { return Value == 0; }
    constexpr bool operator!=(std::nullptr_t) const noexcept { return Value != 0; }

    void Reset() noexcept;
    ShapeHandle& operator=(std::nullptr_t) noexcept;
};

} // namespace Engine
