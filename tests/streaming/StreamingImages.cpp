#include "../render3d/TestSupport.hpp"
#include "Engine/Assets/AsyncAssetLoader.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/World/WorldStreaming.hpp"
#include <chrono>
#include <cstdlib>
using namespace Engine;
using namespace Engine::Render3D;
void Run(Window &window, bool verifyBudgets) {
    Render::RenderDevice device(window);
    std::cout << "renderer=" << device.GetRendererInfo() << '\n';
    Assets::AssetManager assets(&device, STREAM_ASSET_ROOT);
    Jobs::JobSystem jobs(4);
    Assets::AsyncAssetLoader loader(assets, jobs, {1024u * 1024u, 64u * 1024u * 1024u, 64});
    auto texture = loader.Request<Assets::TextureAsset>("tileset.png");
    auto model = loader.Request<Assets::ModelAsset>("gltf/BoxVertexColors/BoxVertexColors.glb");
    auto audio = loader.Request<Assets::AudioAsset>("audio/tone.wav");
    std::vector<Assets::AsyncTicket> parallelImages;
    for (unsigned i = 0; i < 8; ++i)
        parallelImages.push_back(loader.Request<Assets::TextureAsset>("tileset.png"));
    jobs.WaitIdle();
    std::size_t frames = 0, uploads = 0;
    double peak = 0;
    while (loader.GetStatistics().pending) {
        const auto s = loader.Pump({1, 1024u * 1024u, verifyBudgets ? 2.0 : 100.0});
        CHECK3D(s.uploads <= 1);
        uploads += s.uploads;
        peak = std::max(peak, s.pumpMilliseconds);
        std::cout << "async_frame=" << frames << " main_thread_ms=" << s.pumpMilliseconds
                  << " uploaded_bytes=" << s.uploadedBytes << " pending=" << s.pending << '\n';
        CHECK3D(++frames < 20);
    }
    if (verifyBudgets)
        CHECK3D(peak <= 2 && loader.GetStatistics().budgetOverruns == 0);
    CHECK3D(loader.GetState(texture) == Assets::AsyncState::Ready);
    CHECK3D(loader.GetState(model) == Assets::AsyncState::Ready);
    auto th = loader.Take<Assets::TextureAsset>(texture);
    auto mh = loader.Take<Assets::ModelAsset>(model);
    auto ah = loader.Take<Assets::AudioAsset>(audio);
    for (auto ticket : parallelImages) {
        auto handle = loader.Take<Assets::TextureAsset>(ticket);
        CHECK3D(handle == th);
        assets.Release(handle);
    }
    CHECK3D(assets.Get(th) && assets.Get(th)->GetTexture().IsValid());
    CHECK3D(assets.Get(mh) && assets.Get(mh)->GetModel());
    CHECK3D(assets.Get(ah) && assets.Get(ah)->GetEncodedData());
    auto duplicate = loader.Request<Assets::TextureAsset>("tileset.png");
    CHECK3D(loader.GetState(duplicate) == Assets::AsyncState::Ready);
    CHECK3D(loader.GetStatistics().pending == 0 && loader.GetStatistics().reservedBytes == 0);
    auto same = loader.Take<Assets::TextureAsset>(duplicate);
    CHECK3D(same == th && assets.GetReferenceCount(th) == 2);
    assets.Release(same);
    auto tooLarge = loader.Request<Assets::TextureAsset>("sample-map-reference.png");
    jobs.WaitIdle();
    loader.Pump({1, 1, 100});
    CHECK3D(loader.GetState(tooLarge) == Assets::AsyncState::Failed);
    CHECK3D(loader.GetError(tooLarge).find("per-frame upload bytes") != std::string::npos);
    loader.Cancel(tooLarge);
    Renderer3D renderer(320, 240);
    Camera3D camera;
    camera.aspect = 320.0f / 240;
    camera.position = {20, 18, 28};
    camera.target = {8, 1, 8};
    World::TerrainTile t;
    t.samples = 17;
    t.spacing = 1;
    for (int z = 0; z < 17; ++z)
        for (int x = 0; x < 17; ++x)
            t.heights.push_back(float(x) * .05f + float(z) * .025f);
    auto p =
        World::DecodeCell(World::CookCell(t, {{4, t.Height(4, 4), 4}, {10, t.Height(10, 10), 10}}));
    Model fine(p->terrainLods.front()), coarse(p->terrainLods.back());
    RenderSettings settings;
    settings.shadows = false;
    settings.bloom = false;
    settings.fxaa = false;
    settings.skybox = false;
    const auto full = renderer.Render(camera, fine.Instances(), {}, settings);
    const auto a = renderer.ReadPixels();
    const auto low = renderer.Render(camera, coarse.Instances(), {}, settings);
    const auto b = renderer.ReadPixels();
    const double difference = Difference(a, b);
    CHECK3D(difference < .5);
    CHECK3D(low.triangles < full.triangles);
    SavePPM("build/streaming-terrain-lod.ppm", 320, 240, b);
    Model detailed(p->detailedProp), aggregate(p->aggregateProps);
    std::vector<Instance> children;
    for (auto position : p->props) {
        auto draws = detailed.Instances(TRS(position));
        children.insert(children.end(), draws.begin(), draws.end());
    }
    const auto near = renderer.Render(camera, children, {}, settings);
    const auto far = renderer.Render(camera, aggregate.Instances(), {}, settings);
    CHECK3D(far.triangles < near.triangles);
    CHECK3D(far.drawCalls == 1);
    SavePPM("build/streaming-hlod.ppm", 320, 240, renderer.ReadPixels());
    assets.Release(th);
    assets.Release(mh);
    assets.Release(ah);
    CHECK3D(assets.GetLiveAssetCount() == 0);
    loader.Shutdown();
    jobs.Shutdown();
    std::cout << "async uploads=" << uploads << " pump_frames=" << frames
              << " diagnostic_peak_ms=" << peak << " planar_lod_error=" << difference
              << " terrain_triangles=" << full.triangles << '/' << low.triangles
              << " prop_triangles=" << near.triangles << '/' << far.triangles << '\n';
}
int main(int argc, char **argv) {
    const bool verifyBudgets = argc == 2 && std::string(argv[1]) == "--verify-budgets";
    if (argc > 1 && !verifyBudgets)
        return 2;
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return 77;
    try {
        Window window;
        WindowConfig config;
        config.width = 320;
        config.height = 240;
        config.title = "Async assets, terrain LOD and HLOD";
        config.vsync = false;
        if (!window.Create(config))
            return 1;
        const auto baseline = Render::RenderDevice::GetLiveResourceCount();
        Run(window, verifyBudgets);
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == baseline);
        std::cout << "streaming GPU resources=" << Render::RenderDevice::GetLiveResourceCount()
                  << '\n';
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    return failures ? 1 : 0;
}
