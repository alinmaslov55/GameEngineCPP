#include "Engine/Physics/Handles/BodyHandle.h"

namespace Engine {

void BodyHandle::Reset() noexcept {
    Value = 0;
}

BodyHandle& BodyHandle::operator=(std::nullptr_t) noexcept {
    Value = 0;
    return *this;
}

} // namespace Engine
