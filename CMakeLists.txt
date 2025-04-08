cmake_minimum_required(VERSION 3.15)
project(GameEngine VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=address")

# Find dependencies
find_package(OpenGL REQUIRED)
find_package(glfw3 3.3 REQUIRED)

# Engine sources (explicit list)
set(ENGINE_SOURCES
    ${CMAKE_SOURCE_DIR}/src/Engine/Core/Application.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Input/InputSystem.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Input/Keyboard.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Input/Mouse.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Input/Gamepad.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Memory/LinearAllocator.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Memory/PoolAllocator.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Memory/Memory.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/IntegrationTest.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/LinearAllocatorTest.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/PoolAllocatorTest.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/RefTest.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/ScopeTest.cpp
    ${CMAKE_SOURCE_DIR}/src/Engine/Tests/StressTest.cpp
)

# Include directories
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/third_party
)

# Engine library
add_library(Engine ${ENGINE_SOURCES})
target_link_libraries(Engine PRIVATE
    OpenGL::GL
    glfw
    pthread # Often needed for GLFW
)

# Sample application
set(SANDBOX_SOURCES
    ${CMAKE_SOURCE_DIR}/samples/Sandbox/main.cpp
)
add_executable(Sandbox ${SANDBOX_SOURCES})
target_link_libraries(Sandbox PRIVATE
    Engine
    OpenGL::GL
)
