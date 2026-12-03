#ifndef CORE_JOBSTATE_H
#define CORE_JOBSTATE_H

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace Engine {

struct JobState {
    std::atomic<bool> isFinished{ false };
    std::atomic<uint32_t> pendingDependencies{ 0 };
    std::function<void()> jobFunction;
    std::vector<std::shared_ptr<JobState>> continuations;
    std::mutex continuationMutex;
};

} // namespace Engine

#endif // CORE_JOBSTATE_H
