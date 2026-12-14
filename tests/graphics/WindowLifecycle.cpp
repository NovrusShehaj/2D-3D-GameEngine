// WindowLifecycle.cpp
//
// P01: real-GLFW lifecycle regression. The deterministic EngineTests suite
// links a fake GLFW, so it cannot catch driver- or GLFW-level teardown faults.
// Construct and destroy a real Application (window + GL context + input +
// Memory service) 100 times. Run under Xvfb in CI; return 77 when no display
// is available so a local headless `ctest` reports a skip instead of a failure.
//
// ENG-P1-007 (F10): a further 100 cycles run an application that owns one of
// every GL wrapper as RAII members and throws before or after each
// acquisition (or not at all). Every cycle must end with zero live GL objects
// and zero orphaned releases, i.e. every GPU object was deleted while its
// context was live and no GL call happened after teardown. A second window
// must be rejected while the first is live. Finally one deliberately leaked
// texture proves the late-release path is skipped and counted, not executed.

#include "Engine/Core/Application.hpp"
#include "Engine/Memory/Memory.hpp"
#include "Engine/Render/Framebuffer.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"

#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
constexpr int kCycles = 100;

bool HasDisplay() {
    const char *display = std::getenv("DISPLAY");
    const char *wayland = std::getenv("WAYLAND_DISPLAY");
    return (display != nullptr && display[0] != '\0') || (wayland != nullptr && wayland[0] != '\0');
}

Engine::Config SmallWindow() {
    Engine::Config config;
    config.width = 320;
    config.height = 240;
    config.title = "Engine window lifecycle test";
    config.vsync = false;
    return config;
}

const char *kVertex = "#version 330 core\n"
                      "layout(location = 0) in vec2 aPosition;\n"
                      "void main() { gl_Position = vec4(aPosition, 0.0, 1.0); }\n";
const char *kFragment = "#version 330 core\n"
                        "out vec4 FragColor;\n"
                        "void main() { FragColor = vec4(1.0); }\n";

struct InjectedFailure : std::runtime_error {
    InjectedFailure() : std::runtime_error("injected acquisition failure") {}
};

// Acquisition points: 0 device, 1 shader, 2 vertex buffer, 3 index buffer,
// 4 texture, 5 framebuffer. failAt = 2k throws before acquisition k,
// failAt = 2k + 1 throws after it; failAt >= 12 never throws.
class GpuApp final : public Engine::Application {
  public:
    explicit GpuApp(int failAt) : Application(SmallWindow()), m_FailAt(failAt) {}

    bool secondWindowRejected = false;
    bool ranFrame = false;
    Engine::Render::Texture2D leaked; // moved out by the misuse check

    void Initialize() override {
        Engine::Window second;
        secondWindowRejected = !second.Create(Engine::WindowConfig{}) && !second.IsValid();
        Step(0, [&] { m_Device = std::make_unique<Engine::Render::RenderDevice>(GetWindow()); });
        Step(1, [&] { m_Shader.Create(kVertex, kFragment); });
        const float vertices[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
        Step(2, [&] { m_Vertices.Create(vertices, sizeof(vertices)); });
        const std::uint32_t indices[] = {0, 1, 2};
        Step(3, [&] { m_Indices.Create(indices, 3); });
        const unsigned char texel[] = {255, 255, 255, 255};
        Engine::Render::TextureDesc desc;
        desc.width = 1;
        desc.height = 1;
        desc.pixels = texel;
        Step(4, [&] {
            m_Texture.Create(desc);
            leaked.Create(desc);
        });
        Step(5, [&] { m_Target.Create(16, 16); });
    }
    void Update(float) override {
        ranFrame = true;
        Close();
    }
    bool AllCreated() const {
        return m_Device && m_Device->IsValid() && m_Shader.IsValid() && m_Vertices.IsValid() &&
               m_Indices.IsValid() && m_Texture.IsValid() && m_Target.IsValid();
    }

  private:
    template <typename Fn> void Step(int index, Fn &&acquire) {
        if (m_FailAt == 2 * index) {
            throw InjectedFailure();
        }
        acquire();
        if (m_FailAt == 2 * index + 1) {
            throw InjectedFailure();
        }
    }

    int m_FailAt;
    // Members are destroyed in reverse order, all before ~Application.
    std::unique_ptr<Engine::Render::RenderDevice> m_Device;
    Engine::Render::Shader m_Shader;
    Engine::Render::VertexBuffer m_Vertices;
    Engine::Render::IndexBuffer m_Indices;
    Engine::Render::Texture2D m_Texture;
    Engine::Render::Framebuffer m_Target;
};

int Fail(const char *what, int cycle) {
    std::cerr << "FAIL: " << what << " on cycle " << cycle << '\n';
    return 1;
}
} // namespace

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }

    try {
        for (int cycle = 0; cycle < kCycles; ++cycle) {
            {
                Engine::Application app(SmallWindow());
                if (!app.GetWindow().IsValid()) {
                    return Fail("no window", cycle);
                }
                if (!app.HasOpenGLContext()) {
                    return Fail("no OpenGL context", cycle);
                }
            }
            if (Engine::Memory::IsInitialized()) {
                return Fail("Memory service survived", cycle);
            }
        }

        int completed = 0;
        int injected = 0;
        for (int cycle = 0; cycle < kCycles; ++cycle) {
            const int failAt = cycle % 13; // 0..11 inject, 12 runs a frame
            {
                GpuApp app(failAt);
                try {
                    app.Run();
                    if (!app.AllCreated() || !app.ranFrame) {
                        return Fail("resources or frame missing after a clean run", cycle);
                    }
                    ++completed;
                } catch (const InjectedFailure &) {
                    ++injected;
                }
                if (!app.secondWindowRejected) {
                    return Fail("second window was not rejected", cycle);
                }
                if (!app.GetWindow().IsValid() || !app.HasOpenGLContext()) {
                    return Fail("context released before the application", cycle);
                }
            }
            if (Engine::Render::RenderDevice::GetLiveResourceCount() != 0) {
                return Fail("live GL objects after teardown", cycle);
            }
            if (Engine::Render::RenderDevice::GetOrphanedReleaseCount() != 0) {
                return Fail("a GL object was released after its context", cycle);
            }
            if (Engine::Memory::IsInitialized()) {
                return Fail("Memory service survived", cycle);
            }
        }

        // Misuse: a texture moved out of the application outlives its context.
        // The late release must be skipped (no GL call) and counted.
        Engine::Render::Texture2D outlived;
        {
            GpuApp app(12);
            app.Run();
            outlived = std::move(app.leaked);
        }
        if (!outlived.IsValid() || Engine::Render::RenderDevice::GetLiveResourceCount() != 1) {
            return Fail("misuse fixture", 0);
        }
        outlived.Destroy();
        if (Engine::Render::RenderDevice::GetLiveResourceCount() != 0 ||
            Engine::Render::RenderDevice::GetOrphanedReleaseCount() != 1) {
            return Fail("late release was not skipped and counted", 0);
        }
        std::cout << "lifecycle_cycles=" << kCycles << " gpu_cycles=" << kCycles
                  << " completed=" << completed << " injected=" << injected
                  << " live_gl_objects=0 orphaned_misuse=1 context=opengl\n";
    } catch (const std::exception &error) {
        std::cerr << "FAIL: lifecycle exception: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
