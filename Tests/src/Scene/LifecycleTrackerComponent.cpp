#include "LifecycleTrackerComponent.h"

namespace Engine::TestHelpers {

void LifecycleTrackerComponent::Awake() { ++awakeCount; }
void LifecycleTrackerComponent::OnEnable() { ++enableCount; }
void LifecycleTrackerComponent::OnDisable() { ++disableCount; }
void LifecycleTrackerComponent::Start() { ++startCount; }
void LifecycleTrackerComponent::Update(float) { ++updateCount; }
void LifecycleTrackerComponent::FixedUpdate(float) { ++fixedUpdateCount; }
void LifecycleTrackerComponent::LateUpdate(float) { ++lateUpdateCount; }

void LifecycleTrackerComponent::OnDestroy() {
    ++destroyCount;
    if (externalDestroyCount) {
        ++(*externalDestroyCount);
    }
}

} // namespace Engine::TestHelpers
