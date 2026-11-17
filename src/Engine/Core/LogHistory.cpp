// LogHistory.cpp
// P19: bounded in-memory log for the developer console.
#include "Engine/Core/LogHistory.hpp"

#include <stdexcept>

namespace Engine::Log {

History::History(std::size_t capacity) : m_Capacity(capacity) {
    if (capacity == 0) {
        throw std::invalid_argument("log history capacity must be positive");
    }
}

History::~History() { Detach(); }

void History::Attach() {
    SetSink([this](Level level, std::string_view message) {
        WriteDefault(level, message);
        try {
            Append(level, message);
        } catch (...) {
            // Logging must never throw; a failed copy only loses the console entry.
        }
    });
    m_Attached = true;
}

void History::Detach() noexcept {
    if (m_Attached) {
        ResetSink();
        m_Attached = false;
    }
}

void History::Append(Level level, std::string_view text) {
    std::lock_guard<std::mutex> lock(m_Mutex);
    if (m_Entries.size() >= m_Capacity) {
        m_Entries.pop_front();
        ++m_Dropped;
    }
    m_Entries.push_back({level, std::string(text), ++m_Sequence});
    const auto index = static_cast<std::size_t>(level);
    if (index < m_Counts.size()) {
        ++m_Counts[index];
    }
}

std::vector<History::Entry> History::Snapshot() const {
    std::lock_guard<std::mutex> lock(m_Mutex);
    return {m_Entries.begin(), m_Entries.end()};
}

void History::Clear() noexcept {
    std::lock_guard<std::mutex> lock(m_Mutex);
    m_Entries.clear();
    m_Dropped = 0;
    m_Counts.fill(0);
}

std::uint64_t History::GetDropped() const noexcept {
    std::lock_guard<std::mutex> lock(m_Mutex);
    return m_Dropped;
}

std::uint64_t History::GetCount(Level level) const noexcept {
    std::lock_guard<std::mutex> lock(m_Mutex);
    const auto index = static_cast<std::size_t>(level);
    return index < m_Counts.size() ? m_Counts[index] : 0;
}

} // namespace Engine::Log
