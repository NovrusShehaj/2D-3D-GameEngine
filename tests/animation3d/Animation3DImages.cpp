#include "../render3d/TestSupport.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Physics3D/World.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include <chrono>
#include <cstdlib>
using namespace Engine;
using namespace Engine::Render3D;
void Run() {
    Assets::AssetManager assets(nullptr, "tests/assets/animation3d");
    ModelData data;
    std::string error;
    if (!GltfLoader::Load(assets, "humanoid.gltf", data, error))
        throw std::runtime_error(error);
    for (auto &m : data.materials)
        m.unlit = true;
    // Exercise true multi-influence deformation as well as rigid limb weights.
    for (auto &mesh : data.meshes)
        for (auto &v : mesh.vertices)
            if (v.joints[0] > 0) {
                v.joints[1] = 0;
                v.weights = {.75f, .25f, 0, 0};
            }
    Model model(data);
    Renderer3D renderer(256, 256);
    Camera3D camera;
    camera.position = {0, 1, 4};
    camera.target = {0, 1, 0};
    RenderSettings settings;
    settings.shadows = false;
    settings.bloom = false;
    settings.fxaa = false;
    settings.skybox = false;
    Lighting light;
    for (float time : {0.0f, .25f, .5f, .75f}) {
        const auto pose = Animation::SampleClip(data.rig, data.clips[1], time, false);
        auto items = model.Instances(Mat4{}, &pose);
        auto stats = renderer.Render(camera, items, light, settings);
        CHECK3D(stats.skinnedInstances == 1);
        auto gpu = renderer.ReadPixels();
        ModelData cpu;
        cpu.materials = data.materials;
        cpu.images = data.images;
        // Independent CPU linear blend skinning of imported vertices. The pose
        // unit tests separately check known analytic clip/bind transforms.
        for (auto &item : items) {
            auto mesh = data.meshes[item.mesh];
            for (auto &v : mesh.vertices) {
                Vec3 position{};
                for (std::size_t j = 0; j < 4; ++j)
                    if (v.weights[j] > 0)
                        position += TransformPoint((*item.skinMatrices)[v.joints[j]], v.position) *
                                    v.weights[j];
                v.position = TransformPoint(item.transform, position);
                v.weights = {};
                v.joints = {};
            }
            cpu.meshes.push_back(std::move(mesh));
        }
        Model reference(cpu);
        renderer.Render(camera, reference.Instances(), light, settings);
        const auto expected = renderer.ReadPixels();
        const auto difference = Difference(gpu, expected);
        std::cout << "sampled pose t=" << time << " CPU/GPU mean RGBA error=" << difference << '\n';
        CHECK3D(difference < .5);
        SavePPM("build/animation3d-pose-" + std::to_string(time) + ".ppm", 256, 256, gpu);
    }
    // Every character has its own pose palette; geometry remains shared and
    // the backend issues an actual single instanced draw for all 100.
    std::vector<Instance> crowd;
    for (int i = 0; i < 100; ++i) {
        auto pose = Animation::SampleClip(data.rig, data.clips[1], static_cast<float>(i % 13) / 13);
        auto instances = model.Instances(TRS({(static_cast<float>(i % 10) - 4.5f) * 1.4f, 0,
                                              (static_cast<float>(i / 10) - 4.5f) * 1.4f}),
                                         &pose);
        crowd.insert(crowd.end(), instances.begin(), instances.end());
    }
    camera.position = {17, 20, 24};
    camera.target = {0, .9f, 0};
    renderer.Resize(640, 480);
    camera.aspect = 640.0f / 480;
    const auto start = std::chrono::steady_clock::now();
    auto stats = renderer.Render(camera, crowd, light, settings);
    const auto image = renderer.ReadPixels();
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    CHECK3D(stats.submitted == 100 && stats.visible == 100 && stats.skinnedInstances == 100);
    CHECK3D(stats.drawCalls == 1);
    SavePPM("build/animation3d-crowd.ppm", 640, 480, image);
    std::cout << "crowd submitted=" << stats.submitted << " visible=" << stats.visible
              << " skinned=" << stats.skinnedInstances << " draws=" << stats.drawCalls
              << " triangles=" << stats.triangles << " render_and_readback_ms=" << ms << '\n';
    auto invalid = crowd.front();
    invalid.skinMatrices = std::make_shared<const std::vector<Mat4>>(1);
    bool rejected = false;
    try {
        renderer.Render(camera, {invalid}, light, settings);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    CHECK3D(rejected);
    Physics3D::World physics;
    Physics3D::BodyDesc body;
    body.pose.position = {0, 1, 0};
    physics.AddBody(body);
    auto lines = physics.DebugDraw();
    auto debug = renderer.Render(camera, {}, light, settings, lines);
    CHECK3D(debug.debugDrawCalls == 1);
    CHECK3D(!lines.empty());
}
int main() {
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return 77;
    try {
        Window window;
        WindowConfig config;
        config.width = 256;
        config.height = 256;
        config.title = "Skeletal pose and crowd regression";
        config.vsync = false;
        if (!window.Create(config))
            return 1;
        const auto baseline = Render::RenderDevice::GetLiveResourceCount();
        Run();
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == baseline);
        std::cout << "GPU resources after=" << Render::RenderDevice::GetLiveResourceCount() << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "animation image failures=" << failures << '\n';
    return failures ? 1 : 0;
}
