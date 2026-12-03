#ifndef CORE_SCOPEDPROFILETIMER_H
#define CORE_SCOPEDPROFILETIMER_H

#include "Engine/Core/Profiling/FrameProfiler.h"

#include <chrono>

namespace Engine {

class ScopedProfileTimer {
public:
    explicit ScopedProfileTimer(ProfileCategory category) noexcept;
    ~ScopedProfileTimer() noexcept;

    ScopedProfileTimer(const ScopedProfileTimer&) = delete;
    ScopedProfileTimer& operator=(const ScopedProfileTimer&) = delete;

private:
    ProfileCategory m_Category;
    std::chrono::steady_clock::time_point m_Start;
};

} // namespace Engine

#define ENGINE_PROFILE_CONCAT_INNER(a, b) a##b
#define ENGINE_PROFILE_CONCAT(a, b) ENGINE_PROFILE_CONCAT_INNER(a, b)
#define ENGINE_PROFILE_SCOPE(cat) ::Engine::ScopedProfileTimer ENGINE_PROFILE_CONCAT(_profTimer_, __LINE__)(cat)

#endif // CORE_SCOPEDPROFILETIMER_H
