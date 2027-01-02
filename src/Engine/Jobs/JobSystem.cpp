#include "Engine/Jobs/JobSystem.hpp"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#if defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif
namespace Engine::Jobs {
namespace {
thread_local const void *workerPool = nullptr;
// Workers run background work (decoding, navigation builds). On Linux they use
// SCHED_BATCH: same fair share of CPU, but a worker woken by Submit never
// preempts the submitting (main) thread. Without this, the OpenWorld strict
// capture saw 1.5-1.7 ms main-thread preemptions right after submitting a
// navigation build. Best effort: needs no privileges; failure is ignored.
void UseBackgroundScheduling() noexcept {
#if defined(__linux__)
    sched_param param{};
    param.sched_priority = 0;
    (void)pthread_setschedparam(pthread_self(), SCHED_BATCH, &param);
#endif
}
} // namespace
struct JobSystem::Impl {
    mutable std::mutex mutex;
    std::condition_variable available, idle;
    std::deque<std::function<void()>> queue, high;
    std::vector<std::thread> threads;
    Statistics stats;
    std::size_t capacity;
    bool stopping = false;
    explicit Impl(std::size_t cap) : capacity(cap) {}
    void Run() {
        workerPool = this;
        UseBackgroundScheduling();
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                available.wait(lock, [&] { return stopping || !queue.empty() || !high.empty(); });
                if (queue.empty() && high.empty())
                    break;
                auto &next = high.empty() ? queue : high;
                job = std::move(next.front());
                next.pop_front();
                --stats.queued;
                ++stats.running;
            }
            job();
            {
                std::lock_guard<std::mutex> lock(mutex);
                --stats.running;
                ++stats.completed;
                if (stats.queued == 0 && stats.running == 0)
                    idle.notify_all();
            }
        }
        workerPool = nullptr;
    }
};
JobSystem::JobSystem(std::size_t workers, std::size_t capacity) {
    if (workers == 0 || workers > 64 || capacity == 0 || capacity > 1000000)
        throw std::invalid_argument("invalid job pool limits");
    m_Impl = std::make_unique<Impl>(capacity);
    try {
        for (std::size_t i = 0; i < workers; ++i)
            m_Impl->threads.emplace_back([p = m_Impl.get()] { p->Run(); });
    } catch (...) {
        Shutdown();
        throw;
    }
}
JobSystem::~JobSystem() { Shutdown(); }
std::shared_future<void> JobSystem::Submit(std::function<void()> job) {
    auto future = TrySubmit(std::move(job));
    if (!future.valid()) {
        std::lock_guard<std::mutex> lock(m_Impl->mutex);
        if (m_Impl->stopping)
            throw std::logic_error("job pool stopped");
        throw std::runtime_error("job queue full");
    }
    return future;
}
std::shared_future<void> JobSystem::TrySubmit(std::function<void()> job, Priority priority) {
    if (!job)
        throw std::invalid_argument("empty job");
    auto p = m_Impl.get();
    auto task = std::make_shared<std::packaged_task<void()>>([p, job = std::move(job)] {
        try {
            job();
        } catch (...) {
            {
                std::lock_guard<std::mutex> lock(p->mutex);
                ++p->stats.failed;
            }
            throw;
        }
    });
    auto future = task->get_future().share();
    {
        std::lock_guard<std::mutex> lock(p->mutex);
        if (p->stopping || p->stats.queued >= p->capacity)
            return {};
        auto &queue = priority == Priority::High ? p->high : p->queue;
        queue.emplace_back([task] { (*task)(); });
        ++p->stats.submitted;
        ++p->stats.queued;
    }
    p->available.notify_one();
    return future;
}
void JobSystem::WaitIdle() {
    auto &p = *m_Impl;
    if (workerPool == &p)
        throw std::logic_error("worker cannot wait for its own pool");
    std::unique_lock<std::mutex> lock(p.mutex);
    p.idle.wait(lock, [&] { return p.stats.queued == 0 && p.stats.running == 0; });
}
void JobSystem::Shutdown() {
    if (!m_Impl)
        return;
    auto &p = *m_Impl;
    if (workerPool == &p)
        throw std::logic_error("worker cannot shut down its pool");
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.stopping = true;
    }
    p.available.notify_all();
    for (auto &t : p.threads)
        if (t.joinable())
            t.join();
    p.threads.clear();
}
Statistics JobSystem::GetStatistics() const {
    std::lock_guard<std::mutex> lock(m_Impl->mutex);
    return m_Impl->stats;
}
} // namespace Engine::Jobs
