// RenderTests.cpp
//
// P06 real-context image tests. Run with LIBGL_ALWAYS_SOFTWARE=1 under Xvfb in
// CI; the local evidence also runs llvmpipe on a real display. Exit 77 when no
// display is available so a headless CTest records a skip.
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/Framebuffer.hpp"
#include "Engine/Render/GpuTimer.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"

#include <glad/gl.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
int g_failures = 0;

bool HasDisplay() {
    const char *display = std::getenv("DISPLAY");
    const char *wayland = std::getenv("WAYLAND_DISPLAY");
    return (display != nullptr && display[0] != '\0') || (wayland != nullptr && wayland[0] != '\0');
}

void Check(bool condition, const char *expression, int line) {
    if (!condition) {
        ++g_failures;
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": " << expression << '\n';
    }
}

#define CHECK_RENDER(condition) Check((condition), #condition, __LINE__)
#define REQUIRE_RENDER(condition, label)                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            ++g_failures;                                                                          \
            std::cerr << "  FAIL " << (label) << '\n';                                             \
            return;                                                                                \
        }                                                                                          \
    } while (false)

struct Pixel {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

Pixel PixelAt(const std::vector<unsigned char> &pixels, int width, int x, int y) {
    const std::size_t index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                               static_cast<std::size_t>(x)) *
                              4u;
    return {static_cast<float>(pixels[index]) / 255.0f,
            static_cast<float>(pixels[index + 1]) / 255.0f,
            static_cast<float>(pixels[index + 2]) / 255.0f,
            static_cast<float>(pixels[index + 3]) / 255.0f};
}

bool Near(float actual, float expected, float tolerance = 0.04f) {
    return std::fabs(actual - expected) <= tolerance;
}

void CheckPixel(const std::vector<unsigned char> &pixels, int width, int x, int y, Pixel expected,
                const char *label) {
    const Pixel actual = PixelAt(pixels, width, x, y);
    const bool ok = Near(actual.r, expected.r) && Near(actual.g, expected.g) &&
                    Near(actual.b, expected.b) && Near(actual.a, expected.a);
    if (!ok) {
        ++g_failures;
        std::cerr << "  FAIL pixel " << label << " (" << x << ',' << y << ") expected "
                  << expected.r << ',' << expected.g << ',' << expected.b << ',' << expected.a
                  << " got " << actual.r << ',' << actual.g << ',' << actual.b << ',' << actual.a
                  << '\n';
    }
}

void TestShaderFailure() {
    std::vector<std::string> logs;
    Engine::Log::SetSink([&logs](Engine::Log::Level level, std::string_view message) {
        if (level >= Engine::Log::Level::Error) {
            logs.emplace_back(message);
        }
    });

    const char *fragment = "#version 330 core\n"
                           "out vec4 FragColor;\n"
                           "void main() { FragColor = vec4(1.0); }\n";
    Engine::Render::Shader shader;
    const bool created =
        shader.Create("#version 330 core\nvoid main() { not_valid_glsl; }\n", fragment);
    CHECK_RENDER(!created);
    CHECK_RENDER(!shader.IsValid());
    CHECK_RENDER(!shader.GetError().empty());

    bool hasCompileLog = false;
    bool hasLineContext = false;
    for (const std::string &message : logs) {
        if (message.find("shader compile failed") != std::string::npos) {
            hasCompileLog = true;
        }
        if (message.find("vertex:2:") != std::string::npos) {
            hasLineContext = true;
        }
    }
    CHECK_RENDER(hasCompileLog);
    CHECK_RENDER(hasLineContext);
    if (!logs.empty()) {
        std::cout << "shader_error_sample=" << logs.front() << '\n';
    }
    Engine::Log::ResetSink();
}

void TestColouredTriangle(Engine::Render::RenderDevice &device) {
    Engine::Render::Framebuffer framebuffer;
    if (!framebuffer.Create(64, 64)) {
        ++g_failures;
        std::cerr << "  FAIL triangle framebuffer creation\n";
        return;
    }

    const char *vertex =
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec3 aColor;\n"
        "out vec3 vColor;\n"
        "void main() { vColor = aColor; gl_Position = vec4(aPosition, 0.0, 1.0); }\n";
    const char *fragment = "#version 330 core\n"
                           "in vec3 vColor;\n"
                           "out vec4 FragColor;\n"
                           "void main() { FragColor = vec4(vColor, 1.0); }\n";

    const float vertices[] = {
        -0.8f, -0.8f, 1.0f, 0.0f, 0.0f, // bottom-left, red
        0.8f,  -0.8f, 0.0f, 1.0f, 0.0f, // bottom-right, green
        0.0f,  0.8f,  0.0f, 0.0f, 1.0f  // top-centre, blue
    };

    Engine::Render::Shader shader;
    if (!shader.Create(vertex, fragment)) {
        ++g_failures;
        std::cerr << "  FAIL triangle shader: " << shader.GetError() << '\n';
        return;
    }
    Engine::Render::VertexBuffer buffer;
    if (!buffer.Create(vertices, sizeof(vertices))) {
        ++g_failures;
        std::cerr << "  FAIL triangle vertex buffer\n";
        return;
    }
    const Engine::Render::VertexLayout layout({{0, 2, 0}, {1, 3, 8}}, 20);
    CHECK_RENDER(layout.IsValid());

    framebuffer.Bind();
    device.SetViewport(0, 0, 64, 64);
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    device.Draw(buffer, layout, shader, Engine::Render::PrimitiveType::Triangles, 3);
    framebuffer.Unbind();

    std::vector<unsigned char> pixels;
    CHECK_RENDER(framebuffer.ReadPixels(pixels));
    if (pixels.size() == 64u * 64u * 4u) {
        // Screen centre has barycentric weights (0.25, 0.25, 0.5).
        CheckPixel(pixels, 64, 32, 32, {0.25f, 0.25f, 0.5f, 1.0f}, "triangle centre");
        CheckPixel(pixels, 64, 2, 2, {0.0f, 0.0f, 0.0f, 1.0f}, "triangle corner");
        CheckPixel(pixels, 64, 62, 62, {0.0f, 0.0f, 0.0f, 1.0f}, "triangle corner");
    }
}

void TestTexturedQuad(Engine::Render::RenderDevice &device) {
    Engine::Render::Framebuffer framebuffer;
    if (!framebuffer.Create(64, 64)) {
        ++g_failures;
        std::cerr << "  FAIL quad framebuffer creation\n";
        return;
    }

    const unsigned char texels[] = {
        255, 0,   0,   255, // bottom-left, red
        0,   255, 0,   255, // bottom-right, green
        0,   0,   255, 255, // top-left, blue
        255, 255, 255, 255  // top-right, white
    };

    const char *vertex = "#version 330 core\n"
                         "layout(location = 0) in vec2 aPosition;\n"
                         "layout(location = 1) in vec2 aUV;\n"
                         "out vec2 vUV;\n"
                         "void main() { vUV = aUV; gl_Position = vec4(aPosition, 0.0, 1.0); }\n";
    const char *fragment = "#version 330 core\n"
                           "in vec2 vUV;\n"
                           "uniform sampler2D uTexture;\n"
                           "out vec4 FragColor;\n"
                           "void main() { FragColor = texture(uTexture, vUV); }\n";

    const float vertices[] = {
        -1.0f, -1.0f, 0.0f, 0.0f, // bottom-left
        1.0f,  -1.0f, 1.0f, 0.0f, // bottom-right
        1.0f,  1.0f,  1.0f, 1.0f, // top-right
        -1.0f, 1.0f,  0.0f, 1.0f  // top-left
    };
    const std::uint32_t indices[] = {0, 1, 2, 0, 2, 3};

    Engine::Render::Shader shader;
    if (!shader.Create(vertex, fragment)) {
        ++g_failures;
        std::cerr << "  FAIL quad shader: " << shader.GetError() << '\n';
        return;
    }
    Engine::Render::VertexBuffer vertexBuffer;
    Engine::Render::IndexBuffer indexBuffer;
    Engine::Render::Texture2D texture;
    Engine::Render::TextureDesc textureDesc;
    textureDesc.width = 2;
    textureDesc.height = 2;
    textureDesc.pixels = texels;
    textureDesc.filter = Engine::Render::TextureFilter::Nearest;
    textureDesc.wrap = Engine::Render::TextureWrap::ClampToEdge;
    CHECK_RENDER(vertexBuffer.Create(vertices, sizeof(vertices)));
    CHECK_RENDER(indexBuffer.Create(indices, 6));
    CHECK_RENDER(texture.Create(textureDesc));

    const Engine::Render::VertexLayout layout({{0, 2, 0}, {1, 2, 8}}, 16);
    CHECK_RENDER(layout.IsValid());

    framebuffer.Bind();
    device.SetViewport(0, 0, 64, 64);
    device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
    device.BindTexture(texture, 0);
    device.SetUniformInt(shader, "uTexture", 0);
    device.Draw(vertexBuffer, layout, shader, Engine::Render::PrimitiveType::Triangles, 6,
                &indexBuffer);
    framebuffer.Unbind();

    std::vector<unsigned char> pixels;
    CHECK_RENDER(framebuffer.ReadPixels(pixels));
    if (pixels.size() == 64u * 64u * 4u) {
        CheckPixel(pixels, 64, 16, 16, {1.0f, 0.0f, 0.0f, 1.0f}, "quad bottom-left");
        CheckPixel(pixels, 64, 48, 16, {0.0f, 1.0f, 0.0f, 1.0f}, "quad bottom-right");
        CheckPixel(pixels, 64, 16, 48, {0.0f, 0.0f, 1.0f, 1.0f}, "quad top-left");
        CheckPixel(pixels, 64, 48, 48, {1.0f, 1.0f, 1.0f, 1.0f}, "quad top-right");
    }
}

const unsigned char kPngBytes[] = {
    137, 80, 78,  71,  13,  10,  26, 10, 0,   0,  0,   13,  73,  72,  68, 82,  0,  0,  0,
    2,   0,  0,   0,   2,   8,   6,  0,  0,   0,  114, 182, 13,  36,  0,  0,   0,  19, 73,
    68,  65, 84,  120, 156, 99,  96, 96, 248, 15, 6,   12,  255, 129, 44, 16,  4,  0,  91,
    182, 9,  247, 73,  208, 173, 39, 0,  0,   0,  0,   73,  69,  78,  68, 174, 66, 96, 130};

const unsigned char kJpegBytes[] = {
    255, 216, 255, 224, 0,   16,  74,  70,  73, 70,  0,   1,  1,  0,  0,  1,  0,  1,   0,   0,
    255, 219, 0,   67,  0,   3,   2,   2,   3,  2,   2,   3,  3,  3,  3,  4,  3,  3,   4,   5,
    8,   5,   5,   4,   4,   5,   10,  7,   7,  6,   8,   12, 10, 12, 12, 11, 10, 11,  11,  13,
    14,  18,  16,  13,  14,  17,  14,  11,  11, 16,  22,  16, 17, 19, 20, 21, 21, 21,  12,  15,
    23,  24,  22,  20,  24,  18,  20,  21,  20, 255, 219, 0,  67, 1,  3,  4,  4,  5,   4,   5,
    9,   5,   5,   9,   20,  13,  11,  13,  20, 20,  20,  20, 20, 20, 20, 20, 20, 20,  20,  20,
    20,  20,  20,  20,  20,  20,  20,  20,  20, 20,  20,  20, 20, 20, 20, 20, 20, 20,  20,  20,
    20,  20,  20,  20,  20,  20,  20,  20,  20, 20,  20,  20, 20, 20, 20, 20, 20, 20,  255, 192,
    0,   17,  8,   0,   2,   0,   2,   3,   1,  17,  0,   2,  17, 1,  3,  17, 1,  255, 196, 0,
    20,  0,   1,   0,   0,   0,   0,   0,   0,  0,   0,   0,  0,  0,  0,  0,  0,  0,   8,   255,
    196, 0,   20,  16,  1,   0,   0,   0,   0,  0,   0,   0,  0,  0,  0,  0,  0,  0,   0,   0,
    0,   255, 196, 0,   21,  1,   1,   1,   0,  0,   0,   0,  0,  0,  0,  0,  0,  0,   0,   0,
    0,   0,   7,   8,   255, 196, 0,   20,  17, 1,   0,   0,  0,  0,  0,  0,  0,  0,   0,   0,
    0,   0,   0,   0,   0,   0,   255, 218, 0,  12,  3,   1,  0,  2,  17, 3,  17, 0,   63,  0,
    63,  141, 214, 171, 255, 217,
};

bool WriteBytes(const std::filesystem::path &path, const unsigned char *data, std::size_t size) {
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        return false;
    }
    if (size > 0) {
        output.write(reinterpret_cast<const char *>(data), static_cast<std::streamsize>(size));
    }
    return static_cast<bool>(output);
}

void TestAssetTextureAndRender(Engine::Render::RenderDevice &device) {
    static std::uint64_t sequence = 0;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const std::filesystem::path root =
        std::filesystem::temp_directory_path() /
        ("gameengine-render-assets-" + std::to_string(stamp) + '-' + std::to_string(sequence++));
    std::error_code error;
    std::filesystem::create_directories(root / "textures", error);
    if (error || !WriteBytes(root / "textures" / "checker.png", kPngBytes, sizeof(kPngBytes))) {
        ++g_failures;
        std::cerr << "  FAIL could not create asset test files\n";
        std::filesystem::remove_all(root, error);
        return;
    }

    {
        Engine::Assets::AssetManager manager(&device, root);
        auto handle = manager.Load<Engine::Assets::TextureAsset>("textures/checker.png");
        CHECK_RENDER(handle.IsValid());
        auto *asset = manager.Get(handle);
        CHECK_RENDER(asset != nullptr);
        if (asset == nullptr) {
            return;
        }
        CHECK_RENDER(!asset->IsPlaceholder());
        CHECK_RENDER(asset->GetWidth() == 2);
        CHECK_RENDER(asset->GetHeight() == 2);
        CHECK_RENDER(asset->GetTexture().IsValid());
        // P13: loaded textures default to linear sampling; pixel-art content
        // can request nearest for later loads.
        CHECK_RENDER(manager.GetTextureFilter() == Engine::Render::TextureFilter::Linear);
        CHECK_RENDER(asset->GetTexture().GetFilter() == Engine::Render::TextureFilter::Linear);
        {
            Engine::Assets::AssetManager pixelArt(&device, root);
            pixelArt.SetTextureFilter(Engine::Render::TextureFilter::Nearest);
            auto nearest = pixelArt.Load<Engine::Assets::TextureAsset>("textures/checker.png");
            const auto *crisp = pixelArt.Get(nearest);
            CHECK_RENDER(crisp != nullptr &&
                         crisp->GetTexture().GetFilter() == Engine::Render::TextureFilter::Nearest);
        }

        Engine::Render::Framebuffer framebuffer;
        if (!framebuffer.Create(64, 64)) {
            ++g_failures;
            std::cerr << "  FAIL asset framebuffer creation\n";
        } else {
            const char *vertex =
                "#version 330 core\n"
                "layout(location = 0) in vec2 aPosition;\n"
                "layout(location = 1) in vec2 aUV;\n"
                "out vec2 vUV;\n"
                "void main() { vUV = aUV; gl_Position = vec4(aPosition, 0.0, 1.0); }\n";
            const char *fragment = "#version 330 core\n"
                                   "in vec2 vUV;\n"
                                   "uniform sampler2D uTexture;\n"
                                   "out vec4 FragColor;\n"
                                   "void main() { FragColor = texture(uTexture, vUV); }\n";
            const float vertices[] = {-1.0f, -1.0f, 0.0f, 0.0f, 1.0f,  -1.0f, 1.0f, 0.0f,
                                      1.0f,  1.0f,  1.0f, 1.0f, -1.0f, 1.0f,  0.0f, 1.0f};
            const std::uint32_t indices[] = {0, 1, 2, 0, 2, 3};
            Engine::Render::Shader shader;
            Engine::Render::VertexBuffer vertexBuffer;
            Engine::Render::IndexBuffer indexBuffer;
            if (shader.Create(vertex, fragment) &&
                vertexBuffer.Create(vertices, sizeof(vertices)) && indexBuffer.Create(indices, 6)) {
                const Engine::Render::VertexLayout layout({{0, 2, 0}, {1, 2, 8}}, 16);
                framebuffer.Bind();
                device.SetViewport(0, 0, 64, 64);
                device.Clear(Engine::Render::Color(0.0f, 0.0f, 0.0f, 1.0f));
                device.BindTexture(asset->GetTexture(), 0);
                device.SetUniformInt(shader, "uTexture", 0);
                device.Draw(vertexBuffer, layout, shader, Engine::Render::PrimitiveType::Triangles,
                            6, &indexBuffer);
                framebuffer.Unbind();

                std::vector<unsigned char> pixels;
                CHECK_RENDER(framebuffer.ReadPixels(pixels));
                if (pixels.size() == 64u * 64u * 4u) {
                    CheckPixel(pixels, 64, 16, 16, {1.0f, 0.0f, 0.0f, 1.0f}, "asset quad red");
                    CheckPixel(pixels, 64, 48, 16, {0.0f, 1.0f, 0.0f, 1.0f}, "asset quad green");
                    CheckPixel(pixels, 64, 16, 48, {0.0f, 0.0f, 1.0f, 1.0f}, "asset quad blue");
                    CheckPixel(pixels, 64, 48, 48, {1.0f, 1.0f, 1.0f, 1.0f}, "asset quad white");
                }
            } else {
                ++g_failures;
                std::cerr << "  FAIL asset render resources\n";
            }
        }
        CHECK_RENDER(manager.Release(handle));
        CHECK_RENDER(manager.GetLiveAssetCount() == 0);

        if (WriteBytes(root / "textures" / "solid.jpg", kJpegBytes, sizeof(kJpegBytes))) {
            auto jpeg = manager.Load<Engine::Assets::TextureAsset>("textures/solid.jpg");
            auto *jpegAsset = manager.Get(jpeg);
            CHECK_RENDER(jpegAsset != nullptr);
            if (jpegAsset != nullptr) {
                CHECK_RENDER(!jpegAsset->IsPlaceholder());
                CHECK_RENDER(jpegAsset->GetWidth() == 2);
                CHECK_RENDER(jpegAsset->GetHeight() == 2);
                CHECK_RENDER(jpegAsset->GetTexture().IsValid());
            }
            CHECK_RENDER(manager.Release(jpeg));
        }

        // Fuzz-style truncated/random image corpus: every failure becomes a
        // placeholder and no decoder error escapes under ASan/UBSan.
        for (std::size_t cut :
             {std::size_t{0}, std::size_t{1}, std::size_t{2}, std::size_t{4}, std::size_t{8},
              std::size_t{16}, std::size_t{32}, std::size_t{64}, sizeof(kPngBytes) - 1}) {
            const std::string name = "textures/truncated-" + std::to_string(cut) + ".png";
            if (!WriteBytes(root / name, kPngBytes, cut)) {
                ++g_failures;
                continue;
            }
            auto truncated = manager.Load<Engine::Assets::TextureAsset>(name);
            auto *bad = manager.Get(truncated);
            CHECK_RENDER(bad != nullptr);
            if (bad != nullptr) {
                if (bad->IsPlaceholder()) {
                    CHECK_RENDER(!bad->GetError().empty());
                } else {
                    // stb_image is permissive about some trailing truncations;
                    // either outcome is safe as long as the decoded texture is valid.
                    CHECK_RENDER(bad->GetTexture().IsValid());
                }
            }
            CHECK_RENDER(manager.Release(truncated));
        }

        unsigned char randomBytes[256];
        for (std::size_t i = 0; i < sizeof(randomBytes); ++i) {
            randomBytes[i] = static_cast<unsigned char>((i * 37u + 11u) & 0xffu);
        }
        if (WriteBytes(root / "textures" / "random.bin", randomBytes, sizeof(randomBytes))) {
            auto randomAsset = manager.Load<Engine::Assets::TextureAsset>("textures/random.bin");
            auto *bad = manager.Get(randomAsset);
            CHECK_RENDER(bad != nullptr);
            if (bad != nullptr) {
                CHECK_RENDER(bad->IsPlaceholder());
                CHECK_RENDER(!bad->GetError().empty());
            }
            CHECK_RENDER(manager.Release(randomAsset));
        }

        CHECK_RENDER(manager.GetLiveAssetCount() == 0);
        manager.Shutdown();
        CHECK_RENDER(manager.GetLiveAssetCount() == 0);
    }

    std::filesystem::remove_all(root, error);
}

void TestStateAndCounters(Engine::Render::RenderDevice &device) {
    device.ResetCounters();
    CHECK_RENDER(device.GetStateChangeCount() == 0);
    device.SetDepthTest(true);
    CHECK_RENDER(device.GetStateChangeCount() == 1);
    device.SetDepthTest(true);
    CHECK_RENDER(device.GetStateChangeCount() == 1);
    device.SetDepthTest(false);
    CHECK_RENDER(device.GetStateChangeCount() == 2);
    device.SetBlend(true);
    device.SetBlend(false);
    CHECK_RENDER(device.GetStateChangeCount() == 4);
    device.SetScissor(true, 0, 0, 32, 32);
    device.SetScissor(true, 0, 0, 32, 32);
    device.SetScissor(false, 0, 0, 32, 32);
    CHECK_RENDER(device.GetStateChangeCount() == 6);
    CHECK_RENDER(device.GetDrawCallCount() == 0);
}

// ENG-P3-001 (F10): resource uploads and creation leave the caller's GL state
// alone, draws disable attributes a previous layout enabled, and a failed
// Create (shader, resize) keeps the previous valid object. No GL errors.
void TestGlStateHygiene(Engine::Render::RenderDevice &device) {
    while (glGetError() != GL_NO_ERROR) {
    }
    const std::uint64_t errorsBefore = device.GetErrorCount();

    // Index upload with no VAO bound (core profile) and with a foreign VAO
    // bound: neither may error, and the foreign VAO's element binding stays 0.
    glBindVertexArray(0);
    const std::uint32_t indices[] = {0, 1, 2};
    Engine::Render::IndexBuffer unbound;
    CHECK_RENDER(unbound.Create(indices, 3));
    CHECK_RENDER(glGetError() == GL_NO_ERROR);
    GLuint foreign = 0;
    glGenVertexArrays(1, &foreign);
    glBindVertexArray(foreign);
    Engine::Render::IndexBuffer inside;
    CHECK_RENDER(inside.Create(indices, 3));
    CHECK_RENDER(inside.Update(indices, 3));
    GLint element = -1;
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &element);
    CHECK_RENDER(element == 0);
    glBindVertexArray(0);
    glDeleteVertexArrays(1, &foreign);

    // Texture creation and sampler changes restore the bound texture.
    const unsigned char red[] = {255, 0, 0, 255};
    const unsigned char blue[] = {0, 0, 255, 255};
    Engine::Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.pixels = red;
    Engine::Render::Texture2D first;
    CHECK_RENDER(first.Create(desc));
    device.BindTexture(first, 0);
    Engine::Render::Texture2D second;
    desc.pixels = blue;
    CHECK_RENDER(second.Create(desc));
    second.SetFilter(Engine::Render::TextureFilter::Nearest);
    second.SetWrap(Engine::Render::TextureWrap::Repeat);
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    CHECK_RENDER(bound != 0);
    GLint firstHandle = 0;
    {
        // The handle of `first` is whatever is bound right after BindTexture.
        device.BindTexture(first, 0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &firstHandle);
    }
    CHECK_RENDER(bound == firstHandle);

    // A/B/A layouts. The shader reads location 2; layout B does not provide
    // it, so with the attribute correctly disabled the generic value
    // (0, 0, 0, 1) is used (black). A stale enabled attribute would keep
    // reading layout A's red colours.
    const char *vertex =
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 2) in vec4 aColor;\n"
        "out vec4 vColor;\n"
        "void main() { vColor = aColor; gl_Position = vec4(aPosition, 0.0, 1.0); }\n";
    const char *fragment = "#version 330 core\n"
                           "in vec4 vColor;\n"
                           "out vec4 FragColor;\n"
                           "void main() { FragColor = vColor; }\n";
    Engine::Render::Shader shader;
    REQUIRE_RENDER(shader.Create(vertex, fragment), "hygiene shader");
    const float coloured[] = {-1.0f, -1.0f, 1.0f, 0.0f,  0.0f, 1.0f, 3.0f, -1.0f, 1.0f,
                              0.0f,  0.0f,  1.0f, -1.0f, 3.0f, 1.0f, 0.0f, 0.0f,  1.0f};
    const float plain[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    Engine::Render::VertexBuffer bufferA;
    Engine::Render::VertexBuffer bufferB;
    REQUIRE_RENDER(bufferA.Create(coloured, sizeof(coloured)), "layout A buffer");
    REQUIRE_RENDER(bufferB.Create(plain, sizeof(plain)), "layout B buffer");
    const Engine::Render::VertexLayout layoutA({{0, 2, 0}, {2, 4, 8}}, 24);
    const Engine::Render::VertexLayout layoutB({{0, 2, 0}}, 8);
    Engine::Render::Framebuffer target;
    REQUIRE_RENDER(target.Create(16, 16), "hygiene target");
    const auto drawAndRead = [&](const Engine::Render::VertexBuffer &buffer,
                                 const Engine::Render::VertexLayout &layout) {
        target.Bind();
        device.SetViewport(0, 0, target.GetWidth(), target.GetHeight());
        device.Clear(Engine::Render::Color(0.5f, 0.5f, 0.5f, 1.0f));
        device.Draw(buffer, layout, shader, Engine::Render::PrimitiveType::Triangles, 3);
        target.Unbind();
        std::vector<unsigned char> pixels;
        CHECK_RENDER(target.ReadPixels(pixels));
        return pixels.empty() ? Pixel{} : PixelAt(pixels, target.GetWidth(), 4, 4);
    };
    const Pixel a1 = drawAndRead(bufferA, layoutA);
    CHECK_RENDER(device.GetEnabledAttributeMask() == ((1u << 0) | (1u << 2)));
    const Pixel b = drawAndRead(bufferB, layoutB);
    CHECK_RENDER(device.GetEnabledAttributeMask() == (1u << 0));
    const Pixel a2 = drawAndRead(bufferA, layoutA);
    CHECK_RENDER(Near(a1.r, 1.0f) && Near(a1.g, 0.0f) && Near(a1.b, 0.0f));
    CHECK_RENDER(Near(b.r, 0.0f) && Near(b.g, 0.0f) && Near(b.b, 0.0f) && Near(b.a, 1.0f));
    CHECK_RENDER(Near(a2.r, 1.0f) && Near(a2.g, 0.0f));

    // A failed shader keeps the previous program and the bound program.
    GLint programBefore = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &programBefore);
    CHECK_RENDER(!shader.Create("#version 330 core\nvoid main() { broken; }\n", fragment));
    CHECK_RENDER(shader.IsValid() && !shader.GetError().empty());
    GLint programAfter = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &programAfter);
    CHECK_RENDER(programAfter == programBefore);
    const Pixel again = drawAndRead(bufferA, layoutA);
    CHECK_RENDER(Near(again.r, 1.0f));

    // Target resize: creating or resizing another target keeps the caller's
    // framebuffer bound; a failed resize keeps the previous target.
    target.Bind();
    GLint drawBefore = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawBefore);
    Engine::Render::Framebuffer other;
    CHECK_RENDER(other.Create(8, 8));
    CHECK_RENDER(other.Create(32, 24));
    GLint drawAfter = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawAfter);
    CHECK_RENDER(drawAfter == drawBefore && drawBefore != 0);
    target.Unbind();
    CHECK_RENDER(other.GetWidth() == 32 && other.GetHeight() == 24);
    CHECK_RENDER(!other.Create(0, 24));
    CHECK_RENDER(other.IsValid() && other.GetWidth() == 32 && other.GetHeight() == 24);
    std::vector<unsigned char> resized;
    CHECK_RENDER(other.ReadPixels(resized) && resized.size() == 32u * 24u * 4u);
    CHECK_RENDER(target.Create(64, 64) && target.GetWidth() == 64);
    const Pixel afterResize = drawAndRead(bufferA, layoutA);
    CHECK_RENDER(Near(afterResize.r, 1.0f));

    CHECK_RENDER(glGetError() == GL_NO_ERROR);
    CHECK_RENDER(device.GetErrorCount() == errorsBefore);
}

} // namespace

// P19: asynchronous GPU frame timer used by the developer overlay.
void TestGpuTimer(Engine::Render::RenderDevice &device) {
    const auto before = Engine::Render::RenderDevice::GetLiveResourceCount();
    {
        Engine::Render::GpuTimer timer;
        CHECK_RENDER(!timer.HasResult());
        timer.Begin(); // invalid timer: no-op
        timer.End();
        CHECK_RENDER(timer.Create());
        CHECK_RENDER(Engine::Render::RenderDevice::GetLiveResourceCount() ==
                     before + 2 * Engine::Render::GpuTimer::kRing);
        Engine::Render::Framebuffer target;
        CHECK_RENDER(target.Create(32, 32));
        std::vector<unsigned char> pixels;
        for (int frame = 0; frame < 12 && !timer.HasResult(); ++frame) {
            timer.Begin();
            target.Bind();
            device.SetViewport(0, 0, 32, 32);
            device.Clear(Engine::Render::Color(0.2f, 0.3f, 0.4f, 1.0f));
            Engine::Render::Framebuffer::Unbind();
            timer.End();
            CHECK_RENDER(target.ReadPixels(pixels)); // forces completion
        }
        timer.Begin();
        timer.End();
        CHECK_RENDER(timer.HasResult());
        CHECK_RENDER(timer.GetMilliseconds() >= 0.0 && timer.GetMilliseconds() < 1000.0);
        CHECK_RENDER(timer.GetResultFrame() >= 1);
    }
    CHECK_RENDER(Engine::Render::RenderDevice::GetLiveResourceCount() == before);
}

int main() {
    if (!HasDisplay()) {
        std::cerr << "SKIP: no DISPLAY or WAYLAND_DISPLAY; run under Xvfb in CI\n";
        return 77;
    }

    Engine::Window window;
    Engine::WindowConfig config;
    config.title = "Engine render tests";
    config.width = 64;
    config.height = 64;
    config.vsync = false;
    if (!window.Create(config)) {
        std::cerr << "FAIL: could not create the render-test window\n";
        return 1;
    }

    {
        Engine::Render::RenderDevice device(window);
        if (!device.IsValid()) {
            std::cerr << "FAIL: RenderDevice is invalid\n";
            window.Destroy();
            return 1;
        }
        std::cout << "renderer=" << device.GetRendererInfo() << '\n';

        TestShaderFailure();
        TestColouredTriangle(device);
        TestTexturedQuad(device);
        TestAssetTextureAndRender(device);
        TestStateAndCounters(device);
        TestGpuTimer(device);
        TestGlStateHygiene(device);
    }

    if (Engine::Render::RenderDevice::GetLiveResourceCount() != 0) {
        ++g_failures;
        std::cerr << "FAIL: live GL resources after device teardown: "
                  << Engine::Render::RenderDevice::GetLiveResourceCount() << '\n';
    }

    window.Destroy();
    if (Engine::Render::RenderDevice::GetLiveResourceCount() != 0) {
        ++g_failures;
        std::cerr << "FAIL: live GL resources after window teardown: "
                  << Engine::Render::RenderDevice::GetLiveResourceCount() << '\n';
    }

    if (g_failures == 0) {
        std::cout << "render_tests=pass\n";
    }
    return g_failures == 0 ? 0 : 1;
}
