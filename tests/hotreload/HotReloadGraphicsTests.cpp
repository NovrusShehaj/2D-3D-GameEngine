// HotReloadGraphicsTests.cpp
//
// P19 hot-reload round trip on a real OpenGL context: a file is modified on
// disk, HotReloader::Poll() reloads it in place, the same handle renders the
// new content, failures keep the previous GPU object, and repeated reloads do
// not leak GL objects (RenderDevice::GetLiveResourceCount). Exit 77 when no
// display is available. CI runs it under Xvfb on Mesa llvmpipe.
#include "../common/PngWriter.hpp"

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Assets/HotReload.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/Framebuffer.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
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

std::filesystem::path FreshDirectory() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::temp_directory_path() /
                      ("gameengine-hotreload-gl-" + std::to_string(static_cast<long long>(stamp)));
    std::filesystem::remove_all(path);
    std::filesystem::create_directories(path);
    return path;
}

// Moves the modification time forward so every write is observed.
void Bump(const std::filesystem::path &path) {
    static int generation = 0;
    std::error_code error;
    const auto base = std::filesystem::file_time_type::clock::now();
    std::filesystem::last_write_time(path, base + std::chrono::seconds(10 + 2 * ++generation),
                                     error);
}

void WriteText(const std::filesystem::path &path, const std::string &text) {
    {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output << text;
    }
    Bump(path);
}

void WritePng(const std::filesystem::path &path, int width, int height, unsigned char r,
              unsigned char g, unsigned char b) {
    TestPng::Write(path, width, height, TestPng::Solid(width, height, r, g, b));
    Bump(path);
}

const char *const kQuadVertex = "#version 330 core\n"
                                "layout(location = 0) in vec2 aPosition;\n"
                                "layout(location = 1) in vec2 aUV;\n"
                                "out vec2 vUV;\n"
                                "void main() { vUV = aUV; gl_Position = vec4(aPosition, 0, 1); }\n";

std::string Fragment(const char *body) {
    return std::string("#version 330 core\n"
                       "in vec2 vUV;\n"
                       "uniform sampler2D uTexture;\n"
                       "out vec4 FragColor;\n"
                       "void main() { ") +
           body + " }\n";
}

struct Quad {
    Engine::Render::VertexBuffer vertices;
    Engine::Render::IndexBuffer indices;
    Engine::Render::VertexLayout layout{{{0, 2, 0}, {1, 2, 8}}, 16};
    Quad() {
        const float data[] = {-1, -1, 0, 0, 1, -1, 1, 0, 1, 1, 1, 1, -1, 1, 0, 1};
        const std::uint32_t order[] = {0, 1, 2, 0, 2, 3};
        vertices.Create(data, sizeof(data));
        indices.Create(order, 6);
    }
};

// Renders the quad into a 16x16 target and returns the centre pixel.
std::array<int, 3> Render(Engine::Render::RenderDevice &device, Quad &quad,
                          const Engine::Render::Shader &shader,
                          const Engine::Render::Texture2D *texture) {
    Engine::Render::Framebuffer target;
    if (!target.Create(16, 16)) {
        return {-1, -1, -1};
    }
    target.Bind();
    device.SetViewport(0, 0, 16, 16);
    device.Clear(Engine::Render::Color(0, 0, 0, 1));
    if (texture != nullptr) {
        device.BindTexture(*texture, 0);
    }
    device.SetUniformInt(shader, "uTexture", 0);
    device.Draw(quad.vertices, quad.layout, shader, Engine::Render::PrimitiveType::Triangles, 6,
                &quad.indices);
    Engine::Render::Framebuffer::Unbind();
    std::vector<unsigned char> pixels;
    if (!target.ReadPixels(pixels) || pixels.size() < 16u * 16u * 4u) {
        return {-1, -1, -1};
    }
    const std::size_t centre = (8u * 16u + 8u) * 4u;
    return {pixels[centre], pixels[centre + 1], pixels[centre + 2]};
}

bool Near(const std::array<int, 3> &actual, int r, int g, int b) {
    return std::abs(actual[0] - r) <= 3 && std::abs(actual[1] - g) <= 3 &&
           std::abs(actual[2] - b) <= 3;
}

void TestTextureReload(Engine::Render::RenderDevice &device, const std::filesystem::path &root) {
    using namespace Engine;
    WritePng(root / "swatch.png", 2, 2, 255, 0, 0);
    Quad quad;
    Render::Shader sampler;
    EXPECT(sampler.Create(kQuadVertex, Fragment("FragColor = texture(uTexture, vUV);")));

    Assets::AssetManager assets(&device, root);
    const auto handle = assets.Load<Assets::TextureAsset>("swatch.png");
    const Assets::TextureAsset *asset = assets.Get(handle);
    EXPECT(asset != nullptr && !asset->IsPlaceholder());
    if (asset == nullptr) {
        return;
    }
    EXPECT(Near(Render(device, quad, sampler, &asset->GetTexture()), 255, 0, 0));
    const auto baseline = Render::RenderDevice::GetLiveResourceCount();

    Assets::HotReloader reloader(assets);
    int callbacks = 0;
    EXPECT(reloader.Watch(handle, [&](const Assets::TextureAsset &) { ++callbacks; }));

    // Same handle, new content and size.
    WritePng(root / "swatch.png", 4, 2, 0, 255, 0);
    EXPECT(reloader.Poll() == 1);
    EXPECT(assets.Get(handle) == asset);
    EXPECT(asset->GetWidth() == 4);
    EXPECT(callbacks == 1);
    EXPECT(Near(Render(device, quad, sampler, &asset->GetTexture()), 0, 255, 0));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);

    // A truncated write keeps the previous texture object and content.
    {
        std::ofstream broken(root / "swatch.png", std::ios::binary | std::ios::trunc);
        broken << "\x89PNG\r\n";
    }
    Bump(root / "swatch.png");
    EXPECT(reloader.Poll() == 0);
    EXPECT(reloader.GetFailureCount() == 1);
    EXPECT(asset->GetTexture().IsValid());
    EXPECT(Near(Render(device, quad, sampler, &asset->GetTexture()), 0, 255, 0));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);

    // Many reload cycles: no GL object growth.
    for (int i = 0; i < 25; ++i) {
        WritePng(root / "swatch.png", 2 + i % 3, 2, static_cast<unsigned char>(i * 10), 0, 200);
        EXPECT(reloader.Poll() == 1);
    }
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);
    EXPECT(Near(Render(device, quad, sampler, &asset->GetTexture()), 240, 0, 200));
    EXPECT(reloader.GetReloadCount() == 26);

    // Unloading the asset releases its texture and drops the watch.
    EXPECT(assets.Unload(handle));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline - 1);
    reloader.Poll();
    EXPECT(reloader.GetWatchCount() == 0);
}

void TestShaderReload(Engine::Render::RenderDevice &device, const std::filesystem::path &root) {
    using namespace Engine;
    WriteText(root / "tint.vert", kQuadVertex);
    WriteText(root / "tint.frag", Fragment("FragColor = vec4(1, 0, 0, 1);"));
    Quad quad;
    Assets::AssetManager assets(&device, root);
    const auto vertex = assets.Load<Assets::TextAsset>("tint.vert");
    const auto fragment = assets.Load<Assets::TextAsset>("tint.frag");
    Assets::HotReloader reloader(assets);
    Render::Shader shader;
    std::vector<bool> outcomes;
    EXPECT(Assets::WatchShader(reloader, assets, vertex, fragment, shader,
                               [&](bool ok, const std::string &) { outcomes.push_back(ok); }));
    EXPECT(shader.IsValid());
    EXPECT(Near(Render(device, quad, shader, nullptr), 255, 0, 0));
    const auto baseline = Render::RenderDevice::GetLiveResourceCount();

    WriteText(root / "tint.frag", Fragment("FragColor = vec4(0, 0, 1, 1);"));
    EXPECT(reloader.Poll() == 1);
    EXPECT(Near(Render(device, quad, shader, nullptr), 0, 0, 255));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);

    // A compile error keeps the previous program.
    WriteText(root / "tint.frag", Fragment("FragColor = vec4(0, 1, 0, 1) +;"));
    EXPECT(reloader.Poll() == 0);
    EXPECT(shader.IsValid());
    EXPECT(Near(Render(device, quad, shader, nullptr), 0, 0, 255));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);
    const auto events = reloader.TakeEvents();
    EXPECT(!events.empty() && !events.back().success && !events.back().error.empty());

    // Fixing the file recovers; editing the vertex stage also recompiles.
    WriteText(root / "tint.frag", Fragment("FragColor = vec4(0, 1, 0, 1);"));
    EXPECT(reloader.Poll() == 1);
    EXPECT(Near(Render(device, quad, shader, nullptr), 0, 255, 0));
    WriteText(root / "tint.vert", std::string(kQuadVertex) + "// edited\n");
    EXPECT(reloader.Poll() == 1);
    EXPECT(Near(Render(device, quad, shader, nullptr), 0, 255, 0));
    for (int i = 0; i < 20; ++i) {
        WriteText(root / "tint.frag", Fragment(i % 2 == 0 ? "FragColor = vec4(1, 1, 0, 1);"
                                                          : "FragColor = vec4(0, 1, 1, 1);"));
        EXPECT(reloader.Poll() == 1);
    }
    EXPECT(Near(Render(device, quad, shader, nullptr), 0, 255, 255));
    EXPECT(Render::RenderDevice::GetLiveResourceCount() == baseline);
    EXPECT(outcomes.size() == 25);
    EXPECT(outcomes.size() > 2 && outcomes[0] && outcomes[1] && !outcomes[2]);
}

} // namespace

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }
    Engine::Window window;
    Engine::WindowConfig config;
    config.title = "Engine hot reload tests";
    config.width = 32;
    config.height = 32;
    config.vsync = false;
    if (!window.Create(config)) {
        std::cerr << "FAIL: could not create the test window\n";
        return 1;
    }
    const auto root = FreshDirectory();
    {
        Engine::Render::RenderDevice device(window);
        if (!device.IsValid()) {
            std::cerr << "FAIL: RenderDevice is invalid\n";
            return 1;
        }
        std::cout << "renderer=" << device.GetRendererInfo() << '\n';
        TestTextureReload(device, root);
        TestShaderReload(device, root);
    }
    EXPECT(Engine::Render::RenderDevice::GetLiveResourceCount() == 0);
    window.Destroy();
    std::error_code error;
    std::filesystem::remove_all(root, error);
    if (g_Failures == 0) {
        std::cout << "hot_reload_graphics=pass\n";
    }
    return g_Failures == 0 ? 0 : 1;
}
