#include "game.hpp"

#include <Engine/Core/Application.hpp>
#include <Engine/Render/RenderDevice.hpp>
#include <Engine/Render2D/Camera2D.hpp>
#include <Engine/Render2D/DebugDraw.hpp>
#include <Engine/Render2D/SpriteBatch.hpp>
#include <memory>
#include <stdexcept>

namespace {
class Game final : public Engine::Application {
  public:
    Game(const std::string &title, int frames)
        : Application(Settings(title, frames)), limit(frames) {}
    void Initialize() override {
        device = std::make_unique<Engine::Render::RenderDevice>(GetWindow());
        if (!batch.Create(*device) || !draw.Create())
            throw std::runtime_error("Could not initialize 2D renderer");
        camera.SetVirtualResolution(320, 180);
    }
    void Render() override {
        camera.SetWindowSize(static_cast<int>(GetFramebufferWidth()),
                             static_cast<int>(GetFramebufferHeight()));
        device->Clear({0.12f, 0.2f, 0.3f, 1.0f});
        batch.Begin(camera);
        draw.Rectangle(batch, {100, 80, 120, 20}, {1, 0.5f, 0.2f, 1}, 1, true);
        batch.End();
        if (limit > 0 && ++rendered >= limit)
            Close();
    }
    void Shutdown() override {
        draw.Destroy();
        batch.Destroy();
        device.reset();
    }

  private:
    static Engine::Config Settings(const std::string &title, int frames) {
        Engine::Config config;
        config.title = title + " - 2D";
        config.vsync = frames == 0;
        return config;
    }
    int limit, rendered = 0;
    std::unique_ptr<Engine::Render::RenderDevice> device;
    Engine::Render2D::SpriteBatch batch;
    Engine::Render2D::DebugDraw draw;
    Engine::Render2D::Camera2D camera;
};
} // namespace

int RunGame(const std::string &title, int frames) {
    Game game(title, frames);
    game.Run();
    return 0;
}
