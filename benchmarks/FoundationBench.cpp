#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
namespace {
volatile std::uintptr_t consumed = 0;
using Clock = std::chrono::steady_clock;
template <class F, class Prepare>
void MeasurePrepared(const std::string &name, int operations, F fn, Prepare prepare) {
    for (int i = 0; i < 10; ++i) {
        prepare();
        fn();
    }
    std::vector<double> samples;
    samples.reserve(101);
    for (int i = 0; i < 101; ++i) {
        prepare();
        const auto start = Clock::now();
        fn();
        const auto stop = Clock::now();
        samples.push_back(std::chrono::duration<double, std::nano>(stop - start).count() /
                          operations);
    }
    for (std::size_t i = 0; i < samples.size(); ++i)
        std::cout << "raw," << name << ',' << i << ',' << samples[i] << '\n';
    std::sort(samples.begin(), samples.end());
    std::cout << "summary," << name << ",median_ns," << samples[50] << ",p95_ns," << samples[95]
              << '\n';
}
template <class F> void Measure(const std::string &name, int operations, F fn) {
    MeasurePrepared(name, operations, fn, [] {});
}
} // namespace
int main(int argc, char **argv) {
#ifdef NDEBUG
    std::cout << "metadata,compiler," << __VERSION__
              << ",NDEBUG,1,sanitizers,off,clock,steady_clock,unit,ns_per_operation\n";
#else
    std::cerr << "Benchmark requires Release/NDEBUG\n";
    return 2;
#endif
    for (std::size_t capacity : {std::size_t(4096), std::size_t(65536)})
        for (std::size_t alignment : {std::size_t(1), std::size_t(8), std::size_t(16)}) {
            Engine::PoolAllocator pool(64, alignment, capacity);
            Engine::LinearAllocator linear(capacity);
            const auto suffix = std::to_string(capacity) + "_" + std::to_string(alignment);
            Measure("pool_pair_" + suffix, 1000, [&] {
                for (int i = 0; i < 1000; ++i) {
                    void *p = pool.Allocate();
                    consumed = reinterpret_cast<std::uintptr_t>(p);
                    pool.Deallocate(p);
                }
            });
            Measure("pool_clear_" + suffix, 1, [&] { pool.Clear(); });
            std::vector<void *> slots(pool.GetSlotCount());
            MeasurePrepared(
                "pool_allocate_" + suffix, static_cast<int>(slots.size()),
                [&] {
                    for (auto &slot : slots) {
                        slot = pool.Allocate();
                        consumed = reinterpret_cast<std::uintptr_t>(slot);
                    }
                },
                [&] { pool.Clear(); });
            MeasurePrepared(
                "pool_free_" + suffix, static_cast<int>(slots.size()),
                [&] {
                    for (auto *slot : slots)
                        pool.Deallocate(slot);
                },
                [&] {
                    pool.Clear();
                    for (auto &slot : slots)
                        slot = pool.Allocate();
                });
            Measure("linear_clear_" + suffix, 1, [&] { linear.Clear(); });
            Measure("linear_fill_" + suffix, static_cast<int>(capacity / 64), [&] {
                linear.Clear();
                while (void *p = linear.Allocate(64, alignment))
                    consumed = reinterpret_cast<std::uintptr_t>(p);
            });
            while (pool.Allocate()) {
            }
            Measure("pool_exhausted_" + suffix, 1000, [&] {
                for (int i = 0; i < 1000; ++i)
                    consumed = reinterpret_cast<std::uintptr_t>(pool.Allocate());
            });
            std::cout << "capacity," << suffix << ",pool_peak," << pool.GetPeak() << ",linear_peak,"
                      << linear.GetPeak() << ",occupancy_bytes," << pool.GetSlotCount() << '\n';
        }
    Engine::Keyboard keyboard;
    Engine::Mouse mouse(nullptr);
    keyboard.StartTextInput();
    Measure("input_idle", 1000, [&] {
        for (int i = 0; i < 1000; ++i) {
            keyboard.BeginFrame();
            mouse.BeginFrame();
            keyboard.Update();
            mouse.EndFrame();
            consumed = keyboard.GetTextInput().size();
        }
    });
    Measure("input_burst_256", 1, [&] {
        keyboard.BeginFrame();
        mouse.BeginFrame();
        for (int i = 0; i < 256; ++i) {
            keyboard.SetKeyState(static_cast<Engine::Key>(i), Engine::KeyAction::Press);
            keyboard.SetKeyState(static_cast<Engine::Key>(i), Engine::KeyAction::Release);
            keyboard.AppendTextInput(0x1F600);
            mouse.SetScrollOffset(1, 1);
        }
        mouse.EndFrame();
        consumed = keyboard.GetTextInput().size();
    });
    if (argc > 1 && std::string(argv[1]) == "--null-lifecycle") {
#if GLFW_VERSION_MAJOR > 3 || GLFW_VERSION_MINOR >= 4
        glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
        Engine::Config config;
        config.createOpenGLContext = false;
        const auto before = Engine::Memory::GetLiveBackingCount();
        try {
            Measure("application_null_start_stop", 1, [&] { Engine::Application app(config); });
        } catch (const std::exception &e) {
            std::cerr << "BLOCKED null lifecycle: " << e.what() << '\n';
            return 3;
        }
        if (Engine::Memory::GetLiveBackingCount() != before || Engine::Memory::IsInitialized())
            return 1;
        std::cout << "lifecycle,111,live_backings," << Engine::Memory::GetLiveBackingCount()
                  << ",context,none,vsync,not_applicable\n";
#else
        std::cerr << "BLOCKED null lifecycle requires GLFW 3.4+\n";
        return 3;
#endif
    }
    return 0;
}
