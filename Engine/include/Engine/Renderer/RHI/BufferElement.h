#ifndef RENDERER_BUFFERELEMENT_H
#define RENDERER_BUFFERELEMENT_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace Engine {

enum class ShaderDataType {
    None = 0,
    Float, Float2, Float3, Float4,
    Mat3, Mat4,
    Int, Int2, Int3, Int4,
    Bool,
    UByte4Norm,
    Half4
};

[[nodiscard]] constexpr inline uint32_t ShaderDataTypeSize(ShaderDataType type) noexcept {
    switch (type) {
        case ShaderDataType::Float:      return 4;
        case ShaderDataType::Float2:     return 4 * 2;
        case ShaderDataType::Float3:     return 4 * 3;
        case ShaderDataType::Float4:     return 4 * 4;
        case ShaderDataType::Mat3:       return 4 * 3 * 3;
        case ShaderDataType::Mat4:       return 4 * 4 * 4;
        case ShaderDataType::Int:        return 4;
        case ShaderDataType::Int2:       return 4 * 2;
        case ShaderDataType::Int3:       return 4 * 3;
        case ShaderDataType::Int4:       return 4 * 4;
        case ShaderDataType::Bool:       return 1;
        case ShaderDataType::UByte4Norm: return 4;
        case ShaderDataType::Half4:      return 2 * 4;
        case ShaderDataType::None:       break;
    }
    return 0;
}

struct BufferElement {
    std::string Name;
    ShaderDataType Type = ShaderDataType::None;
    uint32_t Size = 0;
    size_t Offset = 0;
    bool Normalized = false;

    BufferElement() = default;
    BufferElement(ShaderDataType type, const std::string& name, bool normalized = false);

    [[nodiscard]] constexpr uint32_t GetComponentCount() const noexcept {
        switch (Type) {
            case ShaderDataType::Float:      return 1;
            case ShaderDataType::Float2:     return 2;
            case ShaderDataType::Float3:     return 3;
            case ShaderDataType::Float4:     return 4;
            case ShaderDataType::Mat3:       return 3;
            case ShaderDataType::Mat4:       return 4;
            case ShaderDataType::Int:        return 1;
            case ShaderDataType::Int2:       return 2;
            case ShaderDataType::Int3:       return 3;
            case ShaderDataType::Int4:       return 4;
            case ShaderDataType::Bool:       return 1;
            case ShaderDataType::UByte4Norm: return 4;
            case ShaderDataType::Half4:      return 4;
            case ShaderDataType::None:       break;
        }
        return 0;
    }
};

} // namespace Engine

#endif // RENDERER_BUFFERELEMENT_H
