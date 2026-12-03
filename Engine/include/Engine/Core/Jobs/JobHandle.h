#ifndef CORE_JOBHANDLE_H
#define CORE_JOBHANDLE_H

#include <functional>
#include <memory>

namespace Engine {

class JobSystem;
struct JobState;

class JobHandle {
public:
    JobHandle() = default;
    explicit JobHandle(std::shared_ptr<JobState> state);

    [[nodiscard]] bool IsValid() const noexcept;
    [[nodiscard]] bool IsComplete() const noexcept;

    void Wait() const;

    [[nodiscard]] JobHandle Then(std::function<void()> nextJob) const;

private:
    std::shared_ptr<JobState> m_State;
    friend class JobSystem;
};

} // namespace Engine

#endif // CORE_JOBHANDLE_H
