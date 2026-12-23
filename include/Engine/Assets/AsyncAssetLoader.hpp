#pragma once
#include "AssetManager.hpp"
#include "Engine/Jobs/JobSystem.hpp"
#include <memory>
#include <string>
#include <typeindex>
namespace Engine::Assets {
using AsyncTicket = std::uint64_t;
enum class AsyncState { Invalid, Decoding, AwaitingUpload, Ready, Failed };
struct AsyncLimits {
    std::size_t maxAssetBytes = 8u * 1024u * 1024u, maxPendingBytes = 64u * 1024u * 1024u,
                maxRequests = 256;
};
struct UploadBudget {
    std::size_t maxUploads = 8, maxBytes = 1024u * 1024u;
    double maxMilliseconds = 2;
};
struct AsyncStatistics {
    std::size_t pending = 0, reservedBytes = 0, peakReservedBytes = 0, uploads = 0,
                uploadedBytes = 0;
    std::uint64_t cancelled = 0, failed = 0, budgetOverruns = 0;
    double pumpMilliseconds = 0;
};
// Main-thread owner; workers touch only CPU payloads, never this cache or GL.
// Jobs/cache must outlive the loader. Shutdown joins only this loader's jobs.
class AsyncAssetLoader {
  public:
    AsyncAssetLoader(AssetManager &cache, Jobs::JobSystem &jobs, AsyncLimits limits = {});
    ~AsyncAssetLoader();
    AsyncAssetLoader(const AsyncAssetLoader &) = delete;
    AsyncAssetLoader &operator=(const AsyncAssetLoader &) = delete;
    template <class T> AsyncTicket Request(std::string path) {
        return RequestRaw(std::move(path), typeid(T));
    }
    AsyncState GetState(AsyncTicket ticket) const;
    std::string GetError(AsyncTicket ticket) const;
    // Transfers the ready cache reference to the caller, invalidating ticket.
    template <class T> AssetHandle<T> Take(AsyncTicket ticket) {
        const auto raw = TakeRaw(ticket, typeid(T));
        return AssetHandle<T>(raw.first, raw.second, GetOwnerId());
    }
    bool Cancel(AsyncTicket ticket);
    AsyncStatistics Pump(UploadBudget budget = {});
    AsyncStatistics GetStatistics() const;
    void Shutdown();

  private:
    AsyncTicket RequestRaw(std::string path, std::type_index type);
    std::pair<std::uint32_t, std::uint32_t> TakeRaw(AsyncTicket, std::type_index);
    std::uint32_t GetOwnerId() const;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Assets
