#ifndef SANDBOX_PROFILERPANEL_H
#define SANDBOX_PROFILERPANEL_H

#include <memory>

namespace Engine {
class Scene;
}

namespace Sandbox {

class ProfilerPanel {
public:
    void OnImGuiRender(bool* pOpen, const std::shared_ptr<Engine::Scene>& activeScene = nullptr);

private:
    bool m_LastCsvSaved = false;
};

} // namespace Sandbox

#endif // SANDBOX_PROFILERPANEL_H

