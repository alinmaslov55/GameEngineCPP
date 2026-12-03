#ifndef SANDBOX_ISCENEBOOTSTRAPPER_H
#define SANDBOX_ISCENEBOOTSTRAPPER_H

#include <memory>

namespace Engine {
class Scene;
}

namespace Sandbox {

/// @brief Strategy interface for binding runtime gameplay scripts to a loaded scene.
class ISceneBootstrapper {
public:
    virtual ~ISceneBootstrapper() = default;
    [[nodiscard]] virtual const char* GetName() const noexcept = 0;
    [[nodiscard]] virtual bool Matches(const Engine::Scene& scene) const = 0;
    virtual void BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const = 0;
};

} // namespace Sandbox

#endif // SANDBOX_ISCENEBOOTSTRAPPER_H
