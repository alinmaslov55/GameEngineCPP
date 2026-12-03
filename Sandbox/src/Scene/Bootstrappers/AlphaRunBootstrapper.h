#ifndef SANDBOX_ALPHARUNBOOTSTRAPPER_H
#define SANDBOX_ALPHARUNBOOTSTRAPPER_H

#include "Scene/Bootstrappers/ISceneBootstrapper.h"

#include <memory>

namespace Engine {
class Scene;
}

namespace Sandbox {

class AlphaRunBootstrapper final : public ISceneBootstrapper {
public:
    [[nodiscard]] const char* GetName() const noexcept override;
    [[nodiscard]] bool Matches(const Engine::Scene& scene) const override;
    void BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const override;
};

} // namespace Sandbox

#endif // SANDBOX_ALPHARUNBOOTSTRAPPER_H
