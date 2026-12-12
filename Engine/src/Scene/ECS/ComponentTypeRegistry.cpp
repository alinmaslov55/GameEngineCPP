#include "Engine/Scene/ECS/ComponentTypeRegistry.h"
#include "Engine/Utils/Logger.h"

#include <cassert>
#include <cstdio>
#include <cstdlib>

namespace Engine::Detail {

uint32_t AllocateComponentTypeID(std::atomic<uint32_t>& counter) noexcept {
    const uint32_t id = counter.fetch_add(1, std::memory_order_relaxed);
    if (id >= kMaxComponentTypes) [[unlikely]] {
        ENGINE_CORE_CRITICAL(
            "ComponentMask256 limit exceeded: attempted to register component type ID {} (max allowed: {}).",
            id, kMaxComponentTypes);
        if (auto logger = ::Engine::Logger::GetCoreLogger()) {
            logger->flush();
        }
        std::fprintf(stderr,
                     "[FATAL] ComponentMask256 limit exceeded: component type ID %u (max allowed: %u).\n",
                     id, kMaxComponentTypes);
        std::fflush(stderr);
        assert(id < kMaxComponentTypes && "Exceeded maximum allowed 256 unique Component types in ComponentMask256!");
        std::abort();
    }
    return id;
}

uint32_t GetNextComponentTypeID() noexcept {
    static std::atomic<uint32_t> s_Counter{0};
    return AllocateComponentTypeID(s_Counter);
}

} // namespace Engine::Detail
