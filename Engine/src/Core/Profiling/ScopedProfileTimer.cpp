#include "Engine/Core/Profiling/ScopedProfileTimer.h"

namespace Engine {

ScopedProfileTimer::ScopedProfileTimer(ProfileCategory category) noexcept
    : m_Category(category)
    , m_Start(std::chrono::steady_clock::now()) {
}

ScopedProfileTimer::~ScopedProfileTimer() noexcept {
    const auto end = std::chrono::steady_clock::now();
    const float ms = std::chrono::duration<float, std::milli>(end - m_Start).count();
    FrameProfiler::Get().RecordMs(m_Category, ms);
}

} // namespace Engine
