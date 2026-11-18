// P24 CPU checks: conservative light clustering against brute force, occlusion
// culling never hiding visible geometry (ray-tested property), and the
// time-of-day/weather model.
#include "Engine/Render3D/Atmosphere.hpp"
#include "Engine/Render3D/LightClusters.hpp"
#include "Engine/Render3D/OcclusionCulling.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
using namespace Engine;
using namespace Engine::Render3D;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
struct Random {
    std::uint32_t s = 1;
    float Next() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(s >> 8) / 16777216.0f;
    }
    float Range(float a, float b) { return a + (b - a) * Next(); }
};
void Clusters() {
    Camera3D camera;
    camera.position = {3, 6, 20};
    camera.target = {-2, 0, -10};
    camera.aspect = 16.0f / 9;
    camera.nearPlane = .1f;
    camera.farPlane = 120;
    Lighting lighting;
    Random r;
    for (int i = 0; i < 700; ++i)
        lighting.points.push_back({{r.Range(-40, 40), r.Range(0, 8), r.Range(-60, 20)},
                                   {r.Next(), r.Next(), r.Next()},
                                   10,
                                   r.Range(1, 9)});
    for (int i = 0; i < 80; ++i) {
        SpotLight s;
        s.position = {r.Range(-30, 30), r.Range(2, 8), r.Range(-50, 15)};
        s.direction = {r.Range(-1, 1), -1, r.Range(-1, 1)};
        s.range = r.Range(4, 14);
        s.shadow = i < 6;
        lighting.spots.push_back(s);
    }
    ClusterConfig config;
    config.maxLightsPerCluster = 255;
    const auto start = std::chrono::steady_clock::now();
    const auto c = BuildLightClusters(camera, lighting, config);
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::size_t checked = 0, missing = 0;
    for (int i = 0; i < 40000; ++i) {
        const Vec3 p{r.Range(-45, 45), r.Range(-1, 10), r.Range(-70, 22)};
        const int cluster = c.ClusterOf(camera, p);
        if (cluster < 0)
            continue;
        ++checked;
        const auto begin = c.indices.begin() + c.offsets[static_cast<std::size_t>(cluster)];
        const auto end = begin + c.counts[static_cast<std::size_t>(cluster)];
        for (std::uint32_t l = 0; l < c.lights.size(); ++l)
            if (Length(c.lights[l].position - p) < c.lights[l].range &&
                std::find(begin, end, l) == end)
                ++missing;
    }
    std::size_t brute = c.lights.size() * c.ClusterCount();
    std::cout << "clusters lights=" << c.lights.size() << " references=" << c.references
              << " (brute force " << brute << ") max/cluster=" << c.maxPerCluster
              << " checked points=" << checked << " missing=" << missing << " cpu_ms=" << ms
              << '\n';
    CHECK(checked > 5000 && missing == 0 && c.overflow == 0);
    CHECK(c.references < brute / 20);
    int layers = 0;
    for (const auto &l : c.lights)
        layers += l.shadowLayer >= 0 ? 1 : 0;
    CHECK(layers == 4);
    // Overflow is counted, never silently ignored.
    ClusterConfig small;
    small.maxLightsPerCluster = 2;
    const auto o = BuildLightClusters(camera, lighting, small);
    CHECK(o.overflow > 0 && o.maxPerCluster == 2);
    // AUD-03: invalid cameras are rejected before any projection/int conversion.
    const auto rejects = [&](Camera3D bad) {
        try {
            BuildLightClusters(bad, lighting);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    const float inf = std::numeric_limits<float>::infinity(), nan = std::nanf("");
    for (auto mutate : std::vector<std::function<void(Camera3D &)>>{
             [&](Camera3D &x) { x.verticalFov = inf; }, [&](Camera3D &x) { x.verticalFov = nan; },
             [&](Camera3D &x) { x.verticalFov = 3.2f; }, [&](Camera3D &x) { x.verticalFov = 0; },
             [&](Camera3D &x) { x.aspect = inf; }, [&](Camera3D &x) { x.aspect = 0; },
             [&](Camera3D &x) { x.nearPlane = 0; }, [&](Camera3D &x) { x.farPlane = inf; },
             [&](Camera3D &x) { x.farPlane = x.nearPlane; },
             [&](Camera3D &x) { x.position.x = nan; }, [&](Camera3D &x) { x.target = x.position; },
             [&](Camera3D &x) { x.up = {0, 0, 0}; },
             [&](Camera3D &x) { x.up = Normalize(x.target - x.position); }}) {
        auto bad = camera;
        mutate(bad);
        CHECK(rejects(bad));
    }
    bool clusterThrew = false;
    try {
        (void)c.ClusterOf(camera, {nan, 0, 0});
    } catch (const std::invalid_argument &) {
        clusterThrew = true;
    }
    CHECK(clusterThrew);
    // Huge but finite lights clamp in float before conversion (no UB).
    Lighting extreme;
    extreme.points.push_back({{1e30f, 1e30f, -1e30f}, {1, 1, 1}, 1, 1e30f});
    extreme.points.push_back({{0, 2, 10}, {1, 1, 1}, 1, 3e38f});
    const auto e = BuildLightClusters(camera, extreme);
    CHECK(e.references > 0);
    Lighting tooMany;
    tooMany.points.resize(1025);
    bool threw = false;
    try {
        BuildLightClusters(camera, tooMany);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
struct Vec4Clip {
    float x, y, z, w;
};
Vec4Clip Clip(const Mat4 &m, Vec3 p) {
    return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
            m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
            m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14],
            m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15]};
}
bool RayHitsBox(Vec3 origin, Vec3 target, const Bounds3D &b) {
    const Vec3 d = target - origin;
    float t0 = 0, t1 = .999f; // stop short of the sample point itself
    const float o[3] = {origin.x, origin.y, origin.z}, dd[3] = {d.x, d.y, d.z},
                lo[3] = {b.min.x, b.min.y, b.min.z}, hi[3] = {b.max.x, b.max.y, b.max.z};
    for (int a = 0; a < 3; ++a) {
        if (std::abs(dd[a]) < 1e-9f) {
            if (o[a] < lo[a] || o[a] > hi[a])
                return false;
            continue;
        }
        float n = (lo[a] - o[a]) / dd[a], f = (hi[a] - o[a]) / dd[a];
        if (n > f)
            std::swap(n, f);
        t0 = std::max(t0, n);
        t1 = std::min(t1, f);
        if (t0 > t1)
            return false;
    }
    return true;
}
void Occlusion() {
    Camera3D camera;
    camera.position = {0, 2, 0};
    camera.target = {0, 2, -1};
    camera.aspect = 2;
    camera.farPlane = 200;
    const auto vp = camera.ViewProjection();
    OcclusionBuffer buffer(256, 128);
    buffer.Begin(vp);
    const Bounds3D wall{{-3, 0, -10.5f}, {3, 4, -9.5f}};
    buffer.AddOccluder(wall, Mat4::Identity());
    CHECK(!buffer.IsVisible({{-1, .5f, -21}, {1, 2, -19}})); // hidden behind the wall
    CHECK(buffer.IsVisible({{8, 0, -21}, {10, 2, -19}}));    // beside it
    CHECK(buffer.IsVisible({{-1, 0, -6}, {1, 2, -4}}));      // in front
    CHECK(buffer.IsVisible({{2, .5f, -21}, {8, 2, -19}}));   // straddles the wall's edge
    CHECK(buffer.IsVisible({{-1, 3, -21}, {1, 10, -19}}));   // pokes above it
    CHECK(buffer.IsVisible({{-1, 0, 4}, {1, 2, 6}}));        // behind the camera
    CHECK(buffer.GetStatistics().occluders == 1 && buffer.GetStatistics().culled == 1);
    buffer.Begin(vp);
    buffer.AddOccluder({{-1, 0, -1}, {1, 4, 1}}, TRS({0, 0, 0})); // contains the camera
    CHECK(buffer.GetStatistics().skippedOccluders == 1);
    CHECK(buffer.IsVisible({{-1, 0, -21}, {1, 2, -19}}) && buffer.DepthAt(128, 64) == 1);
    // Property: anything culled is hidden from the camera at every sample point.
    Random r;
    r.s = 99;
    std::size_t culled = 0, tests = 0, violations = 0;
    for (int scene = 0; scene < 40; ++scene) {
        std::vector<std::pair<Bounds3D, Mat4>> occluders;
        std::vector<Bounds3D> worldBoxes;
        buffer.Begin(vp);
        for (int i = 0; i < 6; ++i) {
            const Vec3 c{r.Range(-15, 15), r.Range(0, 3), r.Range(-40, -8)};
            const Vec3 h{r.Range(1, 6), r.Range(1, 5), r.Range(.3f, 3)};
            occluders.push_back({{c - h, c + h}, Mat4::Identity()});
            worldBoxes.push_back({c - h, c + h});
            buffer.AddOccluder(occluders.back().first, occluders.back().second);
        }
        for (int i = 0; i < 60; ++i) {
            const Vec3 c{r.Range(-30, 30), r.Range(0, 6), r.Range(-80, -5)};
            const Vec3 h{r.Range(.2f, 2), r.Range(.2f, 2), r.Range(.2f, 2)};
            const Bounds3D box{c - h, c + h};
            ++tests;
            if (buffer.IsVisible(box))
                continue;
            ++culled;
            for (int s = 0; s < 64; ++s) {
                const Vec3 p{r.Range(box.min.x, box.max.x), r.Range(box.min.y, box.max.y),
                             r.Range(box.min.z, box.max.z)};
                const Vec3 corner{s & 1 ? box.max.x : box.min.x, s & 2 ? box.max.y : box.min.y,
                                  s & 4 ? box.max.z : box.min.z};
                for (auto q : {p, corner}) {
                    const Vec4Clip clip = Clip(vp, q);
                    if (clip.w <= .1f || std::abs(clip.x) > clip.w || std::abs(clip.y) > clip.w)
                        continue; // outside the view: not visible regardless of occluders
                    bool hidden = false;
                    for (const auto &w : worldBoxes)
                        hidden = hidden || RayHitsBox(camera.position, q, w);
                    violations += hidden ? 0 : 1;
                }
            }
        }
    }
    std::cout << "occlusion property tests=" << tests << " culled=" << culled
              << " visible-sample violations=" << violations << '\n';
    CHECK(culled > 100 && violations == 0);
    // Boxes grazing the near plane project to enormous screen coordinates:
    // conversions clamp first (exercised under UBSan float-cast checks).
    buffer.Begin(vp);
    buffer.AddOccluder({{-1e6f, 0, -0.11f}, {1e6f, 4, -.105f}}, Mat4::Identity());
    CHECK(buffer.IsVisible({{-1e6f, 0, -0.2f}, {1e6f, 1, -.15f}}));
}
void Atmosphere() {
    const auto noon = EvaluateSky(12), night = EvaluateSky(0), morning = EvaluateSky(7),
               evening = EvaluateSky(17);
    const float degrees = 180 / 3.14159265f;
    std::cout << "sky noon elevation=" << noon.sunElevation * degrees
              << " midnight=" << night.sunElevation * degrees << '\n';
    CHECK(std::abs(noon.sunElevation * degrees - (90 - 45 + 23.44f)) < 1);
    CHECK(night.sunElevation < 0 && night.daylight < .01f && noon.daylight > .99f);
    CHECK(-noon.sunDirection.z > -.01f || noon.sunDirection.z < 0); // sun due south (+Z)
    CHECK(-morning.light.direction.x > .3f && -evening.light.direction.x < -.3f); // east, west
    CHECK(noon.light.intensity > 2.5f && night.light.intensity < .25f && night.light.intensity > 0);
    CHECK(noon.ambientIntensity > night.ambientIntensity * 4);
    // Sunrise near 04:20 solar time on 21 June at 45 N.
    float sunrise = 0;
    for (float h = 2; h < 8; h += .01f)
        if (EvaluateSky(h).sunElevation > 0) {
            sunrise = h;
            break;
        }
    std::cout << "sunrise=" << sunrise << " h\n";
    CHECK(sunrise > 4 && sunrise < 4.8f);
    const auto warm = EvaluateSky(sunrise + .3f);
    CHECK(warm.light.color.x > warm.light.color.z * 1.5f); // low sun is warm
    const auto sky = SkyRadiance(noon, 16);
    CHECK(sky.size() == 6 * 16 * 16);
    float brightest = 0, zenith = 0;
    for (auto c : sky) {
        CHECK(IsFinite(c) && c.x >= 0 && c.y >= 0 && c.z >= 0);
        brightest = std::max(brightest, c.x + c.y + c.z);
    }
    const auto top = sky[2 * 256 + 8 * 16 + 8];
    zenith = top.x + top.y + top.z;
    CHECK(brightest > 3 * zenith && top.z > top.x); // sun disk, blue zenith
    Weather storm{1, 1, .6f, .8f};
    const auto overcast = EvaluateSky(12, storm);
    CHECK(overcast.light.intensity < noon.light.intensity * .3f);
    WeatherSystem weather;
    weather.SetTarget(storm, 10);
    for (int i = 0; i < 300; ++i)
        weather.Update(1.0f / 60);
    CHECK(std::abs(weather.Get().rain - .5f) < 1e-3f && weather.IsTransitioning());
    for (int i = 0; i < 60 * 30; ++i)
        weather.Update(1.0f / 60);
    const float wet = weather.GetWetness();
    CHECK(weather.Get().rain == 1 && !weather.IsTransitioning() && wet > .9f);
    weather.SetTarget({}, 0);
    for (int i = 0; i < 60 * 10; ++i)
        weather.Update(1.0f / 60);
    CHECK(weather.GetWetness() < wet && weather.GetWetness() > 0);
    Lighting lighting;
    RenderSettings settings;
    ApplyAtmosphere(overcast, storm, .7f, lighting, settings);
    CHECK(settings.rain == 1 && settings.wetness == .7f && settings.fogDensity > .02f);
    CHECK(lighting.sun.intensity == overcast.light.intensity);
    bool threw = false;
    try {
        EvaluateSky(12, {2, 0, 0, 0});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
} // namespace
int main() {
    try {
        Clusters();
        Occlusion();
        Atmosphere();
    } catch (const std::exception &e) {
        std::cerr << "advanced render exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "advanced render unit failures=" << failures << '\n';
    return failures ? 1 : 0;
}
