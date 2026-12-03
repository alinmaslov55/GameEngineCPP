#ifndef CORE_ASSETCACHE_H
#define CORE_ASSETCACHE_H

#include <cstddef>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Engine {

struct TransparentAssetHash {
    using is_transparent = void;
    size_t operator()(std::string_view sv) const noexcept;
    size_t operator()(const std::string& s) const noexcept;
};

// Internal templated cache to hold specific asset types
template<typename T>
struct AssetCache {
    inline static std::shared_mutex mutex;
    inline static std::unordered_map<std::string, std::shared_ptr<T>, TransparentAssetHash, std::equal_to<>> data;
};

} // namespace Engine

#endif // CORE_ASSETCACHE_H
