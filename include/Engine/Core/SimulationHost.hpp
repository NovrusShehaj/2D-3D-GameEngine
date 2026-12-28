#pragma once

#include <cstddef>
#include <cstdint>

namespace Engine {

struct DroppedSimulationTime {
    double seconds = 0.0;
    std::uint64_t steps = 0;
};

// Fixed-step scheduler driven by caller-provided elapsed time. The caller
// owns the clock, action snapshots, simulation state, and any output devices.
class SimulationHost {
  public:
    static constexpr float kMaxDeltaTime = 0.25f;
    static constexpr double kTickTolerance = 1.0e-6;
    static constexpr double kMinRate = 1.0;
    static constexpr double kMaxRate = 10000.0;
    static constexpr std::size_t kMaxCatchUpLimit = 1000;

    // Throws invalid_argument for a rate outside [1, 10000] Hz.
    explicit SimulationHost(double fixedUpdateRate = 60.0);

    // Elapsed seconds are capped at 0.25. Negative values and NaN count as
    // zero. Unconsumed steps carry forward, subject to the new catch-up cap.
    // A catch-up budget outside [1, 1000] throws invalid_argument.
    DroppedSimulationTime BeginFrame(float elapsedSeconds, std::size_t maxCatchUpSteps = 8);
    // Claims one scheduled tick. Advance the game once per successful call.
    bool ConsumeStep() noexcept;

    float GetFixedDeltaTime() const noexcept { return static_cast<float>(m_FixedDelta); }
    // Call after draining the frame. Returns zero while whole ticks are pending.
    float GetInterpolationAlpha() const noexcept;

  private:
    double RemainingTime() const noexcept;

    double m_FixedDelta;
    double m_Accumulated = 0.0;
    std::size_t m_StepsDue = 0;
    std::size_t m_StepsConsumed = 0;
};

} // namespace Engine
