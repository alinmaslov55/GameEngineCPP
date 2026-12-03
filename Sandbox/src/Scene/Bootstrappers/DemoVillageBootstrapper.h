#ifndef SANDBOX_DEMOVILLAGEBOOTSTRAPPER_H
#define SANDBOX_DEMOVILLAGEBOOTSTRAPPER_H

#include "Scene/Bootstrappers/ISceneBootstrapper.h"

#include <functional>
#include <memory>

namespace Engine {
class Scene;
}

namespace Sandbox {

class DemoVillageBootstrapper final : public ISceneBootstrapper {
public:
    using BindCallback = std::function<void(const std::shared_ptr<Engine::Scene>&)>;

    explicit DemoVillageBootstrapper(BindCallback bindFn = nullptr);

    [[nodiscard]] const char* GetName() const noexcept override;
    [[nodiscard]] bool Matches(const Engine::Scene& scene) const override;
    void BindRuntimeScripts(const std::shared_ptr<Engine::Scene>& scene) const override;

private:
    BindCallback m_BindFn;
};

} // namespace Sandbox

#endif // SANDBOX_DEMOVILLAGEBOOTSTRAPPER_H
