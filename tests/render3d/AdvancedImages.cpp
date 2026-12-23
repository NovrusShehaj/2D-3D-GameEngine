// P24 image tests on a real GL 3.3 context: clustered vs uniform lighting
// equivalence, 576 clustered lights, SSAO, SSR, box-projected reflection probes,
// volumetric fog with shadowed in-scattering, wet surfaces and rain, occlusion
// culling (identical image, objects culled), time of day, per-pass GPU timers and
// resource lifetime. `--write-references` refreshes the reviewed captures.
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "Engine/Render3D/Atmosphere.hpp"
#include "TestSupport.hpp"
#include <cstdlib>
#include <cstring>
using namespace Engine;
using namespace Engine::Render3D;
namespace {
constexpr int kSize = 128;
bool update = false;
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
ModelData Box(Vec3 half, float r, float g, float b, float metallic = 0, float roughness = .8f,
              Vec3 emissive = {}) {
    ModelData d;
    Material m;
    m.metallic = metallic;
    m.roughness = roughness;
    m.emissive = emissive;
    d.materials.push_back(m);
    d.meshes.push_back(BoxMesh(half, r, g, b));
    return d;
}
void Append(std::vector<Instance> &out, const Model &model, Mat4 transform,
            Bounds3D occluder = {}) {
    for (auto i : model.Instances(transform)) {
        i.occluder = occluder;
        out.push_back(i);
    }
}
std::vector<unsigned char> Frame(Renderer3D &r, const Camera3D &c, const std::vector<Instance> &i,
                                 const Lighting &l, const RenderSettings &s,
                                 FrameStatistics *stats = nullptr) {
    const auto st = r.Render(c, i, l, s);
    if (stats)
        *stats = st;
    return r.ReadPixels();
}
double Mean(const std::vector<unsigned char> &img, int channel, int x0 = 0, int y0 = 0,
            int x1 = kSize, int y1 = kSize) {
    double sum = 0;
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            sum += img[static_cast<std::size_t>((y * kSize + x) * 4 + channel)];
            ++n;
        }
    return sum / n;
}
double Luma(const std::vector<unsigned char> &img, int x0 = 0, int y0 = 0, int x1 = kSize,
            int y1 = kSize) {
    return .2126 * Mean(img, 0, x0, y0, x1, y1) + .7152 * Mean(img, 1, x0, y0, x1, y1) +
           .0722 * Mean(img, 2, x0, y0, x1, y1);
}
std::vector<unsigned char> Reference(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    int w = 0, h = 0, max = 0;
    in >> magic >> w >> h >> max;
    in.get();
    if (magic != "P6" || w != kSize || h != kSize || max != 255)
        throw std::runtime_error("invalid/missing reference: " + path);
    std::vector<unsigned char> rgb(static_cast<std::size_t>(w * h * 3));
    in.read(reinterpret_cast<char *>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    std::vector<unsigned char> rgba(static_cast<std::size_t>(w * h * 4), 255);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c)
                rgba[static_cast<std::size_t>(((h - 1 - y) * w + x) * 4 + c)] =
                    rgb[static_cast<std::size_t>((y * w + x) * 3 + c)];
    return rgba;
}
void Compare(const std::vector<unsigned char> &image, const std::string &name) {
    const auto path = "tests/render3d/references/" + name + ".ppm";
    if (update)
        SavePPM(path, kSize, kSize, image);
    const auto ref = Reference(path);
    const auto diff = Difference(image, ref);
    std::size_t bad = 0;
    for (std::size_t i = 0; i < image.size(); i += 4)
        for (std::size_t c = 0; c < 3; ++c)
            if (std::abs(static_cast<int>(image[i + c]) - ref[i + c]) > 12) {
                ++bad;
                break;
            }
    std::cout << name << " reference mean error=" << diff << " bad pixels=" << bad << '\n';
    CHECK3D(diff < 2.0 && bad < static_cast<std::size_t>(kSize * kSize) / 50);
}
Camera3D Look(Vec3 eye, Vec3 target, float far = 120) {
    Camera3D c;
    c.position = eye;
    c.target = target;
    c.farPlane = far;
    return c;
}
RenderSettings Plain() {
    RenderSettings s;
    s.bloom = false;
    s.fxaa = false;
    s.shadowResolution = 512;
    return s;
}
void Run() {
    Renderer3D renderer(kSize, kSize);
    const Model floor(Box({30, .5f, 30}, .7f, .7f, .7f)), cube(Box({1, 1, 1}, .9f, .5f, .3f));
    std::vector<Instance> scene;
    Append(scene, floor, TRS({0, -.5f, 0}));
    Append(scene, cube, TRS({0, 1, 0}));
    // 1. Clustered lighting matches the uniform loop it replaces.
    Lighting few;
    few.sun.intensity = .5f;
    for (int i = 0; i < 8; ++i)
        few.points.push_back({{float(i % 4) * 3 - 4.5f, .8f, float(i / 4) * 4 - 2},
                              {float(i % 3 == 0), float(i % 3 == 1), float(i % 3 == 2)},
                              8,
                              6});
    SpotLight spot;
    spot.position = {2, 5, 2};
    spot.direction = {-.3f, -1, -.3f};
    few.spots = {spot};
    spot.position = {-3, 4, 1};
    spot.shadow = false;
    few.spots.push_back(spot);
    auto settings = Plain();
    const auto camera = Look({6, 6, 9}, {0, 0, 0});
    FrameStatistics stats;
    const auto clustered = Frame(renderer, camera, scene, few, settings, &stats);
    settings.clusteredLighting = false;
    const auto uniform = Frame(renderer, camera, scene, few, settings);
    std::cout << "clustered vs uniform mean error=" << Difference(clustered, uniform)
              << " references=" << stats.clusterReferences << '\n';
    CHECK3D(Difference(clustered, uniform) < .3 && stats.lights == 10 &&
            stats.clusterReferences > 0);
    // 2. 576 clustered lights.
    Lighting many;
    many.sun.intensity = .05f;
    many.ambientIntensity = .05f;
    for (int z = 0; z < 24; ++z)
        for (int x = 0; x < 24; ++x)
            many.points.push_back({{float(x) * 2.5f - 28.75f, .6f, float(z) * 2.5f - 28.75f},
                                   {.3f + .7f * float(x % 2), .3f + .7f * float(z % 2), .6f},
                                   5,
                                   2.2f});
    settings = Plain();
    settings.shadows = false;
    const auto top = Look({0, 22, 14}, {0, 0, -2});
    const auto lit = Frame(renderer, top, scene, many, settings, &stats);
    Lighting dark = many;
    dark.points.clear();
    const auto unlit = Frame(renderer, top, scene, dark, settings);
    std::cout << "576 lights: references=" << stats.clusterReferences
              << " max/cluster=" << stats.maxLightsPerCluster
              << " overflow=" << stats.clusterOverflow << " cpu_ms=" << stats.clusterCpuMilliseconds
              << " luma " << Luma(unlit) << " -> " << Luma(lit) << '\n';
    CHECK3D(stats.lights == 576 && stats.clusterOverflow == 0 && stats.maxLightsPerCluster <= 64);
    CHECK3D(Luma(lit) > Luma(unlit) + 20);
    Compare(lit, "many-lights");
    settings.clusteredLighting = false;
    bool threw = false;
    try {
        renderer.Render(top, scene, many, settings);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK3D(threw); // the uniform path keeps its 8-light limit
    // 3. SSAO darkens the crease, leaves open floor alone.
    const Model tall(Box({1, 2, 1}, .8f, .8f, .8f)), grey(Box({30, .5f, 30}, .45f, .45f, .45f));
    std::vector<Instance> crease;
    Append(crease, grey, TRS({0, -.5f, 0}));
    Append(crease, tall, TRS({0, 2, 0}));
    Lighting soft;
    soft.sun.intensity = .15f;
    soft.ambientIntensity = .55f;
    settings = Plain();
    settings.shadows = false;
    const auto oblique = Look({3, 2, 3.5f}, {0, .4f, 0});
    const auto noAo = Frame(renderer, oblique, crease, soft, settings);
    settings.ambientOcclusion = true;
    const auto ao = Frame(renderer, oblique, crease, soft, settings);
    std::cout << "ssao luma " << Luma(noAo) << " -> " << Luma(ao) << " far floor "
              << Luma(noAo, 0, 0, 16, 16) << " -> " << Luma(ao, 0, 0, 16, 16) << '\n';
    double darkest = 0;
    for (std::size_t i = 0; i < ao.size(); i += 4)
        darkest = std::max(darkest, double(noAo[i + 1]) - double(ao[i + 1]));
    std::cout << "ssao strongest darkening=" << darkest << '\n';
    CHECK3D(Luma(ao) < Luma(noAo) - .3 && darkest > 15); // localized crease darkening
    CHECK3D(std::abs(Luma(ao, 0, 0, 16, 16) - Luma(noAo, 0, 0, 16, 16)) < 3);
    Compare(ao, "ssao");
    // 4. SSR: an emissive red block reflected in a polished metal floor.
    const Model mirror(Box({30, .5f, 30}, .8f, .8f, .8f, 1, .05f)),
        red(Box({1.5f, 1, .5f}, .1f, .02f, .02f, 0, .9f, {4, .1f, .1f}));
    std::vector<Instance> reflective;
    Append(reflective, mirror, TRS({0, -.5f, 0}));
    Append(reflective, red, TRS({0, 1.5f, -4}));
    Lighting dim;
    dim.sun.intensity = .3f;
    settings = Plain();
    settings.shadows = false;
    const auto low = Look({0, 1.4f, 5}, {0, .2f, -3});
    const auto noSsr = Frame(renderer, low, reflective, dim, settings);
    settings.screenSpaceReflections = true;
    const auto ssr = Frame(renderer, low, reflective, dim, settings);
    const double redGain = Mean(ssr, 0, 32, 0, 96, 60) - Mean(noSsr, 0, 32, 0, 96, 60),
                 greenGain = Mean(ssr, 1, 32, 0, 96, 60) - Mean(noSsr, 1, 32, 0, 96, 60);
    std::cout << "ssr floor gain red=" << redGain << " green=" << greenGain << '\n';
    CHECK3D(redGain > 8 && redGain > greenGain * 3);
    Compare(ssr, "ssr");
    // 5. Reflection probe: a polished cube inside a red room reflects the walls.
    const Model wall(Box({6, 3, .2f}, .9f, .1f, .08f)), side(Box({.2f, 3, 6}, .9f, .1f, .08f)),
        chrome(Box({1, 1, 1}, .95f, .95f, .95f, 1, .1f));
    std::vector<Instance> room;
    Append(room, floor, TRS({0, -.5f, 0}));
    Append(room, wall, TRS({0, 3, -6}));
    Append(room, wall, TRS({0, 3, 6}));
    Append(room, side, TRS({-6, 3, 0}));
    Append(room, side, TRS({6, 3, 0}));
    Append(room, chrome, TRS({0, 1.2f, 0}));
    Lighting indoor;
    indoor.sun.intensity = 0;
    indoor.points.push_back({{0, 5, 0}, {1, 1, 1}, 60, 14});
    indoor.ambientIntensity = .6f;
    settings = Plain();
    settings.shadows = false;
    const auto inside = Look({3.5f, 2.6f, 4}, {0, 1.2f, 0});
    const auto noProbe = Frame(renderer, inside, room, indoor, settings);
    std::vector<Instance> walls(room.begin(), room.end() - 1);
    const auto probe = renderer.AddReflectionProbe({0, 1.5f, 0}, {6, 3.2f, 6}, 32);
    renderer.CaptureReflectionProbe(probe, walls, indoor, settings);
    const auto withProbe = Frame(renderer, inside, room, indoor, settings, &stats);
    const double before = Mean(noProbe, 0, 48, 40, 80, 80) / (Mean(noProbe, 2, 48, 40, 80, 80) + 1),
                 after =
                     Mean(withProbe, 0, 48, 40, 80, 80) / (Mean(withProbe, 2, 48, 40, 80, 80) + 1);
    std::cout << "probe cube red/blue " << before << " -> " << after << " probes=" << stats.probes
              << '\n';
    CHECK3D(stats.probes == 1 && after > before * 1.3);
    Compare(withProbe, "reflection-probe");
    renderer.AddReflectionProbe({20, 1, 0}, {1, 1, 1}, 8);
    threw = false;
    try {
        renderer.AddReflectionProbe({0, 0, 0}, {1, 1, 1});
    } catch (const std::length_error &) {
        threw = true;
    }
    CHECK3D(threw && renderer.GetReflectionProbeCount() == 2);
    renderer.ClearReflectionProbes();
    CHECK3D(renderer.GetReflectionProbeCount() == 0);
    // 6. Volumetric fog: distance haze and shadowed in-scattering.
    std::vector<Instance> street;
    Append(street, floor, TRS({0, -.5f, 0}));
    for (int i = 0; i < 6; ++i)
        Append(street, tall, TRS({float(i % 2) * 6 - 3, 2, -float(i) * 6 - 2}));
    Lighting sunny;
    sunny.sun.direction = {-.6f, -.5f, -.4f};
    settings = Plain();
    const auto road = Look({0, 2, 8}, {0, 1.5f, -20});
    const auto clear = Frame(renderer, road, street, sunny, settings);
    settings.volumetricFog = true;
    settings.fogDensity = .03f;
    sunny.ambientIntensity = .15f;
    const auto foggy = Frame(renderer, road, street, sunny, settings);
    settings.shadows = false;
    const auto unshadowed = Frame(renderer, road, street, sunny, settings);
    const auto distanceTo = [](const std::vector<unsigned char> &img, int x, int y, double r,
                               double g, double b) {
        const auto i = static_cast<std::size_t>((y * kSize + x) * 4);
        return std::abs(img[i] - r) + std::abs(img[i + 1] - g) + std::abs(img[i + 2] - b);
    };
    const auto f = static_cast<std::size_t>((70 * kSize + 64) * 4);
    const double fr = foggy[f], fg = foggy[f + 1], fb = foggy[f + 2];
    std::cout << "fog: horizon pixel distance to fog colour "
              << distanceTo(clear, 64, 70, fr, fg, fb) << " near floor change "
              << std::abs(Luma(foggy, 54, 0, 74, 8) - Luma(clear, 54, 0, 74, 8))
              << " shadowed vs unshadowed " << Difference(foggy, unshadowed) << '\n';
    CHECK3D(Difference(foggy, clear) > 5);
    // Haze grows with distance: compare near and far rows of an empty floor.
    std::vector<Instance> open;
    Append(open, floor, TRS({0, -.5f, 0}));
    auto haze = settings;
    haze.shadows = true;
    const auto openFog = Frame(renderer, road, open, sunny, haze);
    haze.volumetricFog = false;
    const auto openClear = Frame(renderer, road, open, sunny, haze);
    const double nearChange = std::abs(Luma(openFog, 0, 0, 128, 8) - Luma(openClear, 0, 0, 128, 8)),
                 farChange =
                     std::abs(Luma(openFog, 0, 50, 128, 60) - Luma(openClear, 0, 50, 128, 60));
    std::cout << "fog change near=" << nearChange << " far=" << farChange << '\n';
    CHECK3D(farChange > nearChange * 2 && farChange > 5);
    CHECK3D(Difference(foggy, unshadowed) > .2);
    Compare(foggy, "fog");
    // 7. Wet surfaces and rain overlay.
    settings = Plain();
    settings.shadows = false;
    const auto dry = Frame(renderer, oblique, crease, soft, settings);
    settings.wetness = 1;
    const auto wet = Frame(renderer, oblique, crease, soft, settings);
    settings.rain = 1;
    settings.time = 3.5f;
    const auto rain = Frame(renderer, oblique, crease, soft, settings);
    const auto rainAgain = Frame(renderer, oblique, crease, soft, settings);
    std::cout << "wet floor luma " << Luma(dry, 0, 0, 32, 32) << " -> " << Luma(wet, 0, 0, 32, 32)
              << " rain diff " << Difference(rain, wet) << '\n';
    CHECK3D(Luma(wet, 0, 0, 32, 32) < Luma(dry, 0, 0, 32, 32) - 3);
    CHECK3D(Difference(rain, wet) > .05 && Difference(rain, rainAgain) == 0);
    // 8. Occlusion culling removes hidden objects without changing the image.
    const Model screen(Box({8, 4, .5f}, .5f, .6f, .7f));
    std::vector<Instance> occluded;
    Append(occluded, floor, TRS({0, -.5f, 0}));
    Append(occluded, screen, TRS({0, 4, -4}), {{-8, -4, -.5f}, {8, 4, .5f}});
    for (int i = 0; i < 30; ++i)
        Append(occluded, cube, TRS({float(i % 6) * 2 - 5, 1, -10 - float(i / 6) * 3}));
    settings = Plain();
    const auto front = Look({0, 2, 6}, {0, 2, -10});
    const auto all = Frame(renderer, front, occluded, sunny, settings, &stats);
    const auto drawnAll = stats.visible;
    settings.occlusionCulling = true;
    const auto culled = Frame(renderer, front, occluded, sunny, settings, &stats);
    std::cout << "occlusion culled=" << stats.occlusionCulled << " occluders=" << stats.occluders
              << " visible " << drawnAll << " -> " << stats.visible
              << " image diff=" << Difference(all, culled)
              << " cpu_ms=" << stats.occlusionCpuMilliseconds << '\n';
    CHECK3D(stats.occlusionCulled >= 30 && stats.occluders == 1 && Difference(all, culled) < .01);
    // 9. Time of day drives sun, ambient and sky.
    settings = Plain();
    const auto view = Look({6, 3, 9}, {0, 2, 0});
    Lighting tod;
    const auto render = [&](float hours) {
        const auto sky = EvaluateSky(hours);
        renderer.SetEnvironment(16, SkyRadiance(sky, 16));
        auto s = settings;
        ApplyAtmosphere(sky, {}, 0, tod, s);
        s.exposure = 1;
        return Frame(renderer, view, scene, tod, s);
    };
    const auto noon = render(12), dusk = render(19.4f), night = render(1);
    std::cout << "time of day luma noon=" << Luma(noon) << " dusk=" << Luma(dusk)
              << " night=" << Luma(night) << " dusk sky r/b="
              << Mean(dusk, 0, 0, 100, 128, 128) / (Mean(dusk, 2, 0, 100, 128, 128) + 1) << '\n';
    CHECK3D(Luma(noon) > Luma(night) * 3 && Luma(dusk) < Luma(noon));
    CHECK3D(Mean(dusk, 0, 0, 100, 128, 128) / (Mean(dusk, 2, 0, 100, 128, 128) + 1) >
            Mean(noon, 0, 0, 100, 128, 128) / (Mean(noon, 2, 0, 100, 128, 128) + 1));
    // 10. Per-pass GPU timers with every feature enabled.
    settings = Plain();
    settings.ambientOcclusion = settings.screenSpaceReflections = settings.volumetricFog =
        settings.occlusionCulling = true;
    for (int i = 0; i < 8; ++i)
        renderer.Render(view, occluded, many, settings);
    stats = renderer.Render(view, occluded, many, settings);
    double sum = 0;
    for (std::size_t i = 0; i < stats.passMilliseconds.size(); ++i) {
        CHECK3D(stats.passMilliseconds[i] >= 0);
        sum += stats.passMilliseconds[i];
        std::cout << FrameStatistics::PassName(i) << '=' << stats.passMilliseconds[i] << "ms ";
    }
    std::cout << "total=" << stats.gpuMilliseconds << "ms\n";
    CHECK3D(stats.passTimesAvailable && std::abs(sum - stats.gpuMilliseconds) < .05 + .02 * sum);
}
} // namespace
int main(int argc, char **argv) {
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return 77;
    update = argc == 2 && std::strcmp(argv[1], "--write-references") == 0;
    try {
        Window window;
        WindowConfig config;
        config.title = "P24 advanced rendering images";
        config.width = kSize;
        config.height = kSize;
        config.vsync = false;
        if (!window.Create(config))
            return 1;
        const auto before = Render::RenderDevice::GetLiveResourceCount();
        Run();
        std::cout << "GPU resources before=" << before
                  << " after=" << Render::RenderDevice::GetLiveResourceCount() << '\n';
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == before);
    } catch (const std::exception &e) {
        std::cerr << "advanced render exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "advanced render image failures=" << failures << '\n';
    return failures ? 1 : 0;
}
