#include "Engine/Core/SimulationHost.hpp"
#include "Engine/Input/ActionFrame.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

bool RunTicks(int frameCount, float elapsedSeconds) {
    Engine::SimulationHost simulation;
    Engine::ActionLatch actions;
    Engine::ActionFrame frame;
    frame.Set(0, true, true, false, 127);

    int ticks = 0;
    int presses = 0;
    for (int index = 0; index < frameCount; ++index) {
        actions.Push(frame);
        frame.Set(0, true, false, false, 127);
        if (simulation.BeginFrame(elapsedSeconds).seconds != 0.0) {
            return false;
        }
        while (simulation.ConsumeStep()) {
            const auto input = actions.Consume();
            if (!input.IsDown(0) || input.GetValue(0) != 1.0f || input.WasReleased(0)) {
                return false;
            }
            presses += input.WasPressed(0) ? 1 : 0;
            ++ticks;
        }
    }
    return ticks == 10000 && presses == 1;
}

bool CheckScheduling() {
    Engine::SimulationHost simulation;
    const float tick = simulation.GetFixedDeltaTime();
    simulation.BeginFrame(0.5f * tick);
    if (simulation.ConsumeStep() || std::abs(simulation.GetInterpolationAlpha() - 0.5f) > 1.0e-6f) {
        return false;
    }
    const auto dropped = simulation.BeginFrame(1.0f, 2);
    if (!(dropped.seconds > 0.2) || dropped.steps != 13 || !simulation.ConsumeStep()) {
        return false;
    }

    // An invalid call leaves the pending tick alone. Invalid clock samples
    // produce no new ticks, while an unclaimed tick survives into a new frame.
    try {
        simulation.BeginFrame(tick, 0);
        return false;
    } catch (const std::invalid_argument &) {
    }
    simulation.BeginFrame(std::numeric_limits<float>::quiet_NaN());
    if (!simulation.ConsumeStep() || simulation.ConsumeStep()) {
        return false;
    }
    simulation.BeginFrame(-tick);
    return !simulation.ConsumeStep();
}

} // namespace

int main() {
    const float tick = Engine::SimulationHost().GetFixedDeltaTime();
    if (!RunTicks(10000, tick) || !RunTicks(20000, 0.5f * tick) || !RunTicks(5000, 2.0f * tick) ||
        !CheckScheduling()) {
        std::cerr << "Headless simulation timing or action contract failed\n";
        return 1;
    }
    std::cout << "10,000 ticks at each of three frame cadences passed\n";
}
