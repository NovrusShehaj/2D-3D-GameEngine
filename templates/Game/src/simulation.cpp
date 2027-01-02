#include "game.hpp"
#include <Engine/Core/SimulationHost.hpp>
#include <iostream>

int RunGame(const std::string &, int frames) {
    Engine::SimulationHost simulation;
    const int count = frames > 0 ? frames : 120;
    int ticks = 0;
    for (int i = 0; i < count; ++i) {
        simulation.BeginFrame(simulation.GetFixedDeltaTime());
        while (simulation.ConsumeStep())
            ++ticks;
    }
    std::cout << "Simulation ticks: " << ticks << '\n';
    return ticks == count ? 0 : 1;
}
