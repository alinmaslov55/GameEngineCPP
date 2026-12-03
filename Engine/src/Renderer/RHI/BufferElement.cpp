#include "Engine/Renderer/RHI/BufferElement.h"

namespace Engine {

BufferElement::BufferElement(ShaderDataType type, const std::string& name, bool normalized)
    : Name(name), Type(type), Size(ShaderDataTypeSize(type)), Offset(0), Normalized(normalized) {
}

} // namespace Engine
