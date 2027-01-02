#include "Engine/World/WorldStreaming.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <future>
#include <limits>
#include <map>
#include <new>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
namespace Engine::World {
namespace {
using Clock = std::chrono::steady_clock;
void Valid(Position p) {
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) || std::abs(p.x) > 1e12 ||
        std::abs(p.y) > 1e12 || std::abs(p.z) > 1e12)
        throw std::invalid_argument("world coordinate limit");
}
double Distance(CellKey k, double size, Position p) {
    const double x = double(k.x) * size, z = double(k.z) * size;
    const double dx = std::max({x - p.x, 0.0, p.x - (x + size)}),
                 dz = std::max({z - p.z, 0.0, p.z - (z + size)});
    return std::sqrt(dx * dx + dz * dz);
}
} // namespace
Vec3 Position::RelativeTo(Position o) const {
    Valid(*this);
    Valid(o);
    return {float(x - o.x), float(y - o.y), float(z - o.z)};
}
std::string CellName(CellKey key) {
    return "cells/" + std::to_string(key.x) + "_" + std::to_string(key.z) + ".cell";
}
struct WorldStreamer::Impl {
    struct Result {
        std::atomic<bool> cancelled{false};
        std::shared_ptr<CellPayload> payload;
        // Worker-side classification. Archive content validation and decoded
        // payload/budget failures are permanent for an immutable archive;
        // archive I/O and allocation failures remain retryable.
        std::atomic_bool decodeInvalid{false};
    };
    struct Pending {
        std::shared_future<void> future;
        std::shared_ptr<Result> result;
    };
    struct Live {
        std::shared_ptr<const CellPayload> payload;
        CellResource resource;
        std::size_t bytes;
    };
    std::shared_ptr<const Assets::PackedArchive> archive;
    Jobs::JobSystem &jobs;
    StreamingBackend backend;
    StreamingConfig config;
    std::map<CellKey, Pending> pending;
    std::map<CellKey, Live> live;
    // Permanent cooked-data or archive-validation failures remain quarantined.
    // Transient backend/archive-I/O failures use a bounded per-cell exponential
    // backoff so a temporary resource shortage cannot delete a cell for the
    // streamer's lifetime or turn into a per-frame hot loop.
    std::set<CellKey> quarantined;
    struct TransientFailure {
        unsigned attempts = 0;
        Clock::time_point retryAfter;
    };
    std::map<CellKey, TransientFailure> transientFailures;
    std::string lastError;
    StreamingTelemetry stats;
    Position origin;
    bool stopped = false;
    const std::thread::id owner = std::this_thread::get_id();
    Impl(std::shared_ptr<const Assets::PackedArchive> a, Jobs::JobSystem &j, StreamingBackend b,
         StreamingConfig c)
        : archive(std::move(a)), jobs(j), backend(std::move(b)), config(c) {}
    void Check() const {
        if (std::this_thread::get_id() != owner)
            throw std::logic_error("streamer requires owner thread");
    }
    bool Has(CellKey key) const {
        const auto &e = archive->GetEntries();
        const auto name = CellName(key);
        auto i = std::lower_bound(e.begin(), e.end(), name,
                                  [](const auto &a, const auto &b) { return a.name < b; });
        return i != e.end() && i->name == name;
    }
    std::size_t Reserved() const { return pending.size() * config.maxCellBytes * 2; }
    bool CanRetry(const CellKey &key, Clock::time_point now) const {
        if (quarantined.count(key))
            return false;
        const auto it = transientFailures.find(key);
        return it == transientFailures.end() || now >= it->second.retryAfter;
    }
    void RecordPermanentFailure(const CellKey &key, const char *message) {
        transientFailures.erase(key);
        quarantined.insert(key);
        ++stats.failures;
        lastError = message;
    }
    void RecordTransientFailure(const CellKey &key, const std::string &message) {
        auto &failure = transientFailures[key];
        // Exponential backoff is per cell: 100 ms, 200 ms, 400 ms ... capped
        // at 30 seconds. Other cells remain eligible in the same frame.
        const unsigned shift = std::min(failure.attempts, 9u);
        const auto delay = std::chrono::milliseconds(std::min<unsigned>(30000u, 100u << shift));
        failure.retryAfter = Clock::now() + delay;
        if (failure.attempts < 31u)
            ++failure.attempts;
        ++stats.failures;
        lastError = message;
    }
    bool Within(CellKey key, const std::vector<StreamingVolume> &volumes, bool unloading) const {
        for (const auto &v : volumes)
            if (Distance(key, config.cellSize, v.center) <=
                (unloading ? v.unloadRadius : v.loadRadius))
                return true;
        return false;
    }
};
WorldStreamer::WorldStreamer(std::shared_ptr<const Assets::PackedArchive> a, Jobs::JobSystem &j,
                             StreamingBackend b, StreamingConfig c) {
    if (!a || !b.upload || !b.rebase || !std::isfinite(c.cellSize) || c.cellSize <= 0 ||
        c.minX > c.maxX || c.minZ > c.maxZ || std::abs(double(c.minX)) > 1000000 ||
        std::abs(double(c.maxX)) > 1000000 || std::abs(double(c.minZ)) > 1000000 ||
        std::abs(double(c.maxZ)) > 1000000 || c.maxCellBytes == 0 ||
        c.maxCellBytes > 64u * 1024u * 1024u || c.maxConcurrent == 0 || c.maxConcurrent > 32 ||
        c.maxResidentCells == 0 || c.maxResidentCells > 4096 || c.maxUploadsPerFrame == 0 ||
        c.maxUploadBytes == 0 || c.maxCellBytes * 2 > c.memoryCeiling ||
        !std::isfinite(c.mainThreadMilliseconds) || c.mainThreadMilliseconds <= 0 ||
        !std::isfinite(c.originThreshold) || !std::isfinite(c.originGrid) || c.originGrid <= 0 ||
        c.originThreshold < c.originGrid)
        throw std::invalid_argument("invalid streaming configuration");
    m_Impl = std::make_unique<Impl>(std::move(a), j, std::move(b), c);
}
WorldStreamer::~WorldStreamer() { Shutdown(); }
StreamingTelemetry WorldStreamer::Update(const std::vector<StreamingVolume> &volumes) {
    auto &p = *m_Impl;
    p.Check();
    if (p.stopped)
        throw std::logic_error("streamer stopped");
    if (volumes.size() > 8)
        throw std::invalid_argument("too many streaming volumes");
    for (const auto &v : volumes) {
        Valid(v.center);
        if (!std::isfinite(v.loadRadius) || !std::isfinite(v.unloadRadius) || v.loadRadius < 0 ||
            v.unloadRadius <= v.loadRadius || v.unloadRadius / p.config.cellSize > 32)
            throw std::invalid_argument("invalid streaming radius");
    }
    const auto start = Clock::now();
    p.stats.uploadedBytes = 0;
    const auto elapsed = [&] {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };
    const auto available = [&] { return elapsed() < p.config.mainThreadMilliseconds; };
    // Bounded desired-cell enumeration: no scan over the whole world catalog.
    std::set<CellKey> wanted;
    for (const auto &v : volumes) {
        const auto minX = std::max<double>(
            p.config.minX, std::floor((v.center.x - v.loadRadius) / p.config.cellSize));
        const auto maxX = std::min<double>(
            p.config.maxX, std::floor((v.center.x + v.loadRadius) / p.config.cellSize));
        const auto minZ = std::max<double>(
            p.config.minZ, std::floor((v.center.z - v.loadRadius) / p.config.cellSize));
        const auto maxZ = std::min<double>(
            p.config.maxZ, std::floor((v.center.z + v.loadRadius) / p.config.cellSize));
        if (minX > maxX || minZ > maxZ)
            continue;
        for (auto x = std::int32_t(minX); x <= std::int32_t(maxX); ++x)
            for (auto z = std::int32_t(minZ); z <= std::int32_t(maxZ); ++z) {
                CellKey key{x, z};
                if (p.Within(key, volumes, false) && p.Has(key))
                    wanted.insert(key);
                if (wanted.size() > p.config.maxResidentCells)
                    throw std::runtime_error("streaming volume exceeds resident cell budget");
            }
    }
    for (auto i = p.live.begin(); i != p.live.end();) {
        if (!p.Within(i->first, volumes, true)) {
            p.stats.residentBytes -= i->second.bytes;
            i = p.live.erase(i);
            ++p.stats.unloads;
        } else
            ++i;
        if (!available())
            break;
    }
    for (auto &[key, e] : p.pending)
        if (!p.Within(key, volumes, true))
            e.result->cancelled.store(true);
    if (!volumes.empty()) {
        const auto relative = volumes.front().center.RelativeTo(p.origin);
        // A due rebase may wait for budget, but never beyond twice the threshold.
        if (Length(relative) > p.config.originThreshold &&
            (available() || Length(relative) > 2 * p.config.originThreshold)) {
            Position next{
                std::floor(volumes.front().center.x / p.config.originGrid) * p.config.originGrid,
                std::floor(volumes.front().center.y / p.config.originGrid) * p.config.originGrid,
                std::floor(volumes.front().center.z / p.config.originGrid) * p.config.originGrid};
            p.backend.rebase(next.RelativeTo(p.origin));
            p.origin = next;
            ++p.stats.rebases;
        }
    }
    // Forward progress: one ready cell is always published per Update even if
    // the wall-clock budget is already spent (slow builds, loaded machines);
    // the overrun stays visible in budgetOverruns instead of starving streaming.
    std::size_t uploads = 0, requests = 0;
    for (auto i = p.pending.begin(); i != p.pending.end() && (available() || uploads == 0);) {
        auto &e = i->second;
        if (e.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++i;
            continue;
        }
        bool erase = e.result->cancelled.load();
        std::shared_ptr<CellPayload> payload;
        try {
            e.future.get();
            payload = e.result->payload;
            if (!payload)
                erase = true;
        } catch (const std::exception &ex) {
            // The worker marks archive content validation and malformed or
            // over-budget cooked data before rethrowing. Other worker exceptions
            // (notably archive I/O and transient resource exhaustion) are retryable.
            if (e.result->decodeInvalid.load())
                p.RecordPermanentFailure(i->first, ex.what());
            else
                p.RecordTransientFailure(i->first, ex.what());
            erase = true;
        }
        if (erase) {
            if (e.result->cancelled.load())
                ++p.stats.cancelled;
            i = p.pending.erase(i);
            continue;
        }
        if (payload->cpuBytes + payload->gpuBytes > p.config.maxCellBytes ||
            payload->gpuBytes > p.config.maxUploadBytes ||
            std::abs(double(payload->terrain.samples - 1) * payload->terrain.spacing -
                     p.config.cellSize) > 1e-4) {
            p.RecordPermanentFailure(i->first, "cell size or upload budget exceeded");
            i = p.pending.erase(i);
            continue;
        }
        if (uploads >= p.config.maxUploadsPerFrame ||
            payload->gpuBytes > p.config.maxUploadBytes - p.stats.uploadedBytes) {
            ++i;
            continue;
        }
        const auto key = i->first;
        CellResource resource;
        try {
            resource = p.backend.upload(key, payload, CellPosition(key).RelativeTo(p.origin));
        } catch (const std::exception &ex) {
            p.RecordTransientFailure(key, ex.what());
            i = p.pending.erase(i);
            continue;
        }
        const auto bytes = payload->cpuBytes + resource.bytes;
        // Reservation includes both the decoded and upload-owned working set. A
        // backend that returns more than the configured budget is a permanent
        // contract violation, not a transient upload failure.
        if (bytes > p.config.maxCellBytes ||
            bytes > p.config.memoryCeiling - p.stats.residentBytes -
                        (p.Reserved() - p.config.maxCellBytes * 2)) {
            p.RecordPermanentFailure(key, "resident payload exceeds reservation");
            i = p.pending.erase(i);
            continue;
        }
        p.live.emplace(key, Impl::Live{payload, std::move(resource), bytes});
        p.transientFailures.erase(key);
        p.stats.residentBytes += bytes;
        ++p.stats.loads;
        ++uploads;
        p.stats.uploadedBytes += payload->gpuBytes;
        i = p.pending.erase(i);
    }
    // One timestamp for this Update: retry eligibility is decided per cell but
    // read once, not once per candidate key.
    const auto retryNow = Clock::now();
    std::vector<CellKey> priority(wanted.begin(), wanted.end());
    const auto priorityDistance = [&](CellKey k) {
        double d = std::numeric_limits<double>::max();
        for (const auto &v : volumes)
            d = std::min(d, Distance(k, p.config.cellSize, v.center));
        return d;
    };
    std::stable_sort(priority.begin(), priority.end(), [&](CellKey a, CellKey b) {
        return priorityDistance(a) < priorityDistance(b);
    });
    for (auto key : priority) {
        if ((!available() && requests > 0) || p.pending.size() >= p.config.maxConcurrent ||
            p.live.size() + p.pending.size() >= p.config.maxResidentCells)
            break;
        if (p.live.count(key) || p.pending.count(key) || !p.CanRetry(key, retryNow))
            continue;
        const auto used = p.stats.residentBytes + p.Reserved();
        if (p.config.maxCellBytes * 2 > p.config.memoryCeiling - used)
            break;
        auto result = std::make_shared<Impl::Result>();
        auto future = p.jobs.TrySubmit(
            [archive = p.archive, key, result, maxBytes = p.config.maxCellBytes] {
                if (result->cancelled.load())
                    return;
                std::vector<unsigned char> bytes;
                try {
                    bytes = archive->Read(CellName(key), 64u * 1024u);
                } catch (const Assets::PackedArchiveContentError &) {
                    result->decodeInvalid.store(true);
                    throw;
                }
                std::shared_ptr<CellPayload> payload;
                try {
                    payload = DecodeCell(bytes, maxBytes);
                    if (payload->cpuBytes + payload->gpuBytes > maxBytes)
                        throw std::runtime_error("decoded cell budget exceeded");
                } catch (const std::bad_alloc &) {
                    throw; // transient resource exhaustion, not malformed content
                } catch (const std::exception &) {
                    result->decodeInvalid.store(true);
                    throw;
                }
                if (!result->cancelled.load())
                    result->payload = std::move(payload);
            },
            Jobs::Priority::High);
        if (!future.valid())
            break; // queue saturated; retry next update without claiming residency
        p.pending.emplace(key, Impl::Pending{std::move(future), std::move(result)});
        ++requests;
    }
    // Drop retry history for cells that are no longer wanted, pending or live.
    for (auto it = p.transientFailures.begin(); it != p.transientFailures.end();) {
        if (!wanted.count(it->first) && !p.pending.count(it->first) && !p.live.count(it->first))
            it = p.transientFailures.erase(it);
        else
            ++it;
    }
    p.stats.peakBytes = std::max(p.stats.peakBytes, p.stats.residentBytes + p.Reserved());
    p.stats.mainThreadMilliseconds = elapsed();
    if (p.stats.mainThreadMilliseconds > p.config.mainThreadMilliseconds)
        ++p.stats.budgetOverruns;
    return GetTelemetry();
}
std::vector<ResidentCell> WorldStreamer::GetResidentCells() const {
    const auto &p = *m_Impl;
    p.Check();
    std::vector<ResidentCell> out;
    for (const auto &[key, e] : p.live)
        out.push_back({key, e.payload.get(), &e.resource});
    return out;
}
Position WorldStreamer::GetOrigin() const {
    m_Impl->Check();
    return m_Impl->origin;
}
Position WorldStreamer::CellPosition(CellKey k) const {
    return {double(k.x) * m_Impl->config.cellSize, 0, double(k.z) * m_Impl->config.cellSize};
}
StreamingTelemetry WorldStreamer::GetTelemetry() const {
    const auto &p = *m_Impl;
    p.Check();
    auto t = p.stats;
    t.quarantinedCells = t.failedCells = p.quarantined.size();
    t.residentCells = p.live.size();
    t.pendingCells = p.pending.size();
    t.reservedBytes = p.Reserved();
    return t;
}
std::string WorldStreamer::GetLastError() const {
    m_Impl->Check();
    return m_Impl->lastError;
}
void WorldStreamer::Shutdown() {
    if (!m_Impl)
        return;
    auto &p = *m_Impl;
    p.Check();
    for (auto &[k, e] : p.pending) {
        (void)k;
        e.result->cancelled.store(true);
    }
    for (auto &[k, e] : p.pending) {
        (void)k;
        e.future.wait();
    }
    p.pending.clear();
    p.live.clear();
    p.stats.residentBytes = 0;
    p.stopped = true;
}
} // namespace Engine::World
