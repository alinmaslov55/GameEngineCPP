#ifndef CORE_QUEUEDJOB_H
#define CORE_QUEUEDJOB_H

#include <memory>

namespace Engine {

struct JobState;

struct QueuedJob {
    using RawCallback = void (*)(void*);

    RawCallback callback = nullptr;
    void* userData = nullptr;
    std::shared_ptr<JobState> retainedState;

    [[nodiscard]] bool IsValid() const noexcept;
    void Execute();
};

} // namespace Engine

#endif // CORE_QUEUEDJOB_H
