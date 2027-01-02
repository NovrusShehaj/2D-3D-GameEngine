#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
namespace Engine::Jobs {
struct Statistics {
    std::uint64_t submitted = 0, completed = 0, failed = 0;
    std::size_t queued = 0, running = 0;
};
// Submit/GetStatistics are thread-safe. Jobs must not block waiting for other
// jobs from the same pool. Owner-thread shutdown drains and joins every job.
// Workers are background threads: on Linux they run as SCHED_BATCH, so waking
// one (Submit) does not preempt the submitting thread.
enum class Priority { Normal, High };
class JobSystem {
  public:
    explicit JobSystem(std::size_t workers = 2, std::size_t queueCapacity = 1024);
    ~JobSystem();
    JobSystem(const JobSystem &) = delete;
    JobSystem &operator=(const JobSystem &) = delete;
    std::shared_future<void> Submit(std::function<void()> job);
    // Invalid future means temporarily full/stopped; no job was admitted.
    std::shared_future<void> TrySubmit(std::function<void()> job,
                                       Priority priority = Priority::Normal);
    void WaitIdle();
    void Shutdown();
    Statistics GetStatistics() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Jobs
