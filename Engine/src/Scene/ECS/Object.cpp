#include "Engine/Scene/ECS/Object.h"
#include "Engine/Utils/Logger.h"
#include <random>

namespace Engine {

namespace {

uint64_t GenerateUUID() {
    thread_local std::mt19937_64 s_Engine([]() {
        std::random_device rd;
        return rd();
    }());
    thread_local std::uniform_int_distribution<uint64_t> s_UniformDistribution(1, UINT64_MAX);
    return s_UniformDistribution(s_Engine);
}

} // namespace

Object::Object(std::string_view name)
    : m_UUID(GenerateUUID()), m_Name(name) {}

Object::Object(uint64_t uuid, std::string_view name)
    : m_UUID(uuid != 0 ? uuid : GenerateUUID()), m_Name(name) {
    if (uuid == 0) {
        ENGINE_CORE_WARN("Object: Zero UUID passed for '{}'; generated replacement UUID {}", m_Name, m_UUID);
    }
}

uint64_t Object::GetUUID() const noexcept {
    return m_UUID;
}

const std::string& Object::GetName() const noexcept {
    return m_Name;
}

void Object::SetName(std::string_view name) {
    m_Name = name;
}

} // namespace Engine
