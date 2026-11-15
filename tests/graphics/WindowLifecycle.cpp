// WindowLifecycle.cpp
//
// P01: real-GLFW lifecycle regression. The deterministic EngineTests suite
// links a fake GLFW, so it cannot catch driver- or GLFW-level teardown faults.
// Construct and destroy a real Application (window + GL context + input +
// Memory service) 100 times. Run under Xvfb in CI; return 77 when no display
// is available so a local headless `ctest` reports a skip instead of a failure.

#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"

#include <cstdlib>
#include <exception>
#include <iostream>

namespace {
constexpr int kCycles = 100;

bool HasDisplay() {
    const char *display = std::getenv("DISPLAY");
    const char *wayland = std::getenv("WAYLAND_DISPLAY");
    return (display != nullptr && display[0] != '\0') || (wayland != nullptr && wayland[0] != '\0');
}
} // namespace

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }

    try {
        for (int cycle = 0; cycle < kCycles; ++cycle) {
            Engine::Config config;
            config.width = 320;
            config.height = 240;
            config.title = "Engine window lifecycle test";
            config.vsync = false;

            {
                Engine::Application app(config);
                if (app.GetWindow() == nullptr) {
                    std::cerr << "FAIL: no window on cycle " << cycle << '\n';
                    return 1;
                }
                if (!app.HasOpenGLContext()) {
                    std::cerr << "FAIL: no OpenGL context on cycle " << cycle << '\n';
                    return 1;
                }
            }

            if (Engine::Memory::IsInitialized()) {
                std::cerr << "FAIL: Memory service survived cycle " << cycle << '\n';
                return 1;
            }
        }
    } catch (const std::exception &error) {
        std::cerr << "FAIL: lifecycle exception: " << error.what() << '\n';
        return 1;
    }

    std::cout << "lifecycle_cycles=" << kCycles << " context=opengl\n";
    return 0;
}
