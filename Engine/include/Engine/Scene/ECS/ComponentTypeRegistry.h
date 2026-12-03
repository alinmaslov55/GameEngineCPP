#ifndef SCENE_COMPONENTTYPEREGISTRY_H
#define SCENE_COMPONENTTYPEREGISTRY_H

#include "Engine/Scene/ECS/Component.h"
#include "Engine/Scene/ECS/ComponentMask128.h"

#include <atomic>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace Engine::Detail {

inline constexpr uint32_t kMaxComponentTypes = 128;

uint32_t AllocateComponentTypeID(std::atomic<uint32_t>& counter) noexcept;
uint32_t GetNextComponentTypeID() noexcept;

template<typename T>
[[nodiscard]] inline uint16_t GetComponentTypeID() noexcept {
    static const uint16_t s_TypeID = static_cast<uint16_t>(GetNextComponentTypeID());
    return s_TypeID;
}

template<typename T>
[[nodiscard]] inline ComponentMask128 GetComponentTypeMask() noexcept {
    static const ComponentMask128 s_Mask = ComponentMask128::FromBit(GetComponentTypeID<T>());
    return s_Mask;
}

template<typename T>
concept HasComponentBaseType = requires { typename T::ComponentBaseType; };

template<typename T>
[[nodiscard]] constexpr bool IsRegisteredPolymorphicBase() noexcept {
    if constexpr (HasComponentBaseType<T>) {
        return std::is_same_v<T, typename T::ComponentBaseType>;
    }
    return false;
}

template<typename CleanT, typename BaseT>
[[nodiscard]] constexpr bool IsComponentWithBase() noexcept {
    if constexpr (std::is_same_v<CleanT, BaseT>) {
        return true;
    } else if constexpr (HasComponentBaseType<CleanT>) {
        return std::is_same_v<typename CleanT::ComponentBaseType, BaseT>;
    }
    return false;
}

template<typename T>
concept HasOverriddenStart = requires {
    requires !std::is_same_v<decltype(&T::Start), void(Component::*)()>;
};

template<typename T>
concept HasOverriddenUpdate = requires {
    requires !std::is_same_v<decltype(&T::Update), void(Component::*)(float)>;
};

template<typename T>
concept HasOverriddenFixedUpdate = requires {
    requires !std::is_same_v<decltype(&T::FixedUpdate), void(Component::*)(float)>;
};

template<typename T>
concept HasOverriddenLateUpdate = requires {
    requires !std::is_same_v<decltype(&T::LateUpdate), void(Component::*)(float)>;
};

} // namespace Engine::Detail

#endif // SCENE_COMPONENTTYPEREGISTRY_H
