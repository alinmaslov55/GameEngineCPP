#ifndef CORE_LAYER_H
#define CORE_LAYER_H

#include <string>

namespace Engine {

class Layer {
public:
    explicit Layer(std::string name = "Layer");
    virtual ~Layer() = default;

    virtual void OnAttach();
    virtual void OnDetach();
    virtual void OnUpdate(float deltaTime);
#ifdef ENGINE_BUILD_EDITOR
    virtual void OnImGuiRender();
#endif

    const std::string& GetName() const;

protected:
    std::string m_DebugName;
};

} // namespace Engine

#endif // CORE_LAYER_H
