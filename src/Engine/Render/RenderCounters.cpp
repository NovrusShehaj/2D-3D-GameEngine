// RenderCounters.cpp
// P06: zero-live-GL-object verification support.
#include "RenderCounters.hpp"

#include <array>
#include <atomic>

namespace Engine::Render::Detail {
namespace {
std::array<std::atomic<std::uint64_t>, static_cast<std::size_t>(ResourceKind::Count)> &Counts() {
    static std::array<std::atomic<std::uint64_t>, static_cast<std::size_t>(ResourceKind::Count)>
        counts{};
    return counts;
}

std::size_t Index(ResourceKind kind) noexcept { return static_cast<std::size_t>(kind); }
} // namespace

void AddResource(ResourceKind kind) noexcept {
    if (kind < ResourceKind::Count) {
        Counts()[Index(kind)].fetch_add(1, std::memory_order_relaxed);
    }
}

void RemoveResource(ResourceKind kind) noexcept {
    if (kind >= ResourceKind::Count) {
        return;
    }
    auto &count = Counts()[Index(kind)];
    std::uint64_t current = count.load(std::memory_order_relaxed);
    while (current > 0 &&
           !count.compare_exchange_weak(current, current - 1, std::memory_order_relaxed)) {
    }
}

std::uint64_t GetLiveResourceCount() noexcept {
    std::uint64_t total = 0;
    for (const auto &count : Counts()) {
        total += count.load(std::memory_order_relaxed);
    }
    return total;
}

} // namespace Engine::Render::Detail
