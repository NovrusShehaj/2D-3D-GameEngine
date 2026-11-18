#include "Engine/Assets/AsyncAssetLoader.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Core/LogHistory.hpp"
#include "Engine/Jobs/JobSystem.hpp"
#include "Engine/Memory/Memory.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#if defined(__linux__)
#include <sched.h>
#endif
#include <thread>
using namespace Engine;
void Need(bool b, const char *s) {
    if (!b)
        throw std::runtime_error(s);
}
int main() {
    try {
        {
            Jobs::JobSystem bounded(1, 1);
            std::promise<void> entered, release;
            auto gate = release.get_future().share();
            auto started = entered.get_future();
            auto first = bounded.Submit([&entered, gate] {
                entered.set_value();
                gate.wait();
            });
            started.wait();
            unsigned drained = 0;
            auto queued = bounded.Submit([&] { ++drained; });
            bool full = false;
            try {
                bounded.Submit([] {});
            } catch (const std::runtime_error &) {
                full = true;
            }
            release.set_value();
            bounded.Shutdown();
            first.get();
            queued.get();
            Need(full && drained == 1, "bounded shutdown lost queued work");
        }
#if defined(__linux__)
        {
            // Workers are background threads that never wakeup-preempt the
            // submitter (SCHED_BATCH), so streaming submits do not stall it.
            Jobs::JobSystem background(2);
            int policy = -1;
            background.Submit([&policy] { policy = sched_getscheduler(0); }).get();
            Need(policy == SCHED_BATCH, "job workers are not background (SCHED_BATCH) threads");
            Need(sched_getscheduler(0) == SCHED_OTHER, "submitting thread policy changed");
        }
#endif
        Jobs::JobSystem jobs(4, 4096);
        Log::SetSink([](Log::Level, std::string_view) {});
        std::atomic<unsigned> sum{0};
        std::vector<std::shared_future<void>> tasks;
        for (unsigned i = 0; i < 2000; ++i)
            tasks.push_back(jobs.Submit([&sum, i] {
                sum.fetch_add(i);
                Log::Info("worker ", i);
            }));
        auto failed = jobs.Submit([] { throw std::runtime_error("intentional worker exception"); });
        bool propagated = false;
        try {
            failed.get();
        } catch (const std::runtime_error &) {
            propagated = true;
        }
        jobs.WaitIdle();
        for (auto &f : tasks)
            f.get();
        Need(sum == 1999000 && propagated, "job result mismatch");
        Need(jobs.GetStatistics().completed == 2001 && jobs.GetStatistics().failed == 1,
             "job statistics mismatch");
        auto nested = jobs.Submit([&] {
            bool rejected = false;
            try {
                jobs.WaitIdle();
            } catch (const std::logic_error &) {
                rejected = true;
            }
            Need(rejected, "nested deadlock not rejected");
        });
        nested.get();
        unsigned mutableCount = 0;
        Log::SetSink([counter = 0u, &mutableCount](Log::Level, std::string_view) mutable {
            mutableCount = ++counter;
        });
        Log::Info("first");
        Log::Info("second");
        Need(mutableCount == 2, "sink callback state not retained");
        const auto backings = Memory::GetLiveBackingCount();
        for (unsigned i = 0; i < 1000; ++i)
            tasks.push_back(jobs.Submit([] {
                LinearAllocator arena(4096);
                PoolAllocator pool(32, 8, 1024);
                Need(arena.Allocate(32, 8) && pool.Allocate(32, 8), "worker allocator failed");
            }));
        jobs.WaitIdle();
        Need(Memory::GetLiveBackingCount() == backings, "worker allocator backing leak");
        Log::History history(64);
        history.Attach();
        std::atomic<unsigned> calls{0};
        for (unsigned i = 0; i < 1000; ++i)
            tasks.push_back(jobs.Submit([&] {
                Log::SetLevel(Log::Level::Info);
                Log::SetSink([&](Log::Level, std::string_view) { ++calls; });
                Log::Info("concurrent sink");
            }));
        jobs.WaitIdle();
        history.Detach();
        Need(calls > 0, "sink never invoked");
        Log::SetSink([](Log::Level, std::string_view) {});
        const auto root =
            std::filesystem::temp_directory_path() /
            ("jobs-assets-" +
             std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(root);
        std::ofstream(root / "text.txt") << "payload";
        std::ofstream(root / "data.json") << "{\"value\":42}";
        std::ofstream(root / "bad.json") << "{";
        Assets::AssetManager cache(nullptr, root);
        Assets::AsyncAssetLoader loader(cache, jobs, {65536, 4u * 1024u * 1024u, 64});
        std::mt19937 random(2022);
        std::vector<Assets::AsyncTicket> tickets;
        unsigned taken = 0;
        for (unsigned cycle = 0; cycle < 100; ++cycle) {
            for (unsigned i = 0; i < 16; ++i)
                tickets.push_back(loader.Request<Assets::TextAsset>("text.txt"));
            for (auto t : tickets)
                if (random() % 3 == 0)
                    loader.Cancel(t);
            jobs.WaitIdle();
            loader.Pump({64, 65536, 100});
            for (auto t : tickets)
                if (loader.GetState(t) == Assets::AsyncState::Ready) {
                    auto h = loader.Take<Assets::TextAsset>(t);
                    Need(cache.Get(h)->GetText() == "payload", "wrong async text");
                    Need(cache.Release(h), "async release failed");
                    ++taken;
                }
            tickets.clear();
            Need(cache.GetLiveAssetCount() == 0, "cache leak");
            Need(loader.GetStatistics().reservedBytes == 0, "reservation leak");
        }
        std::ofstream(root / "deep.json")
            << std::string(10000, '[') + "0" + std::string(10000, ']');
        auto deep = loader.Request<Assets::JsonAsset>("deep.json");
        jobs.WaitIdle();
        loader.Pump({16, 65536, 100});
        Need(loader.GetState(deep) == Assets::AsyncState::Failed, "deep JSON was not rejected");
        loader.Cancel(deep);
        auto json = loader.Request<Assets::JsonAsset>("data.json"),
             bad = loader.Request<Assets::JsonAsset>("bad.json");
        jobs.WaitIdle();
        loader.Pump({16, 65536, 100});
        auto h = loader.Take<Assets::JsonAsset>(json);
        Need(cache.Get(h)->GetNumber("value") == 42, "JSON decode failed");
        cache.Release(h);
        Need(loader.GetState(bad) == Assets::AsyncState::Failed && !loader.GetError(bad).empty(),
             "malformed JSON accepted");
        loader.Cancel(bad);
        bool escape = false;
        try {
            loader.Request<Assets::TextAsset>("../escape");
        } catch (const std::invalid_argument &) {
            escape = true;
        }
        Need(escape, "path escape accepted");
        auto missingModel = cache.Load<Assets::ModelAsset>("missing.glb");
        Need(cache.Get(missingModel) && cache.Get(missingModel)->IsPlaceholder() &&
                 !cache.Get(missingModel)->GetModel(),
             "missing model placeholder contract");
        cache.Release(missingModel);
        {
            auto resident = cache.Load<Assets::TextAsset>("text.txt");
            Assets::AsyncAssetLoader bounded(cache, jobs, {65536, 3u * 65536u, 8});
            bounded.Request<Assets::JsonAsset>("data.json");
            const auto cached = bounded.Request<Assets::TextAsset>("text.txt");
            Need(bounded.GetState(cached) == Assets::AsyncState::Ready,
                 "resident hit was blocked by pending reservations");
            bool full = false;
            try {
                bounded.Request<Assets::JsonAsset>("bad.json");
            } catch (const std::runtime_error &) {
                full = true;
            }
            Need(full && bounded.GetStatistics().reservedBytes == 3u * 65536u,
                 "pending reservation limit not enforced");
            cache.Release(bounded.Take<Assets::TextAsset>(cached));
            cache.Release(resident);
            bounded.Shutdown();
            Need(bounded.GetStatistics().reservedBytes == 0, "bounded loader shutdown leak");
        }
        auto previous = cache.Load<Assets::TextAsset>("text.txt");
        cache.Shutdown();
        auto fresh = cache.Load<Assets::TextAsset>("text.txt");
        Need(previous != fresh && cache.Get(previous) == nullptr,
             "shutdown reused a stale asset generation");
        cache.Release(fresh);
        loader.Request<Assets::TextAsset>("text.txt");
        loader.Shutdown();
        Need(loader.GetStatistics().reservedBytes == 0, "shutdown reservation leak");
        jobs.Shutdown();
        bool stopped = false;
        try {
            jobs.Submit([] {});
        } catch (const std::logic_error &) {
            stopped = true;
        }
        Need(stopped, "stopped pool accepted job");
        std::filesystem::remove_all(root);
        Log::ResetSink();
        std::cout << "job/async stress passed; completed=" << jobs.GetStatistics().completed
                  << " transferred=" << taken << "\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
