#include <Jolt/Jolt.h>

#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/Memory.h>
#include <atomic>
#include <chrono>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
namespace {
struct Capture {
    std::atomic<bool> &destroyed;
    int &result;
    Capture(std::atomic<bool> &d, int &r) : destroyed(d), result(r) {}
    ~Capture() {
        result = 42;
        destroyed.store(true, std::memory_order_relaxed);
    }
};
} // namespace
int main() {
    try {
        JPH::RegisterDefaultAllocator();
        JPH::JobSystemThreadPool jobs(128, 8, 2);
        for (unsigned i = 0; i < 1000; ++i) {
            std::atomic<bool> entered{false}, destroyed{false};
            int result = 0;
            auto capture = std::make_shared<Capture>(destroyed, result);
            // Construct directly so the temporary does not signal destruction.
            destroyed.store(false, std::memory_order_relaxed);
            result = 0;
            auto job = jobs.CreateJob("LateBarrierCapture", JPH::Color::sBlue, [capture, &entered] {
                entered.store(true, std::memory_order_relaxed);
            });
            capture.reset();
            while (!entered.load(std::memory_order_relaxed))
                std::this_thread::yield();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            auto *barrier = jobs.CreateBarrier();
            barrier->AddJob(job);
            jobs.WaitForJobs(barrier);
            jobs.DestroyBarrier(barrier);
            if (!destroyed.load(std::memory_order_relaxed) || result != 42)
                throw std::runtime_error(
                    "job completion did not publish captured-state destruction");
        }
        std::cout << "Jolt late-registration/captured-state regression passed 1000 iterations with "
                     "two workers\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
