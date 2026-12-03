#include "Engine/Core/QueuedJob.h"
#include "Engine/Core/JobState.h"
#include "Engine/Core/JobSystem.h"

namespace Engine {

bool QueuedJob::IsValid() const noexcept {
    return callback != nullptr || retainedState != nullptr;
}

void QueuedJob::Execute() {
    if (callback) {
        callback(userData);
    } else if (retainedState) {
        JobSystem::ExecuteJobState(retainedState);
    }
}

} // namespace Engine
