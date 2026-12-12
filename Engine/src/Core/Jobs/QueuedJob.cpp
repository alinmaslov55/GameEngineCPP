#include "Engine/Core/Jobs/QueuedJob.h"
#include "Engine/Core/Jobs/JobState.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Utils/Logger.h"

namespace Engine {

bool QueuedJob::IsValid() const noexcept {
    return callback != nullptr || retainedState != nullptr;
}

void QueuedJob::Execute() {
    if (callback) {
        callback(userData);
    } else if (retainedState) {
        JobSystem::ExecuteJobState(retainedState);
    } else {
        ENGINE_CORE_WARN("QueuedJob::Execute called on invalid QueuedJob");
    }
}

} // namespace Engine
