#include "Engine/Core/SimulationHost.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Engine {

SimulationHost::SimulationHost(double fixedUpdateRate) {
    if (!std::isfinite(fixedUpdateRate) || fixedUpdateRate < kMinRate ||
        fixedUpdateRate > kMaxRate) {
        throw std::invalid_argument("Simulation rate must be in [1, 10000] Hz");
    }
    m_FixedDelta = 1.0 / fixedUpdateRate;
}

DroppedSimulationTime SimulationHost::BeginFrame(float elapsedSeconds,
                                                 std::size_t maxCatchUpSteps) {
    if (maxCatchUpSteps == 0 || maxCatchUpSteps > kMaxCatchUpLimit) {
        throw std::invalid_argument("Simulation catch-up budget must be in [1, 1000]");
    }
    const float elapsed = elapsedSeconds > 0.0f ? std::min(elapsedSeconds, kMaxDeltaTime) : 0.0f;
    m_Accumulated = RemainingTime() + static_cast<double>(elapsed);
    const double maxAccumulated = m_FixedDelta * static_cast<double>(maxCatchUpSteps);
    DroppedSimulationTime dropped;
    if (m_Accumulated > maxAccumulated) {
        dropped.seconds = m_Accumulated - maxAccumulated;
        dropped.steps =
            static_cast<std::uint64_t>(std::floor(dropped.seconds / m_FixedDelta + kTickTolerance));
        m_Accumulated = maxAccumulated;
    }
    // Count ticks once per frame to avoid rounding down at exact boundaries.
    const auto due =
        static_cast<std::size_t>(std::floor(m_Accumulated / m_FixedDelta + kTickTolerance));
    m_StepsDue = std::min(due, maxCatchUpSteps);
    m_StepsConsumed = 0;
    return dropped;
}

bool SimulationHost::ConsumeStep() noexcept {
    if (m_StepsConsumed == m_StepsDue) {
        return false;
    }
    ++m_StepsConsumed;
    return true;
}

float SimulationHost::GetInterpolationAlpha() const noexcept {
    if (m_StepsConsumed != m_StepsDue) {
        return 0.0f;
    }
    const float alpha = static_cast<float>(RemainingTime() / m_FixedDelta);
    return alpha < 1.0f ? alpha : 0.0f;
}

double SimulationHost::RemainingTime() const noexcept {
    return std::max(0.0, m_Accumulated - static_cast<double>(m_StepsConsumed) * m_FixedDelta);
}

} // namespace Engine
