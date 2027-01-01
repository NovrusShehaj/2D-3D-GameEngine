#include "game.hpp"

#include <Engine/Core/Application.hpp>
#include <Engine/Render3D/Renderer3D.hpp>
#include <memory>

namespace {
class Game final : public Engine::Application {
  public:
    Game(const std::string &title, int frames)
        : Application(Settings(title, frames)), limit(frames) {}
    void Initialize() override {
        renderer = std::make_unique<Engine::Render3D::Renderer3D>(
            static_cast<int>(GetFramebufferWidth()), static_cast<int>(GetFramebufferHeight()));
        Engine::Render3D::ModelData data;
        Engine::Render3D::MeshData mesh;
        for (const Engine::Vec3 point :
             {Engine::Vec3{-1, -1, 0}, Engine::Vec3{1, -1, 0}, Engine::Vec3{0, 1, 0}}) {
            Engine::Render3D::Vertex vertex;
            vertex.position = point;
            vertex.normal = {0, 0, 1};
            mesh.vertices.push_back(vertex);
        }
        mesh.indices = {0, 1, 2};
        data.meshes.push_back(mesh);
        Engine::Render3D::Material material;
        material.baseColor = {0.2f, 0.8f, 0.5f, 1};
        material.unlit = true;
        data.materials.push_back(material);
        model = std::make_unique<Engine::Render3D::Model>(data);
        camera.position = {0, 0, 4};
        camera.target = {0, 0, 0};
    }
    void Render() override {
        const int width = static_cast<int>(GetFramebufferWidth());
        const int height = static_cast<int>(GetFramebufferHeight());
        if (width <= 0 || height <= 0)
            return;
        if (renderer->GetWidth() != width || renderer->GetHeight() != height)
            renderer->Resize(width, height);
        camera.aspect = static_cast<float>(width) / static_cast<float>(height);
        renderer->Render(camera, model->Instances());
        renderer->Present(width, height);
        if (limit > 0 && ++rendered >= limit)
            Close();
    }
    void Shutdown() override {
        model.reset();
        renderer.reset();
    }

  private:
    static Engine::Config Settings(const std::string &title, int frames) {
        Engine::Config config;
        config.title = title + " - 3D";
        config.vsync = frames == 0;
        return config;
    }
    int limit, rendered = 0;
    Engine::Render3D::Camera3D camera;
    std::unique_ptr<Engine::Render3D::Renderer3D> renderer;
    std::unique_ptr<Engine::Render3D::Model> model;
};
} // namespace

int RunGame(const std::string &title, int frames) {
    Game game(title, frames);
    game.Run();
    return 0;
}
