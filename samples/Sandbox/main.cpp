#include "Engine/Core/Application.hpp"
#include "Engine/Core/Log.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"

#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

const char *kVertexShader = "#version 330 core\n"
                            "layout(location = 0) in vec2 aPosition;\n"
                            "layout(location = 1) in vec2 aUV;\n"
                            "out vec2 vUV;\n"
                            "void main() { vUV = aUV; gl_Position = vec4(aPosition, 0.0, 1.0); }\n";

const char *kFragmentShader =
    "#version 330 core\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uTexture;\n"
    "uniform float uTint;\n"
    "out vec4 FragColor;\n"
    "void main() { FragColor = vec4(texture(uTexture, vUV).rgb * uTint, 1.0); }\n";

const float kQuadVertices[] = {
    -1.0f, -1.0f, 0.0f, 0.0f, // bottom-left
    1.0f,  -1.0f, 1.0f, 0.0f, // bottom-right
    1.0f,  1.0f,  1.0f, 1.0f, // top-right
    -1.0f, 1.0f,  0.0f, 1.0f  // top-left
};

const std::uint32_t kQuadIndices[] = {0, 1, 2, 0, 2, 3};

const unsigned char kTexturePixels[] = {
    235, 64,  52,  255, // red-orange
    52,  168, 235, 255, // blue
    52,  235, 123, 255, // green
    245, 235, 90,  255  // yellow
};

class Sandbox final : public Engine::Application {
  public:
    Sandbox(int limit, bool metrics, std::string screenshot)
        : Application(Engine::Config{}), m_Limit(limit), m_Metrics(metrics),
          m_ScreenshotPath(std::move(screenshot)), m_Layout({{0, 2, 0}, {1, 2, 8}}, 16) {}

    void Initialize() override {
        m_Start = GetTime();
        try {
            m_Device = std::make_unique<Engine::Render::RenderDevice>(GetWindow());
            if (!m_Device->IsValid()) {
                throw std::runtime_error("RenderDevice initialization failed");
            }
            if (!m_Shader.Create(kVertexShader, kFragmentShader)) {
                throw std::runtime_error("shader creation failed: " + m_Shader.GetError());
            }
            if (!m_Quad.Create(kQuadVertices, sizeof(kQuadVertices))) {
                throw std::runtime_error("quad vertex-buffer creation failed");
            }
            if (!m_Indices.Create(kQuadIndices, 6)) {
                throw std::runtime_error("quad index-buffer creation failed");
            }

            Engine::Render::TextureDesc texture;
            texture.width = 2;
            texture.height = 2;
            texture.format = Engine::Render::TextureFormat::RGBA8;
            texture.filter = Engine::Render::TextureFilter::Nearest;
            texture.wrap = Engine::Render::TextureWrap::ClampToEdge;
            texture.pixels = kTexturePixels;
            if (!m_Texture.Create(texture)) {
                throw std::runtime_error("texture creation failed");
            }
        } catch (...) {
            DestroyRenderResources();
            throw;
        }
    }

    void Update(float) override {
        auto &input = GetInputSystem();
        if (input.GetKeyboard().IsKeyJustPressed(Engine::Key::Escape)) {
            Close();
        }
        if (auto *pad = input.GetFirstGamepad()) {
            m_Tint = 0.2f + 0.1f * pad->GetAxis(Engine::GamepadAxis::LeftX);
        }
        ++m_Frames;
        if (m_Limit > 0 && m_Frames >= m_Limit) {
            Close();
        }
    }

    void Render() override {
        if (!m_Device || !m_Device->IsValid()) {
            return;
        }
        const std::size_t width = GetFramebufferWidth();
        const std::size_t height = GetFramebufferHeight();
        if (width == 0 || height == 0) {
            return;
        }

        m_Device->SetViewport(0, 0, static_cast<int>(width), static_cast<int>(height));
        m_Device->Clear(Engine::Render::Color(0.05f, 0.06f, 0.09f, 1.0f));
        m_Device->BindTexture(m_Texture, 0);
        m_Device->SetUniformInt(m_Shader, "uTexture", 0);
        m_Device->SetUniformFloat(m_Shader, "uTint", m_Tint);
        m_Device->Draw(m_Quad, m_Layout, m_Shader, Engine::Render::PrimitiveType::Triangles, 6,
                       &m_Indices);

        if (!m_ScreenshotPath.empty() && !m_ScreenshotWritten) {
            WriteScreenshot(width, height);
            m_ScreenshotWritten = true;
        }
    }

    void Shutdown() override {
        const double elapsed = GetTime() - m_Start;
        if (m_Metrics && elapsed > 0) {
            std::cout << "frames=" << m_Frames << " seconds=" << elapsed
                      << " FPS=" << static_cast<double>(m_Frames) / elapsed << '\n';
        }
        DestroyRenderResources();
    }

  private:
    void WriteScreenshot(std::size_t width, std::size_t height) {
        std::vector<unsigned char> pixels;
        if (!m_Device->ReadPixels(0, 0, static_cast<int>(width), static_cast<int>(height),
                                  pixels)) {
            Engine::Log::Error("Sandbox screenshot readback failed");
            return;
        }

        std::ofstream output(m_ScreenshotPath, std::ios::binary);
        if (!output) {
            Engine::Log::Error("Sandbox could not open screenshot path: ", m_ScreenshotPath);
            return;
        }
        output << "P6\n" << width << ' ' << height << "\n255\n";
        for (std::size_t row = 0; row < height; ++row) {
            const std::size_t y = height - 1 - row; // OpenGL rows are bottom-up.
            for (std::size_t x = 0; x < width; ++x) {
                const std::size_t index = (y * width + x) * 4u;
                output.put(static_cast<char>(pixels[index]));
                output.put(static_cast<char>(pixels[index + 1]));
                output.put(static_cast<char>(pixels[index + 2]));
            }
        }
        if (!output) {
            Engine::Log::Error("Sandbox screenshot write failed: ", m_ScreenshotPath);
        }
    }

    void DestroyRenderResources() noexcept {
        m_Texture.Destroy();
        m_Indices.Destroy();
        m_Quad.Destroy();
        m_Shader.Destroy();
        m_Device.reset();
    }

    int m_Limit;
    int m_Frames = 0;
    bool m_Metrics;
    std::string m_ScreenshotPath;
    bool m_ScreenshotWritten = false;
    double m_Start = 0.0;
    float m_Tint = 1.0f;

    std::unique_ptr<Engine::Render::RenderDevice> m_Device;
    Engine::Render::Shader m_Shader;
    Engine::Render::VertexBuffer m_Quad;
    Engine::Render::IndexBuffer m_Indices;
    Engine::Render::Texture2D m_Texture;
    Engine::Render::VertexLayout m_Layout;
};

} // namespace

int main(int argc, char **argv) {
    try {
        int frames = 0;
        bool metrics = false;
        std::string screenshot;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--metrics") {
                metrics = true;
            } else if (arg == "--frames" && i + 1 < argc) {
                frames = std::stoi(argv[++i]);
                if (frames <= 0) {
                    throw std::invalid_argument("frames must be positive");
                }
            } else if (arg == "--screenshot" && i + 1 < argc) {
                screenshot = argv[++i];
            } else {
                throw std::invalid_argument(
                    "Usage: Sandbox [--frames N] [--metrics] [--screenshot PATH]");
            }
        }
        Sandbox app(frames, metrics, screenshot);
        app.Run();
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "Sandbox: " << error.what() << '\n';
        return 1;
    }
}
