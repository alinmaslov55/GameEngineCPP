#include "Engine/Core/Layer.h"

#include <utility>

namespace Engine {

Layer::Layer(std::string name)
    : m_DebugName(std::move(name)) {
}

void Layer::OnAttach() {
}

void Layer::OnDetach() {
}

void Layer::OnUpdate(float /*deltaTime*/) {
}

#ifdef ENGINE_BUILD_EDITOR
void Layer::OnImGuiRender() {
}
#endif

const std::string& Layer::GetName() const {
    return m_DebugName;
}

} // namespace Engine
