// P24 per-feature GPU/CPU cost on a dense street scene (16x16 buildings,
// 512 point lights, 4 shadowed spots, wet road). Each configuration renders
// warm-up frames, then reports median/p95 of the renderer's per-pass GPU
// timestamps and CPU binning/occlusion time. --verify-budgets checks the
// proposed per-feature budgets of ADR 0011 at the requested resolution.
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render3D/Atmosphere.hpp"
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>
using namespace Engine;
using namespace Engine::Render3D;
namespace {
MeshData BoxMesh(Vec3 h, float r, float g, float b) {
    MeshData m;
    const Vec3 p[8] = {{-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z},
                       {-h.x, -h.y, h.z},  {h.x, -h.y, h.z},  {h.x, h.y, h.z},  {-h.x, h.y, h.z}};
    const unsigned faces[6][4] = {{1, 2, 6, 5}, {4, 7, 3, 0}, {3, 7, 6, 2},
                                  {0, 1, 5, 4}, {5, 6, 7, 4}, {0, 3, 2, 1}};
    for (const auto &f : faces) {
        const auto base = static_cast<std::uint32_t>(m.vertices.size());
        const auto n = Normalize(Cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]));
        for (auto i : f) {
            Vertex v;
            v.position = p[i];
            v.normal = n;
            v.color[0] = r;
            v.color[1] = g;
            v.color[2] = b;
            m.vertices.push_back(v);
            m.bounds.Include(v.position);
        }
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return m;
}
ModelData Box(Vec3 h, float r, float g, float b, float metallic, float roughness) {
    ModelData d;
    Material m;
    m.metallic = metallic;
    m.roughness = roughness;
    d.materials.push_back(m);
    d.meshes.push_back(BoxMesh(h, r, g, b));
    return d;
}
struct Result {
    std::string name;
    std::array<double, 7> pass{};
    double gpu = 0, gpu95 = 0, cluster = 0, occlusion = 0;
    std::uint64_t draws = 0, culled = 0;
};
double Percentile(std::vector<double> v, double q) {
    std::sort(v.begin(), v.end());
    return v.empty() ? 0
                     : v[std::min(v.size() - 1, static_cast<std::size_t>(q * double(v.size())))];
}
} // namespace
int main(int argc, char **argv) {
    int width = 1280, height = 720, frames = 300;
    bool verify = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--size" && i + 2 < argc) {
            width = std::stoi(argv[++i]);
            height = std::stoi(argv[++i]);
        } else if (a == "--frames" && i + 1 < argc)
            frames = std::stoi(argv[++i]);
        else if (a == "--verify-budgets")
            verify = true;
        else {
            std::cerr << "RenderFeatureBench [--size W H] [--frames N] [--verify-budgets]\n";
            return 2;
        }
    }
    try {
        Window window;
        WindowConfig config;
        config.title = "P24 render feature benchmark";
        config.width = 320;
        config.height = 180;
        config.vsync = false;
        if (!window.Create(config))
            return 1;
        Renderer3D renderer(width, height);
        const Model ground(Box({200, .5f, 200}, .35f, .35f, .37f, 0, .7f)),
            building(Box({5, 6, 5}, .75f, .68f, .6f, 0, .85f)),
            glass(Box({5.05f, 1, 5.05f}, .3f, .4f, .5f, .9f, .15f));
        std::vector<Instance> scene;
        for (auto i : ground.Instances(TRS({0, -.5f, 0})))
            scene.push_back(i);
        for (int z = 0; z < 16; ++z)
            for (int x = 0; x < 16; ++x) {
                const Vec3 c{float(x) * 16 - 120, 6, -float(z) * 16};
                for (auto i : building.Instances(TRS(c))) {
                    i.occluder = {{-5, -6, -5}, {5, 6, 5}};
                    scene.push_back(i);
                }
                for (auto i : glass.Instances(TRS(c + Vec3{0, 3, 0})))
                    scene.push_back(i);
            }
        Lighting lighting;
        const auto sky = EvaluateSky(20.6f);
        RenderSettings base;
        ApplyAtmosphere(sky, {0, 0, .2f, 0}, .6f, lighting, base);
        renderer.SetEnvironment(16, SkyRadiance(sky, 16));
        for (int z = 0; z < 32; ++z)
            for (int x = 0; x < 16; ++x)
                lighting.points.push_back(
                    {{float(x) * 16 - 128, 4.5f, 6 - float(z) * 8}, {1, .78f, .5f}, 18, 12});
        for (int i = 0; i < 4; ++i) {
            SpotLight s;
            s.position = {float(i) * 6 - 9, 7, -10 - float(i) * 12};
            s.direction = {0, -1, -.3f};
            s.range = 20;
            s.intensity = 60;
            lighting.spots.push_back(s);
        }
        renderer.AddReflectionProbe({-8, 4, -40}, {8, 6, 60}, 64);
        Camera3D camera;
        camera.position = {-8, 1.7f, 8};
        camera.target = {-8, 2.5f, -60};
        camera.aspect = float(width) / float(height);
        camera.farPlane = 400;
        base.shadowResolution = 1024;
        base.bloom = true;
        base.fxaa = true;
        {
            auto capture = base;
            renderer.CaptureReflectionProbe(0, scene, lighting, capture);
        }
        const auto run = [&](const std::string &name, RenderSettings s, const Lighting &l) {
            Result r;
            r.name = name;
            std::array<std::vector<double>, 7> passes;
            std::vector<double> gpu, cluster, occlusion;
            for (int f = 0; f < frames + 30; ++f) {
                const auto st = renderer.Render(camera, scene, l, s);
                renderer.Present(int(config.width), int(config.height));
                window.SwapBuffers(); // submits the frame so timer queries resolve
                window.PollEvents();
                if (f < 30 || !st.passTimesAvailable)
                    continue;
                for (std::size_t p = 0; p < 7; ++p)
                    passes[p].push_back(st.passMilliseconds[p]);
                gpu.push_back(st.gpuMilliseconds);
                cluster.push_back(st.clusterCpuMilliseconds);
                occlusion.push_back(st.occlusionCpuMilliseconds);
                r.draws = st.drawCalls;
                r.culled = st.occlusionCulled;
            }
            for (std::size_t p = 0; p < 7; ++p)
                r.pass[p] = Percentile(passes[p], .5);
            r.gpu = Percentile(gpu, .5);
            r.gpu95 = Percentile(gpu, .95);
            r.cluster = Percentile(cluster, .5);
            r.occlusion = Percentile(occlusion, .5);
            return r;
        };
        Lighting legacy = lighting;
        legacy.points.resize(8);
        legacy.spots.resize(4);
        auto s = base;
        s.clusteredLighting = false;
        s.reflectionProbes = false;
        std::vector<Result> results;
        {
            auto warm = base; // reach steady GPU clocks before measuring
            warm.ambientOcclusion = warm.screenSpaceReflections = warm.volumetricFog = true;
            for (int f = 0; f < 180; ++f) {
                renderer.Render(camera, scene, lighting, warm);
                renderer.Present(int(config.width), int(config.height));
                window.SwapBuffers();
                window.PollEvents();
            }
        }
        results.push_back(run("baseline-uniform-8+4", s, legacy));
        s.clusteredLighting = true;
        results.push_back(run("clustered-512+4", s, lighting));
        auto ao = s;
        ao.ambientOcclusion = true;
        results.push_back(run("+ambient-occlusion", ao, lighting));
        auto ssr = s;
        ssr.screenSpaceReflections = true;
        results.push_back(run("+screen-space-reflections", ssr, lighting));
        auto probes = s;
        probes.reflectionProbes = true;
        results.push_back(run("+reflection-probes", probes, lighting));
        auto fog = s;
        fog.volumetricFog = true;
        results.push_back(run("+volumetric-fog", fog, lighting));
        auto occ = s;
        occ.occlusionCulling = true;
        results.push_back(run("+occlusion-culling", occ, lighting));
        auto all = s;
        all.ambientOcclusion = all.screenSpaceReflections = all.reflectionProbes =
            all.volumetricFog = all.occlusionCulling = true;
        results.push_back(run("all-features", all, lighting));
        std::cout << "resolution=" << width << 'x' << height << " frames=" << frames << '\n';
        std::cout << std::fixed << std::setprecision(3);
        for (const auto &r : results) {
            std::cout << "config=" << r.name << " gpu_p50_ms=" << r.gpu << " gpu_p95_ms=" << r.gpu95
                      << " cluster_cpu_ms=" << r.cluster << " occlusion_cpu_ms=" << r.occlusion
                      << " draws=" << r.draws << " occlusion_culled=" << r.culled;
            for (std::size_t p = 0; p < 7; ++p)
                std::cout << ' ' << FrameStatistics::PassName(p) << '=' << r.pass[p];
            std::cout << '\n';
        }
        // Per-feature GPU cost from the passes each feature adds (timestamp
        // deltas are less noisy than whole-frame differences).
        const auto &clustered = results[1];
        const double lightingCost = clustered.pass[3] - results[0].pass[3];
        const double aoCost = results[2].pass[1] + results[2].pass[2],
                     ssrCost = results[3].pass[1] + results[3].pass[4],
                     probeCost = results[4].pass[3] - clustered.pass[3],
                     fogCost = results[5].pass[5];
        std::cout << "incremental_ms clustered_lighting(504 more lights)=" << lightingCost
                  << " ambient_occlusion=" << aoCost << " reflections=" << ssrCost
                  << " probes=" << probeCost << " fog=" << fogCost
                  << " cluster_cpu=" << clustered.cluster
                  << " occlusion_cpu=" << results[6].occlusion
                  << " occlusion_gpu_saving=" << clustered.gpu - results[6].gpu << '\n';
        int failed = 0;
        if (verify) {
            // ADR 0011 proposed budgets for 1280x720 on the reference workstation.
            const std::pair<const char *, std::pair<double, double>> budgets[] = {
                {"clustered_lighting_vs_uniform", {lightingCost, 2.0}},
                {"ambient_occlusion", {aoCost, 4.5}},
                {"reflections", {ssrCost, 3.0}},
                {"probes", {probeCost, 1.5}},
                {"fog", {fogCost, 5.0}},
                {"cluster_cpu", {clustered.cluster, 1.5}},
                {"occlusion_cpu", {results[6].occlusion, 2.5}}};
            for (const auto &[name, value] : budgets) {
                const bool ok = value.first <= value.second;
                failed += ok ? 0 : 1;
                std::cout << "budget " << name << ' ' << value.first << " <= " << value.second
                          << (ok ? " PASS" : " FAIL") << '\n';
            }
        }
        renderer.ClearReflectionProbes();
        return failed ? 1 : 0;
    } catch (const std::exception &e) {
        std::cerr << "RenderFeatureBench: " << e.what() << '\n';
        return 1;
    }
}
