#define GL_GLEXT_PROTOTYPES
#include "Engine/Core/Application.hpp"
#include <GL/gl.h>
#include <iostream>
#include <string>
namespace {
class Sandbox final : public Engine::Application {
  public:
    Sandbox(int limit, bool metrics)
        : Application(Engine::Config{}), m_Limit(limit), m_Metrics(metrics) {}
    void Initialize() override { m_Start = GetTime(); }
    void Update(float) override {
        auto &input = GetInputSystem();
        if (input.GetKeyboard().IsKeyJustPressed(GLFW_KEY_ESCAPE))
            Close();
        if (auto *pad = input.GetFirstGamepad())
            m_Red = 0.2f + 0.1f * pad->GetAxis(GLFW_GAMEPAD_AXIS_LEFT_X);
        ++m_Frames;
        if (m_Limit > 0 && m_Frames >= m_Limit)
            Close();
    }
    void Render() override {
        glClearColor(m_Red, 0.3f, 0.4f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    void Shutdown() override {
        const double elapsed = GetTime() - m_Start;
        if (m_Metrics && elapsed > 0)
            std::cout << "frames=" << m_Frames << " seconds=" << elapsed
                      << " FPS=" << static_cast<double>(m_Frames) / elapsed << '\n';
    }

  private:
    int m_Limit, m_Frames = 0;
    bool m_Metrics;
    double m_Start = 0;
    float m_Red = 0.2f;
};
} // namespace
int main(int argc, char **argv) {
    try {
        int frames = 0;
        bool metrics = false;
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--metrics")
                metrics = true;
            else if (arg == "--frames" && i + 1 < argc) {
                frames = std::stoi(argv[++i]);
                if (frames <= 0)
                    throw std::invalid_argument("frames must be positive");
            } else
                throw std::invalid_argument("Usage: Sandbox [--frames N] [--metrics]");
        }
        Sandbox app(frames, metrics);
        app.Run();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "Sandbox: " << e.what() << '\n';
        return 1;
    }
}
