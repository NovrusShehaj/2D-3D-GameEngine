// LogHistory.hpp
//
// P19: keeps the most recent log messages in memory for the developer console
// while still writing every message to the default stderr sink.
//
// Contract:
//  * Attach() installs this history as the process log sink (Log::SetSink);
//    Detach() and the destructor restore the default sink if this history is
//    still attached. Only one history should be attached at a time.
//  * Capacity is fixed; the oldest entry is dropped when full and counted.
//  * Appending is synchronized with a mutex, so a log call from another thread
//    is safe; Snapshot() copies the entries under the same lock.
//  * Messages below the global Log level are never delivered to sinks.
#pragma once

#include "Engine/Core/Log.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace Engine::Log {

class History {
  public:
    struct Entry {
        Level level = Level::Info;
        std::string text;
        std::uint64_t sequence = 0;
    };

    explicit History(std::size_t capacity = 512);
    ~History();

    History(const History &) = delete;
    History &operator=(const History &) = delete;

    void Attach();
    void Detach() noexcept;
    bool IsAttached() const noexcept { return m_Attached; }

    void Append(Level level, std::string_view text);
    std::vector<Entry> Snapshot() const;
    void Clear() noexcept;

    std::size_t GetCapacity() const noexcept { return m_Capacity; }
    std::uint64_t GetDropped() const noexcept;
    // Messages of each level received since construction or Clear().
    std::uint64_t GetCount(Level level) const noexcept;

  private:
    std::size_t m_Capacity;
    mutable std::mutex m_Mutex;
    std::deque<Entry> m_Entries;
    std::uint64_t m_Sequence = 0;
    std::uint64_t m_Dropped = 0;
    std::array<std::uint64_t, 6> m_Counts{};
    bool m_Attached = false;
};

} // namespace Engine::Log
