#include "Engine/Core/Layer.h"
#include "Engine/Utils/Logger.h"

#include <utility>

namespace Engine {

Layer::Layer(std::string name)
    : m_DebugName(std::move(name)) {
    ENGINE_CORE_DEBUG("Layer: Constructed '{}'", m_DebugName);
}

void Layer::OnAttach() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_DEBUG("Layer '{}': Attached", m_DebugName);
}

void Layer::OnDetach() {
    ENGINE_CORE_TRACE_FUNC();
    ENGINE_CORE_DEBUG("Layer '{}': Detached", m_DebugName);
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
