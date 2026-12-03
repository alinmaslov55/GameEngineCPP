#include "CallbackLifecycleComponent.h"

namespace Engine::TestHelpers {

void CallbackLifecycleComponent::Start() {
    if (onStart) {
        onStart(GetGameObject());
    }
}

void CallbackLifecycleComponent::Update(float deltaTime) {
    if (onUpdate) {
        onUpdate(GetGameObject(), deltaTime);
    }
}

void CallbackLifecycleComponent::FixedUpdate(float fixedDeltaTime) {
    if (onFixedUpdate) {
        onFixedUpdate(GetGameObject(), fixedDeltaTime);
    }
}

void CallbackLifecycleComponent::OnDestroy() {
    if (onDestroy) {
        onDestroy(GetGameObject());
    }
}

} // namespace Engine::TestHelpers
