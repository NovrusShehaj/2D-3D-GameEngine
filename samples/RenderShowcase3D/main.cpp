#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Core/Application.hpp"
#include "Engine/Render3D/Renderer3D.hpp"
#include "Engine/Scene/Scene.hpp"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace Engine;
namespace {
Config Configuration() {
    Config c;
    c.title = "RenderShowcase3D | arrows orbit | S shadows | B bloom | F FXAA";
    c.width = 960;
    c.height = 540;
    c.vsync = false;
    c.frameLimiter = true;
    c.frameLimitRate = 60;
    return c;
}
class Demo final : public Application {
  public:
    Demo(int frames, std::string capture, bool spheres)
        : Application(Configuration()), m_Frames(frames), m_Capture(std::move(capture)),
          m_Spheres(spheres) {}
    void Initialize() override {
        Assets::AssetManager assets(nullptr, SCENE3D_ASSET_ROOT);
        Render3D::ModelData data;
        std::string error;
        if (!Render3D::GltfLoader::Load(assets,
                                        m_Spheres ? "MetalRoughSpheres/MetalRoughSpheres.gltf"
                                                  : "BoxVertexColors/BoxVertexColors.glb",
                                        data, error))
            throw std::runtime_error(error);
        m_Model = std::make_unique<Render3D::Model>(data);
        m_Renderer = std::make_unique<Render3D::Renderer3D>(640, 360);
        m_Camera.aspect = 640.0f / 360;
        m_Camera.farPlane = 60;
        m_Parent = m_Scene.CreateEntity();
        m_Entity = m_Scene.CreateEntity();
        m_Scene.Add(m_Parent, Scene::Transform3D{});
        m_Scene.Add(m_Entity, Scene::Transform3D{});
        m_Scene.SetParent(m_Entity, m_Parent);
        if (m_Spheres) {
            const auto bounds = m_Model->GetBounds();
            m_Target = (bounds.min + bounds.max) / 2;
            m_Distance = Length(bounds.max - bounds.min) * 1.4f;
            m_Camera.farPlane = m_Distance * 5;
        } else {
            m_Target = {.5f, .4f, .5f};
            m_Distance = 5;
            Render3D::ModelData floor;
            Render3D::MeshData mesh;
            mesh.vertices.resize(4);
            mesh.vertices[0].position = {-5, -.01f, -5};
            mesh.vertices[1].position = {-5, -.01f, 5};
            mesh.vertices[2].position = {5, -.01f, 5};
            mesh.vertices[3].position = {5, -.01f, -5};
            for (auto &v : mesh.vertices) {
                v.normal = {0, 1, 0};
                mesh.bounds.Include(v.position);
            }
            mesh.indices = decltype(mesh.indices){0, 1, 2, 0, 2, 3};
            floor.meshes.push_back(mesh);
            Render3D::Material material;
            material.baseColor = {.35f, .4f, .45f, 1};
            material.metallic = 0;
            material.roughness = .7f;
            floor.materials.push_back(material);
            m_Floor = std::make_unique<Render3D::Model>(floor);
            m_Lights.spots.push_back(
                {{2, 4, 3}, {-1, -3, -2}, {.3f, .6f, 1}, 35, 20, .3f, .7f, true});
            m_Lights.points.push_back({{-2, 2, 1}, {1, .3f, .08f}, 15, 10});
        }
        if (!m_Capture.empty())
            std::filesystem::create_directories(m_Capture);
    }
    void Update(float dt) override {
        auto &k = GetInputSystem().GetKeyboard();
        if (k.IsKeyJustPressed(Key::Escape))
            Close();
        if (k.IsKeyJustPressed(Key::S))
            m_Settings.shadows = !m_Settings.shadows;
        if (k.IsKeyJustPressed(Key::B))
            m_Settings.bloom = !m_Settings.bloom;
        if (k.IsKeyJustPressed(Key::F))
            m_Settings.fxaa = !m_Settings.fxaa;
        if (m_Frames > 0)
            m_Angle += .005f;
        else {
            if (k.IsKeyPressed(Key::Right))
                m_Angle += dt;
            if (k.IsKeyPressed(Key::Left))
                m_Angle -= dt;
        }
        m_Camera.target = m_Target;
        m_Camera.position = m_Target + Vec3{std::sin(m_Angle) * m_Distance, m_Distance * .45f,
                                            std::cos(m_Angle) * m_Distance};
        if (m_Frames > 0 && ++m_Frame >= m_Frames)
            Close();
    }
    void Render() override {
        auto items = m_Model->Instances(m_Scene.GetWorldTransform(m_Entity));
        if (m_Floor) {
            auto floor = m_Floor->Instances();
            items.insert(items.end(), floor.begin(), floor.end());
        }
        const auto stats = m_Renderer->Render(m_Camera, items, m_Lights, m_Settings);
        m_Renderer->Present(static_cast<int>(GetFramebufferWidth()),
                            static_cast<int>(GetFramebufferHeight()));
        if (m_Frame % 60 == 0)
            std::cout << "frame=" << m_Frame << " visible=" << stats.visible
                      << " culled=" << stats.culled << " draws=" << stats.drawCalls
                      << " shadow_draws=" << stats.shadowDrawCalls
                      << " cpu_ms=" << stats.cpuMilliseconds << " gpu_ms=" << stats.gpuMilliseconds
                      << " gpu_available=" << stats.gpuTimeAvailable << '\n';
        if (!m_Capture.empty()) {
            const auto rgba = m_Renderer->ReadPixels();
            std::ostringstream name;
            name << m_Capture << "/frame-" << std::setw(4) << std::setfill('0') << m_Frame
                 << ".ppm";
            std::ofstream out(name.str(), std::ios::binary);
            out << "P6\n640 360\n255\n";
            for (int y = 359; y >= 0; --y)
                for (int x = 0; x < 640; ++x) {
                    const auto i = static_cast<std::size_t>((y * 640 + x) * 4);
                    out.write(reinterpret_cast<const char *>(rgba.data() + i), 3);
                }
            if (!out)
                throw std::runtime_error("capture failed");
        }
    }
    void Shutdown() override {
        m_Model.reset();
        m_Floor.reset();
        m_Renderer.reset();
        m_Scene.Clear();
    }

  private:
    int m_Frames = 0, m_Frame = 0;
    std::string m_Capture;
    bool m_Spheres = false;
    float m_Angle = .5f, m_Distance = 5;
    Vec3 m_Target;
    Scene::Scene m_Scene;
    Scene::Entity m_Parent, m_Entity;
    std::unique_ptr<Render3D::Model> m_Model, m_Floor;
    std::unique_ptr<Render3D::Renderer3D> m_Renderer;
    Render3D::Camera3D m_Camera;
    Render3D::Lighting m_Lights;
    Render3D::RenderSettings m_Settings;
};
} // namespace
int main(int argc, char **argv) {
    try {
        int frames = 0;
        std::string capture;
        bool spheres = false;
        for (int i = 1; i < argc; ++i) {
            const std::string a = argv[i];
            if (a == "--frames" && i + 1 < argc)
                frames = std::stoi(argv[++i]);
            else if (a == "--capture" && i + 1 < argc)
                capture = argv[++i];
            else if (a == "--spheres")
                spheres = true;
            else
                throw std::invalid_argument(
                    "RenderShowcase3D [--frames N] [--capture DIR] [--spheres]");
        }
        Demo demo(frames, capture, spheres);
        demo.Run();
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
