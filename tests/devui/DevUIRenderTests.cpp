// DevUIRenderTests.cpp
//
// P19: DevTools drawn through the engine RenderDevice on a real context.
// Checks that panels and font glyphs reach the framebuffer, that empty space
// keeps the game image, that the scissor state is restored, that a hidden
// overlay draws nothing, and that every GL object DevTools creates is released.
// Exit 77 when no display is available; CI runs it under Xvfb (llvmpipe).
#include "Engine/Core/LogHistory.hpp"
#include "Engine/DevUI/DevTools.hpp"
#include "Engine/Input/InputSystem.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/Framebuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Scene/Scene.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <utility>
#include <vector>

namespace {

int g_Failures = 0;

#define EXPECT(condition)                                                                          \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_Failures;                                                                          \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": " #condition "\n";         \
        }                                                                                          \
    } while (false)

bool HasDisplay() {
    const char *display = std::getenv("DISPLAY");
    const char *wayland = std::getenv("WAYLAND_DISPLAY");
    return (display != nullptr && display[0] != '\0') || (wayland != nullptr && wayland[0] != '\0');
}

constexpr int kWidth = 640;
constexpr int kHeight = 360;

struct Rgb {
    int r, g, b;
};

// Framebuffer rows are bottom-up; x/y here are top-left window coordinates.
Rgb At(const std::vector<unsigned char> &pixels, int x, int y) {
    const std::size_t row = static_cast<std::size_t>(kHeight - 1 - y);
    const std::size_t index = (row * kWidth + static_cast<std::size_t>(x)) * 4u;
    return {pixels[index], pixels[index + 1], pixels[index + 2]};
}

} // namespace

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }
    Engine::Window window;
    Engine::WindowConfig config;
    config.title = "DevUI render tests";
    config.width = kWidth;
    config.height = kHeight;
    config.vsync = false;
    if (!window.Create(config)) {
        std::cerr << "FAIL: could not create the test window\n";
        return 1;
    }
    {
        Engine::Render::RenderDevice device(window);
        if (!device.IsValid()) {
            std::cerr << "FAIL: RenderDevice is invalid\n";
            return 1;
        }
        std::cout << "renderer=" << device.GetRendererInfo() << '\n';
        Engine::InputSystem input(window);
        Engine::Log::History history(32);
        history.Append(Engine::Log::Level::Warning, "render test warning");
        Engine::Scene::Scene scene;
        scene.Add(scene.CreateEntity(), Engine::Scene::Tag{"crate"});
        Engine::DevUI::FrameReport report;
        Engine::Render::Framebuffer target;
        EXPECT(target.Create(kWidth, kHeight));

        const auto before = Engine::Render::RenderDevice::GetLiveResourceCount();
        {
            Engine::DevUI::DevTools tools(window, &device);
            EXPECT(Engine::Render::RenderDevice::GetLiveResourceCount() > before); // font + shader
            const auto frame = [&](bool visible) {
                tools.SetVisible(visible);
                input.BeginFrame();
                input.Update();
                tools.BeginFrame(input, 1.0f / 60.0f);
                tools.ShowPerformance(report);
                tools.ShowLog(history);
                tools.ShowSceneInspector(scene, "Scene");
                target.Bind();
                device.SetViewport(0, 0, kWidth, kHeight);
                device.SetScissor(false, 0, 0, 0, 0);
                device.Clear(Engine::Render::Color(1.0f, 0.0f, 1.0f, 1.0f));
                tools.EndFrame(kWidth, kHeight);
                std::vector<unsigned char> pixels;
                EXPECT(target.ReadPixels(pixels));
                Engine::Render::Framebuffer::Unbind();
                return pixels;
            };

            // Hidden: nothing drawn.
            auto pixels = frame(false);
            EXPECT(tools.GetLastDrawCalls() == 0);
            EXPECT(tools.GetRenderedFrames() == 0);
            if (pixels.size() == static_cast<std::size_t>(kWidth * kHeight * 4)) {
                const Rgb c = At(pixels, 100, 100);
                EXPECT(c.r > 240 && c.g < 15 && c.b > 240);
            }

            for (int i = 0; i < 3; ++i) {
                pixels = frame(true);
            }
            EXPECT(tools.GetRenderedFrames() == 3);
            EXPECT(tools.GetLastDrawCalls() > 0);
            const auto withTools = Engine::Render::RenderDevice::GetLiveResourceCount();
            if (pixels.size() == static_cast<std::size_t>(kWidth * kHeight * 4)) {
                // Inside the Performance window (10,10 .. 370,450): dark panel
                // background over the magenta clear, plus bright text glyphs.
                const Rgb panel = At(pixels, 200, 300);
                EXPECT(panel.r < 80 && panel.g < 80);
                int bright = 0;
                for (int y = 12; y < 200; ++y) {
                    for (int x = 12; x < 360; ++x) {
                        const Rgb c = At(pixels, x, y);
                        if (c.r > 180 && c.g > 180 && c.b > 180) {
                            ++bright;
                        }
                    }
                }
                EXPECT(bright > 200); // white-ish text was rasterized from the font atlas
                // Empty space (above the windows, and the gap between the
                // Performance and Scene windows) keeps the game image.
                for (const auto &point : {std::pair<int, int>{600, 4}, {375, 200}}) {
                    const Rgb empty = At(pixels, point.first, point.second);
                    EXPECT(empty.r > 240 && empty.g < 15 && empty.b > 240);
                }
            }

            // Scissor is disabled again after EndFrame: a full clear reaches every pixel.
            target.Bind();
            device.Clear(Engine::Render::Color(0.0f, 1.0f, 0.0f, 1.0f));
            std::vector<unsigned char> cleared;
            EXPECT(target.ReadPixels(cleared));
            Engine::Render::Framebuffer::Unbind();
            if (cleared.size() == static_cast<std::size_t>(kWidth * kHeight * 4)) {
                const Rgb corner = At(cleared, 1, 1);
                const Rgb far = At(cleared, kWidth - 2, kHeight - 2);
                EXPECT(corner.g > 240 && corner.r < 15);
                EXPECT(far.g > 240 && far.r < 15);
            }

            // Steady state: more frames create no further GL objects.
            for (int i = 0; i < 30; ++i) {
                frame(true);
            }
            EXPECT(Engine::Render::RenderDevice::GetLiveResourceCount() == withTools);
            EXPECT(device.GetErrorCount() == 0);
        }
        EXPECT(Engine::Render::RenderDevice::GetLiveResourceCount() == before);
    }
    EXPECT(Engine::Render::RenderDevice::GetLiveResourceCount() == 0);
    window.Destroy();
    if (g_Failures == 0) {
        std::cout << "devui_render_tests=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
