#ifndef CORE_RESOURCEMANAGER_H
#define CORE_RESOURCEMANAGER_H

#include "Engine/Utils/Logger.h"
#include "Engine/Renderer/Texture.h"
#include <concepts>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Engine {

class AudioClip;

struct TransparentAssetHash {
    using is_transparent = void;
    size_t operator()(std::string_view sv) const noexcept { return std::hash<std::string_view>{}(sv); }
    size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
};

// Internal templated cache to hold specific asset types
template<typename T>
struct AssetCache {
    inline static std::shared_mutex mutex;
    inline static std::unordered_map<std::string, std::shared_ptr<T>, TransparentAssetHash, std::equal_to<>> data;
};

class ResourceManager {
public:
    struct ResolvedPathInfo {
        std::string ResolvedPath;
        std::string CacheKey;
    };

    // Configures the root directory used to resolve relative asset paths
    static void SetAssetRoot(const std::filesystem::path& rootPath);
    [[nodiscard]] static std::filesystem::path GetAssetRoot();

    // Automatically discovers the asset root relative to working directory or executable location
    static std::filesystem::path DiscoverAssetRoot(const std::string& projectSubdir = "Sandbox");

    // Resolves a relative or absolute asset path against the configured AssetRoot
    [[nodiscard]] static std::string ResolvePath(std::string_view filepath);

    // Converts an absolute or resolved path into a portable forward-slash path relative to AssetRoot
    [[nodiscard]] static std::string ToRelativePath(std::string_view filepath);

    // Resolves both target path and cache key with in-memory caching to avoid filesystem syscalls
    [[nodiscard]] static ResolvedPathInfo ResolvePathInfo(std::string_view filepath);

    // Clears the internal path resolution cache
    static void ClearPathCache();

    // Loads a texture asynchronously. Returns a 1x1 placeholder texture immediately,
    // decoding image bytes on a background worker thread and uploading to OpenGL on the main thread.
    [[nodiscard]] static std::shared_ptr<Texture> LoadTextureAsync(std::string_view filepath);

    // Loads a texture synchronously (blocking calling thread until decode & upload complete).
    [[nodiscard]] static std::shared_ptr<Texture> LoadTexture(std::string_view filepath);

    // Loads and caches an AudioClip (.wav or .ogg Vorbis) via the shared AudioClip asset cache.
    [[nodiscard]] static std::shared_ptr<AudioClip> LoadAudioClip(std::string_view filepath);

    // Configures whether generic Load<Texture>() defaults to asynchronous background loading.
    static void SetAsyncTextureLoading(bool enabled) noexcept;
    [[nodiscard]] static bool IsAsyncTextureLoadingEnabled() noexcept;

    // Flushes and processes pending OpenGL texture uploads on the main thread.
    // If maxUploads > 0, processes at most maxUploads to bound frame time; otherwise processes all ready uploads.
    // Returns the number of uploads processed.
    static size_t ProcessPendingUploads(uint32_t maxUploads = 0);

    // Blocks the calling thread until all background texture decoding tasks complete and uploads them to OpenGL.
    static void WaitForPendingUploads();

    // Returns the total number of textures pending completion (in-flight decoding jobs + queued GPU uploads).
    [[nodiscard]] static uint32_t GetPendingUploadCount() noexcept;

    // Returns the number of background texture decoding jobs currently in flight.
    [[nodiscard]] static uint32_t GetActiveAsyncLoadCount() noexcept;

    // Loads an asset from disk, or returns the cached version if it already exists
    template<typename T>
        requires std::constructible_from<T, std::string>
    [[nodiscard]] static std::shared_ptr<T> Load(std::string_view filepath) {
        if (filepath.empty()) {
            return nullptr;
        }

        ResolvedPathInfo info = ResolvePathInfo(filepath);

        {
            std::shared_lock lock(AssetCache<T>::mutex);
            auto& cache = AssetCache<T>::data;
            auto it = cache.find(std::string_view(info.CacheKey));
            if (it != cache.end() && it->second) {
                ENGINE_CORE_TRACE("ResourceManager: Returning cached asset: '{}' (resolved: '{}')", info.CacheKey, info.ResolvedPath);
                return it->second;
            }
        }

        // Construct outside AssetCache<T>::mutex so nested loads inside T's ctor cannot deadlock
        std::shared_ptr<T> asset = std::make_shared<T>(info.ResolvedPath);

        {
            std::unique_lock lock(AssetCache<T>::mutex);
            auto& cache = AssetCache<T>::data;
            auto [it, inserted] = cache.try_emplace(info.CacheKey, asset);
            if (!inserted) {
                if (it->second) {
                    ENGINE_CORE_TRACE("ResourceManager: Returning concurrently cached asset: '{}'", info.CacheKey);
                    return it->second;
                }
                it->second = asset;
            }
        }

        ENGINE_CORE_INFO("ResourceManager: Loaded new asset into cache: '{}' (from '{}')", info.CacheKey, info.ResolvedPath);
        return asset;
    }

    // Retrieves an asset without attempting to load it (returns nullptr if missing)
    template<typename T>
    [[nodiscard]] static std::shared_ptr<T> Get(std::string_view filepath) {
        if (filepath.empty()) {
            return nullptr;
        }

        ResolvedPathInfo info = ResolvePathInfo(filepath);
        std::shared_lock lock(AssetCache<T>::mutex);
        auto& cache = AssetCache<T>::data;
        auto it = cache.find(std::string_view(info.CacheKey));
        if (it != cache.end()) {
            ENGINE_CORE_TRACE("ResourceManager::Get: Found asset '{}'", info.CacheKey);
            return it->second;
        }
        ENGINE_CORE_DEBUG("ResourceManager::Get: Asset '{}' not found in cache", info.CacheKey);
        return nullptr;
    }

    // Reloads an already-cached asset in-place if supported, or loads it fresh into the cache
    template<typename T>
    static std::shared_ptr<T> Reload(std::string_view filepath) {
        if (filepath.empty()) {
            return nullptr;
        }
        ResolvedPathInfo info = ResolvePathInfo(filepath);
        std::shared_ptr<T> existing;
        {
            std::unique_lock lock(AssetCache<T>::mutex);
            auto& cache = AssetCache<T>::data;
            auto it = cache.find(info.CacheKey);
            if (it != cache.end() && it->second) {
                if constexpr (requires(T& obj) { obj.ReloadFromDisk(); }) {
                    existing = it->second;
                } else {
                    ENGINE_CORE_DEBUG("ResourceManager: Evicting cached asset for fresh reload: '{}'", info.CacheKey);
                    cache.erase(it);
                }
            }
        }
        if constexpr (requires(T& obj) { obj.ReloadFromDisk(); }) {
            if (existing) {
                ENGINE_CORE_INFO("ResourceManager: Reloading cached asset in-place: '{}'", info.CacheKey);
                existing->ReloadFromDisk();
                return existing;
            }
        }
        return Load<T>(filepath);
    }

    // Clears all loaded assets of a specific type to free memory
    template<typename T>
    static void ClearType() {
        std::unique_lock lock(AssetCache<T>::mutex);
        auto& cache = AssetCache<T>::data;
        ENGINE_CORE_INFO("ResourceManager: Cleared cache (freed {} entries)", cache.size());
        cache.clear();
    }
};

template<>
[[nodiscard]] inline std::shared_ptr<Texture> ResourceManager::Load<Texture>(std::string_view filepath) {
    if (IsAsyncTextureLoadingEnabled()) {
        return LoadTextureAsync(filepath);
    }
    return LoadTexture(filepath);
}

template<>
inline void ResourceManager::ClearType<Texture>() {
    WaitForPendingUploads();
    std::unique_lock lock(AssetCache<Texture>::mutex);
    auto& cache = AssetCache<Texture>::data;
    ENGINE_CORE_INFO("ResourceManager: Cleared Texture cache (freed {} entries)", cache.size());
    cache.clear();
}

} // namespace Engine

#endif // CORE_RESOURCEMANAGER_H
