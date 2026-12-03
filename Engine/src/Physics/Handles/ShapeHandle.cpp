#include "Engine/Physics/Handles/ShapeHandle.h"

namespace Engine {

void ShapeHandle::Reset() noexcept {
    Value = 0;
}

ShapeHandle& ShapeHandle::operator=(std::nullptr_t) noexcept {
    Value = 0;
    return *this;
}

} // namespace Engine
