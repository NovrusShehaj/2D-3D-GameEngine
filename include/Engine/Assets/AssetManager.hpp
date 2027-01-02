// AssetManager.hpp
//
// P07: root/path resolution, typed generational handles, a reference-counted
// cache, text/image/JSON loaders, and placeholders on failure. Main-thread only.
#pragma once

#include "AssetHandle.hpp"
#include "AssetTypes.hpp"
#include "Engine/Render/RenderTypes.hpp"
#include "JsonAsset.hpp"
#include "Manifest.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>

namespace Engine::Render {
class RenderDevice;
}

namespace Engine::Assets {
class AsyncAssetLoader;
namespace Detail {
struct DecodedAsset;
}

class AssetManager {
  public:
    // A null renderer is allowed for text/JSON-only use; texture loads then
    // produce a placeholder with a logged cause.
    explicit AssetManager(Render::RenderDevice *renderer = nullptr,
                          std::filesystem::path root = {});
    ~AssetManager();

    AssetManager(const AssetManager &) = delete;
    AssetManager &operator=(const AssetManager &) = delete;

    const std::filesystem::path &GetRoot() const noexcept;

    // P13: sampling filter for textures decoded by later loads (default
    // Linear). Pixel-art atlases need Nearest, otherwise magnified sprites and
    // tiles blend in texels from neighbouring cells at their edges. Textures
    // already in the cache keep the filter they were created with.
    void SetTextureFilter(Render::TextureFilter filter) noexcept;
    Render::TextureFilter GetTextureFilter() const noexcept;

    // Rejects empty/absolute/parent-escaping paths and paths whose canonical
    // target leaves the asset root.
    bool ResolvePath(std::string_view relativePath, std::filesystem::path &resolved) const;

    // Explicit product inventory; shipping refuses a development override.
    bool ConfigureManifest(const std::filesystem::path &manifestFile,
                           const std::filesystem::path &productRoot, bool shipping,
                           const std::filesystem::path &developmentOverride, std::string &error);
    template <typename T> AssetHandle<T> LoadById(std::string_view id, std::string &error) {
        std::string path;
        if (!ResolveManifestId(id, path, error))
            return {};
        return Load<T>(path);
    }

    template <typename T> AssetHandle<T> Load(std::string_view relativePath) {
        static_assert(std::is_same_v<T, TextureAsset> || std::is_same_v<T, TextAsset> ||
                          std::is_same_v<T, JsonAsset> || std::is_same_v<T, AudioAsset> ||
                          std::is_same_v<T, ModelAsset>,
                      "unsupported asset type");
        const auto cached = FindCached(relativePath, typeid(T));
        if (cached.index != 0)
            return AssetHandle<T>(cached.index, cached.generation, GetOwnerId());
        RawHandle raw;
        if constexpr (std::is_same_v<T, TextureAsset>) {
            raw = LoadTexture(relativePath);
        } else if constexpr (std::is_same_v<T, TextAsset>) {
            raw = LoadText(relativePath);
        } else if constexpr (std::is_same_v<T, AudioAsset>) {
            raw = LoadAudio(relativePath);
        } else if constexpr (std::is_same_v<T, ModelAsset>) {
            raw = LoadModel(relativePath);
        } else {
            raw = LoadJson(relativePath);
        }
        return AssetHandle<T>(raw.index, raw.generation, GetOwnerId());
    }

    template <typename T> T *Get(AssetHandle<T> handle) noexcept {
        return handle.GetOwner() == GetOwnerId()
                   ? static_cast<T *>(GetRaw(handle.GetIndex(), handle.GetGeneration(),
                                             std::type_index(typeid(T))))
                   : nullptr;
    }

    template <typename T> const T *Get(AssetHandle<T> handle) const noexcept {
        return handle.GetOwner() == GetOwnerId()
                   ? static_cast<const T *>(GetRaw(handle.GetIndex(), handle.GetGeneration(),
                                                   std::type_index(typeid(T))))
                   : nullptr;
    }

    // Drops one reference; the asset is destroyed when the count reaches zero.
    template <typename T> bool Release(AssetHandle<T> handle) {
        return CheckOwner(handle.GetOwner()) &&
               ReleaseRaw(handle.GetIndex(), handle.GetGeneration(), std::type_index(typeid(T)));
    }

    // Destroys the asset immediately and invalidates every handle to it.
    template <typename T> bool Unload(AssetHandle<T> handle) {
        return CheckOwner(handle.GetOwner()) &&
               UnloadRaw(handle.GetIndex(), handle.GetGeneration(), std::type_index(typeid(T)));
    }

    // P19: re-reads the asset's source file and replaces its content in place.
    // Handles and pointers obtained from Get() stay valid and observe the new
    // content. On failure (stale handle, unreadable or undecodable file) the
    // asset is left exactly as it was and `error` says why. A placeholder whose
    // file has since become valid is replaced by the loaded content. Textures
    // keep their sampling filter.
    template <typename T> bool Reload(AssetHandle<T> handle, std::string &error) {
        if (!CheckOwner(handle.GetOwner())) {
            error = "handle belongs to another asset manager";
            return false;
        }
        return ReloadRaw(handle.GetIndex(), handle.GetGeneration(), std::type_index(typeid(T)),
                         error);
    }

    // The resolved file behind a handle (empty when stale or rejected).
    template <typename T> std::filesystem::path GetSourceFile(AssetHandle<T> handle) const {
        return handle.GetOwner() == GetOwnerId()
                   ? SourceFileRaw(handle.GetIndex(), handle.GetGeneration(),
                                   std::type_index(typeid(T)))
                   : std::filesystem::path{};
    }

    template <typename T> std::uint32_t GetReferenceCount(AssetHandle<T> handle) const {
        return handle.GetOwner() == GetOwnerId()
                   ? GetReferenceCountRaw(handle.GetIndex(), handle.GetGeneration(),
                                          std::type_index(typeid(T)))
                   : 0;
    }

    std::uint64_t GetLiveAssetCount() const noexcept;
    // Number of source files this manager has read from disk (diagnostics and
    // tests: a cache hit does not read).
    std::uint64_t GetSourceReadCount() const noexcept;
    // Process-unique id stamped into every handle this manager issues.
    std::uint32_t GetOwnerId() const noexcept;

    // Releases every cached asset. Handles become stale (and stay stale after
    // the manager loads again); count becomes zero.
    void Shutdown() noexcept;

    // Environment override, working-directory assets/, executable assets/, and
    // the packaged share/GameEngine/assets location, in that order.
    static std::filesystem::path ResolveRoot();

  private:
    friend class AsyncAssetLoader;
    struct Impl;
    struct RawHandle {
        std::uint32_t index = 0;
        std::uint32_t generation = 0;
    };

    bool ResolveManifestId(std::string_view id, std::string &path, std::string &error) const;
    std::uint64_t ManifestRevision() const noexcept;
    RawHandle FindCached(std::string_view path, std::type_index type);
    RawHandle CommitDecoded(std::string_view path, Detail::DecodedAsset decoded);
    RawHandle LoadModel(std::string_view path);
    RawHandle LoadTexture(std::string_view relativePath);
    RawHandle LoadText(std::string_view relativePath);
    RawHandle LoadAudio(std::string_view relativePath);
    RawHandle LoadJson(std::string_view relativePath);

    std::string CacheKey(std::string_view relativePath) const;
    bool CheckOwner(std::uint32_t owner) const noexcept;
    RawHandle InsertAsset(std::string_view relativePath, std::type_index type,
                          std::shared_ptr<void> asset);
    void DestroySlot(std::size_t index) noexcept;

    void *GetRaw(std::uint32_t index, std::uint32_t generation, std::type_index type) noexcept;
    const void *GetRaw(std::uint32_t index, std::uint32_t generation,
                       std::type_index type) const noexcept;
    bool ReleaseRaw(std::uint32_t index, std::uint32_t generation, std::type_index type);
    bool UnloadRaw(std::uint32_t index, std::uint32_t generation, std::type_index type);
    std::uint32_t GetReferenceCountRaw(std::uint32_t index, std::uint32_t generation,
                                       std::type_index type) const;
    bool ReloadRaw(std::uint32_t index, std::uint32_t generation, std::type_index type,
                   std::string &error);
    std::filesystem::path SourceFileRaw(std::uint32_t index, std::uint32_t generation,
                                        std::type_index type) const;

    std::unique_ptr<Impl> m_Impl;
};

} // namespace Engine::Assets
