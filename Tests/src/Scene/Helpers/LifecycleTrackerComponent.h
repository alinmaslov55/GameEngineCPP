#ifndef TESTS_SCENE_LIFECYCLETRACKERCOMPONENT_H
#define TESTS_SCENE_LIFECYCLETRACKERCOMPONENT_H

#include "Engine/Scene/ECS/Component.h"

namespace Engine::TestHelpers {

/// @brief Shared lifecycle counter component used across lifecycle tests (1 ComponentMask128 slot).
class LifecycleTrackerComponent : public Component {
public:
    int* externalDestroyCount = nullptr;
    int awakeCount = 0;
    int enableCount = 0;
    int disableCount = 0;
    int startCount = 0;
    int updateCount = 0;
    int fixedUpdateCount = 0;
    int lateUpdateCount = 0;
    int destroyCount = 0;

    void Awake() override;
    void OnEnable() override;
    void OnDisable() override;
    void Start() override;
    void Update(float deltaTime) override;
    void FixedUpdate(float fixedDeltaTime) override;
    void LateUpdate(float deltaTime) override;
    void OnDestroy() override;
};

} // namespace Engine::TestHelpers

#endif // TESTS_SCENE_LIFECYCLETRACKERCOMPONENT_H
