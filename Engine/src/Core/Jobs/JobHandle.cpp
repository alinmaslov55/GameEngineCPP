#include "Engine/Core/Jobs/JobHandle.h"
#include "Engine/Core/Jobs/JobState.h"
#include "Engine/Core/Jobs/JobSystem.h"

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

    while (!m_State->isFinished.load(std::memory_order_acquire)) {
        if (!JobSystem::ExecuteOneJob()) {
            m_State->isFinished.wait(false, std::memory_order_acquire);
        }
    }
}

JobHandle JobHandle::Then(std::function<void()> nextJob) const {
    return JobSystem::DispatchAfter(*this, std::move(nextJob));
}

} // namespace Engine
