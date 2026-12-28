cmake_minimum_required(VERSION 3.21)
project(HeadlessSimulationConsumer LANGUAGES CXX)

find_package(GameEngine 0.1 REQUIRED COMPONENTS Simulation)
add_executable(HeadlessSimulationConsumer SimulationTests.cpp)
target_link_libraries(HeadlessSimulationConsumer PRIVATE GameEngine::Simulation)

enable_testing()
add_test(NAME installed-simulation COMMAND HeadlessSimulationConsumer)
