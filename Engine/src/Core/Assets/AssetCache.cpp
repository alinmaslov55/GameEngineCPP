#include "Engine/Core/Assets/AssetCache.h"

namespace Engine {

size_t TransparentAssetHash::operator()(std::string_view sv) const noexcept {
    return std::hash<std::string_view>{}(sv);
}

size_t TransparentAssetHash::operator()(const std::string& s) const noexcept {
    return std::hash<std::string_view>{}(s);
}

} // namespace Engine
