#include "Engine/Assets/AsyncAssetLoader.hpp"
#include "DecodedAsset.hpp"
#include <atomic>
#include <chrono>
#include <map>
#include <stdexcept>
#include <thread>
namespace Engine::Assets {
namespace {
using Clock = std::chrono::steady_clock;
Detail::AssetKind Kind(std::type_index t) {
    using Detail::AssetKind;
    if (t == typeid(TextAsset))
        return AssetKind::Text;
    if (t == typeid(JsonAsset))
        return AssetKind::Json;
    if (t == typeid(TextureAsset))
        return AssetKind::Texture;
    if (t == typeid(AudioAsset))
        return AssetKind::Audio;
    if (t == typeid(ModelAsset))
        return AssetKind::Model;
    throw std::invalid_argument("unsupported async asset type");
}
} // namespace
struct AsyncAssetLoader::Impl {
    struct Result {
        std::atomic<bool> cancel{false};
        Detail::DecodedAsset decoded;
    };
    struct Entry {
        std::string path, error;
        std::type_index type{typeid(void)};
        std::shared_ptr<Result> result;
        std::shared_future<void> future;
        AsyncState state = AsyncState::Decoding;
        std::uint32_t index = 0, generation = 0;
        std::uint64_t manifestRevision = 0;
    };
    AssetManager &cache;
    Jobs::JobSystem &jobs;
    AsyncLimits limits;
    std::map<AsyncTicket, Entry> entries;
    std::vector<Entry> retired;
    AsyncStatistics stats;
    AsyncTicket next = 1;
    bool stopped = false;
    const std::thread::id owner = std::this_thread::get_id();
    Impl(AssetManager &c, Jobs::JobSystem &j, AsyncLimits l) : cache(c), jobs(j), limits(l) {}
    void Check() const {
        if (std::this_thread::get_id() != owner)
            throw std::logic_error("async loader requires owner thread");
    }
    std::size_t Reservation() const { return limits.maxAssetBytes * 3; }
    void Collect() {
        for (auto i = retired.begin(); i != retired.end();) {
            if (i->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                stats.reservedBytes -= Reservation();
                i = retired.erase(i);
            } else
                ++i;
        }
    }
};
AsyncAssetLoader::AsyncAssetLoader(AssetManager &cache, Jobs::JobSystem &jobs, AsyncLimits l) {
    if (l.maxAssetBytes == 0 || l.maxAssetBytes > 64u * 1024u * 1024u ||
        l.maxPendingBytes < l.maxAssetBytes * 3 || l.maxRequests == 0 || l.maxRequests > 100000)
        throw std::invalid_argument("invalid async limits");
    m_Impl = std::make_unique<Impl>(cache, jobs, l);
}
AsyncAssetLoader::~AsyncAssetLoader() { Shutdown(); }
std::uint32_t AsyncAssetLoader::GetOwnerId() const {
    return m_Impl ? m_Impl->cache.GetOwnerId() : 0;
}
AsyncTicket AsyncAssetLoader::RequestRaw(std::string path, std::type_index type) {
    auto &p = *m_Impl;
    p.Check();
    p.Collect();
    if (p.stopped)
        throw std::logic_error("async loader stopped");
    const auto kind = Kind(type);
    if (p.entries.size() + p.retired.size() >= p.limits.maxRequests)
        throw std::runtime_error("async pending budget exhausted");
    std::filesystem::path resolved;
    if (!p.cache.ResolvePath(path, resolved))
        throw std::invalid_argument("asset path rejected");
    Impl::Entry e;
    e.path = std::move(path);
    e.type = type;
    e.manifestRevision = p.cache.ManifestRevision();
    const auto id = p.next++;
    auto [it, ok] = p.entries.emplace(id, std::move(e));
    (void)ok;
    auto &entry = it->second;
    try {
        const auto cached = p.cache.FindCached(entry.path, type);
        if (cached.index != 0) {
            entry.index = cached.index;
            entry.generation = cached.generation;
            entry.state = AsyncState::Ready;
            return id;
        }
        if (p.Reservation() > p.limits.maxPendingBytes - p.stats.reservedBytes)
            throw std::runtime_error("async pending budget exhausted");
        entry.result = std::make_shared<Impl::Result>();
        entry.future = p.jobs.Submit([result = entry.result, root = p.cache.GetRoot(),
                                      path = entry.path, kind, limit = p.limits.maxAssetBytes] {
            if (!result->cancel.load()) {
                auto decoded = Detail::DecodeAsset(root, kind, path, limit);
                if (!result->cancel.load())
                    result->decoded = std::move(decoded);
            }
        });
    } catch (...) {
        p.entries.erase(it);
        throw;
    }
    p.stats.reservedBytes += p.Reservation();
    p.stats.peakReservedBytes = std::max(p.stats.peakReservedBytes, p.stats.reservedBytes);
    return id;
}
AsyncState AsyncAssetLoader::GetState(AsyncTicket id) const {
    const auto &p = *m_Impl;
    p.Check();
    auto i = p.entries.find(id);
    return i == p.entries.end() ? AsyncState::Invalid : i->second.state;
}
std::string AsyncAssetLoader::GetError(AsyncTicket id) const {
    const auto &p = *m_Impl;
    p.Check();
    auto i = p.entries.find(id);
    return i == p.entries.end() ? "invalid async ticket" : i->second.error;
}
std::pair<std::uint32_t, std::uint32_t> AsyncAssetLoader::TakeRaw(AsyncTicket id,
                                                                  std::type_index type) {
    auto &p = *m_Impl;
    p.Check();
    auto i = p.entries.find(id);
    if (i == p.entries.end() || i->second.type != type || i->second.state != AsyncState::Ready ||
        !p.cache.GetRaw(i->second.index, i->second.generation, type))
        throw std::invalid_argument("async asset not ready or type mismatch");
    const auto out = std::make_pair(i->second.index, i->second.generation);
    p.entries.erase(i);
    return out;
}
bool AsyncAssetLoader::Cancel(AsyncTicket id) {
    auto &p = *m_Impl;
    p.Check();
    auto i = p.entries.find(id);
    if (i == p.entries.end())
        return false;
    auto &e = i->second;
    if (e.state == AsyncState::Ready)
        p.cache.ReleaseRaw(e.index, e.generation, e.type);
    else if (e.state == AsyncState::Decoding || e.state == AsyncState::AwaitingUpload) {
        e.result->cancel.store(true);
        p.retired.push_back(std::move(e));
    }
    p.entries.erase(i);
    ++p.stats.cancelled;
    p.Collect();
    return true;
}
AsyncStatistics AsyncAssetLoader::Pump(UploadBudget b) {
    auto &p = *m_Impl;
    p.Check();
    if (!std::isfinite(b.maxMilliseconds) || b.maxMilliseconds <= 0 || b.maxUploads == 0 ||
        b.maxBytes == 0)
        throw std::invalid_argument("invalid upload budget");
    const auto start = Clock::now();
    p.stats.uploads = 0;
    p.stats.uploadedBytes = 0;
    p.Collect();
    for (auto &[id, e] : p.entries) {
        (void)id;
        if (e.state == AsyncState::Decoding &&
            e.future.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                e.future.get();
                e.error = e.result->decoded.error;
            } catch (const std::exception &ex) {
                e.error = ex.what();
            }
            if (e.error.empty())
                e.state = AsyncState::AwaitingUpload;
            else {
                e.state = AsyncState::Failed;
                ++p.stats.failed;
                e.result.reset();
                p.stats.reservedBytes -= p.Reservation();
            }
        }
        if (e.state != AsyncState::AwaitingUpload)
            continue;
        if (e.manifestRevision != p.cache.ManifestRevision()) {
            e.error = "asset manifest changed during decode";
            e.state = AsyncState::Failed;
            ++p.stats.failed;
            e.result.reset();
            p.stats.reservedBytes -= p.Reservation();
            continue;
        }
        auto &d = e.result->decoded;
        if (p.stats.uploads >= b.maxUploads ||
            std::chrono::duration<double, std::milli>(Clock::now() - start).count() >=
                b.maxMilliseconds)
            break;
        // Another request may have published the same asset since this decode began.
        auto cached = p.cache.FindCached(e.path, e.type);
        const auto bytes = cached.index != 0 ? 0 : d.gpuBytes;
        if (bytes > b.maxBytes) {
            e.error = "asset exceeds per-frame upload bytes; cook smaller chunks";
            e.state = AsyncState::Failed;
            ++p.stats.failed;
            e.result.reset();
            p.stats.reservedBytes -= p.Reservation();
            continue;
        }
        if (bytes > b.maxBytes - p.stats.uploadedBytes)
            break;
        try {
            auto raw = cached.index != 0 ? cached : p.cache.CommitDecoded(e.path, std::move(d));
            e.index = raw.index;
            e.generation = raw.generation;
            e.state = AsyncState::Ready;
            ++p.stats.uploads;
            p.stats.uploadedBytes += bytes;
        } catch (const std::exception &ex) {
            e.error = ex.what();
            e.state = AsyncState::Failed;
            ++p.stats.failed;
        }
        e.result.reset();
        p.stats.reservedBytes -= p.Reservation();
    }
    p.stats.pumpMilliseconds =
        std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    if (p.stats.pumpMilliseconds > b.maxMilliseconds)
        ++p.stats.budgetOverruns;
    return GetStatistics();
}
AsyncStatistics AsyncAssetLoader::GetStatistics() const {
    const auto &p = *m_Impl;
    p.Check();
    auto out = p.stats;
    out.pending = p.retired.size();
    for (const auto &[id, e] : p.entries) {
        (void)id;
        if (e.state == AsyncState::Decoding || e.state == AsyncState::AwaitingUpload)
            ++out.pending;
    }
    return out;
}
void AsyncAssetLoader::Shutdown() {
    if (!m_Impl)
        return;
    auto &p = *m_Impl;
    p.Check();
    while (!p.entries.empty())
        Cancel(p.entries.begin()->first);
    for (auto &e : p.retired)
        e.future.wait();
    p.Collect();
    p.stopped = true;
}
} // namespace Engine::Assets
