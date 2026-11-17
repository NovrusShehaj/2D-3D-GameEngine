// GpuTimer.hpp
//
// P19: asynchronous GPU time for a span of commands (typically a whole frame),
// for the developer overlay and performance captures. Uses GL timestamp
// queries in a small ring, so reading a result never stalls the CPU: the value
// reported is from a frame that finished a few frames ago.
//
// Contract: main/render thread with the context current. Create() allocates
// the queries (counted by RenderDevice::GetLiveResourceCount); Begin()/End()
// bracket the span once per frame; HasResult()/GetMilliseconds() report the
// newest completed span and GetResultFrame() its Begin() sequence number.
// Calls on an invalid timer are no-ops. Destroy() (or the destructor) releases
// the queries.
#pragma once

#include <array>
#include <cstdint>

namespace Engine::Render {

class GpuTimer {
  public:
    static constexpr std::size_t kRing = 4;

    GpuTimer() noexcept = default;
    ~GpuTimer();
    GpuTimer(const GpuTimer &) = delete;
    GpuTimer &operator=(const GpuTimer &) = delete;

    bool Create();
    void Destroy() noexcept;
    bool IsValid() const noexcept { return m_Valid; }

    void Begin() noexcept;
    void End() noexcept;

    bool HasResult() const noexcept { return m_HasResult; }
    double GetMilliseconds() const noexcept { return m_Milliseconds; }
    std::uint64_t GetResultFrame() const noexcept { return m_ResultFrame; }

  private:
    struct Slot {
        std::uint32_t start = 0, end = 0;
        bool pending = false;
        std::uint64_t frame = 0;
    };
    void Collect() noexcept;

    std::array<Slot, kRing> m_Slots{};
    std::uint64_t m_Frame = 0;
    std::uint64_t m_ResultFrame = 0;
    double m_Milliseconds = 0.0;
    bool m_Valid = false;
    bool m_HasResult = false;
    bool m_Open = false;
};

} // namespace Engine::Render
