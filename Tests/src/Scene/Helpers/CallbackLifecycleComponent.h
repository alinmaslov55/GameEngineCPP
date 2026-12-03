#ifndef TESTS_SCENE_CALLBACKLIFECYCLECOMPONENT_H
#define TESTS_SCENE_CALLBACKLIFECYCLECOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

#include <functional>

namespace Engine::TestHelpers {

/// @brief Parameterized callback component replacing 10+ one-off mock components
/// to keep process-wide ComponentMask128 slot consumption minimal (1 ComponentMask128 slot).
class CallbackLifecycleComponent : public Component {
public:
    std::function<void(GameObject*)> onStart;
    std::function<void(GameObject*, float)> onUpdate;
    std::function<void(GameObject*, float)> onFixedUpdate;
    std::function<void(GameObject*)> onDestroy;

    void Start() override;
    void Update(float deltaTime) override;
    void FixedUpdate(float fixedDeltaTime) override;
    void OnDestroy() override;
};

} // namespace Engine::TestHelpers

#endif // TESTS_SCENE_CALLBACKLIFECYCLECOMPONENT_H
