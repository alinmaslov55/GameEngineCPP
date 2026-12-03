#ifndef CORE_THREAD_AFFINITY_H
#define CORE_THREAD_AFFINITY_H

#include <thread>

namespace Engine::Detail {

/// @brief Asserts in debug builds that the caller executes on the subsystem's owner thread.
/// Compiles to a zero-overhead no-op in Release (#ifdef NDEBUG) builds.
void AssertThreadAffinity(std::thread::id ownerThreadId, const char* operation) noexcept;

} // namespace Engine::Detail

#endif // CORE_THREAD_AFFINITY_H
