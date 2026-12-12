#include "Engine/Core/Jobs/JobHandle.h"
#include "Engine/Core/Jobs/JobState.h"
#include "Engine/Core/Jobs/JobSystem.h"
#include "Engine/Utils/Logger.h"

#include <atomic>
#include <utility>

namespace Engine {

JobHandle::JobHandle(std::shared_ptr<JobState> state)
    : m_State(std::move(state)) {
}

bool JobHandle::IsValid() const noexcept {
    return m_State != nullptr;
}

bool JobHandle::IsComplete() const noexcept {
    return !m_State || m_State->isFinished.load(std::memory_order_acquire);
}

void JobHandle::Wait() const {
    if (!m_State) return;

    if (!m_State->isFinished.load(std::memory_order_acquire)) {
        ENGINE_CORE_TRACE("JobHandle::Wait: Blocking until job finishes");
        while (!m_State->isFinished.load(std::memory_order_acquire)) {
            if (!JobSystem::ExecuteOneJob()) {
                m_State->isFinished.wait(false, std::memory_order_acquire);
            }
        }
        ENGINE_CORE_TRACE("JobHandle::Wait: Job finished");
    }
}

JobHandle JobHandle::Then(std::function<void()> nextJob) const {
    ENGINE_CORE_TRACE_FUNC();
    if (!nextJob) {
        ENGINE_CORE_WARN("JobHandle::Then called with empty callback");
    }
    return JobSystem::DispatchAfter(*this, std::move(nextJob));
}

} // namespace Engine
