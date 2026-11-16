#include "Engine/Physics2D/World.hpp"
#include <chrono>
#include <iostream>
#include <vector>
int main() {
    Engine::Physics2D::World world;
    std::vector<Engine::Physics2D::BodyId> boxes;
    for (int i = 0; i < 1000; ++i)
        boxes.push_back(
            world.Add({{static_cast<float>(i % 50) * 32, static_cast<float>(i / 50) * 32, 8, 8}}));
    const auto start = std::chrono::steady_clock::now();
    for (int tick = 0; tick < 600; ++tick) {
        world.BeginStep();
        for (auto id : boxes)
            world.Move(id, {tick % 2 ? 1.0f : -1.0f, 0});
        world.EndStep();
    }
    const auto us =
        std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    std::cout << "boxes,steps,total_us,us_per_step\n1000,600," << us << ',' << us / 600 << '\n';
}
