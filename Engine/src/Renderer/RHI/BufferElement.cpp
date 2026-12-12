#include "Engine/Renderer/RHI/BufferElement.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

BufferElement::BufferElement(ShaderDataType type, const std::string& name, bool normalized)
    : Name(name), Type(type), Size(ShaderDataTypeSize(type)), Offset(0), Normalized(normalized) {
    if (Size == 0) {
        ENGINE_CORE_WARN("BufferElement '{}' initialized with zero-size ShaderDataType ({})",
                         Name, static_cast<int>(Type));
    }
}

} // namespace Engine
