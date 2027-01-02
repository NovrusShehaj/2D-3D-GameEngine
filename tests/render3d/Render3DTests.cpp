#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/RenderDevice.hpp"
#include "TestSupport.hpp"
#include <cstdlib>
#include <filesystem>
#include <glad/gl.h>
#include <numeric>
using namespace Engine;
using namespace Engine::Render3D;
namespace {
std::vector<unsigned char> Reference(const std::string &path, int width, int height) {
    std::ifstream in(path, std::ios::binary);
    std::string magic;
    int w = 0, h = 0, max = 0;
    in >> magic >> w >> h >> max;
    in.get();
    if (magic != "P6" || w != width || h != height || max != 255)
        throw std::runtime_error("invalid/missing reference: " + path);
    std::vector<unsigned char> rgb(static_cast<std::size_t>(w * h * 3));
    in.read(reinterpret_cast<char *>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    if (!in)
        throw std::runtime_error("truncated reference");
    std::vector<unsigned char> rgba(static_cast<std::size_t>(w * h * 4), 255);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 3; ++c)
                rgba[static_cast<std::size_t>(((h - 1 - y) * w + x) * 4 + c)] =
                    rgb[static_cast<std::size_t>((y * w + x) * 3 + c)];
    return rgba;
}
void Compare(const std::vector<unsigned char> &image, const std::string &name, int size,
             bool update) {
    const auto path = "tests/render3d/references/" + name + ".ppm";
    if (update)
        SavePPM(path, size, size, image);
    const auto ref = Reference(path, size, size);
    const auto diff = Difference(image, ref);
    std::cout << name << " mean absolute RGBA error=" << diff << '\n';
    CHECK3D(diff < 2.0);
    std::size_t bad = 0;
    for (std::size_t i = 0; i < image.size(); i += 4)
        if (std::abs(static_cast<int>(image[i]) - ref[i]) > 12 ||
            std::abs(static_cast<int>(image[i + 1]) - ref[i + 1]) > 12 ||
            std::abs(static_cast<int>(image[i + 2]) - ref[i + 2]) > 12)
            ++bad;
    CHECK3D(bad < static_cast<std::size_t>(size * size) / 50);
}
ModelData Load(Assets::AssetManager &assets, const std::string &path) {
    ModelData data;
    std::string error;
    if (!GltfLoader::Load(assets, path, data, error))
        throw std::runtime_error(path + ": " + error);
    return data;
}
// Exercise the actual import -> GPU upload -> draw -> unload boundary repeatedly.
// The renderer stays alive across scene changes; no Instances outlive their Model.
void MeshLifetimeQualification() {
    Assets::AssetManager assets(nullptr, "tests/assets/gltf");
    Renderer3D renderer(48, 48);
    RenderSettings settings;
    settings.shadows = settings.skybox = settings.bloom = settings.fxaa = false;
    Lighting lights;
    lights.sun.direction = {0, 0, -1};
    lights.ambientIntensity = 0;
    Camera3D camera;
    const auto gpuBaseline = Render::RenderDevice::GetLiveResourceCount();
    std::uint64_t peak = gpuBaseline;
    for (int iteration = 0; iteration < 100; ++iteration) {
        const int width = iteration < 50 ? 48 : 64;
        renderer.Resize(width, 48);
        camera.aspect = static_cast<float>(width) / 48.0f;
        {
            auto triangle = Load(assets, "triangle.gltf");
            CHECK3D(triangle.meshes.size() == 1 && triangle.meshes[0].indices.size() == 3);
            for (auto &material : triangle.materials) {
                material.metallic = 0;
                material.roughness = 1;
            }
            Model model(triangle);
            camera.position = {2, 0, 3};
            camera.target = {2, 0, 0};
            const auto stats = renderer.Render(camera, model.Instances(), lights, settings);
            CHECK3D(stats.visible == 1 && stats.drawCalls == 1 && stats.triangles == 1);
            const auto pixels = renderer.ReadPixels();
            const auto center = static_cast<std::size_t>((24 * width + width / 2) * 4);
            CHECK3D(pixels.size() == static_cast<std::size_t>(width * 48 * 4));
            CHECK3D(pixels.at(center) > 30);
            if (iteration == 0 || iteration == 50) {
                auto dark = lights;
                dark.sun.intensity = 0;
                renderer.Render(camera, model.Instances(), dark, settings);
                CHECK3D(Difference(pixels, renderer.ReadPixels()) > 1);
            }
            peak = std::max(peak, Render::RenderDevice::GetLiveResourceCount());
        }
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == gpuBaseline);
        {
            const auto cube = Load(assets, "textured-unit-cube.gltf");
            CHECK3D(cube.meshes.size() == 1 && cube.meshes[0].indices.size() == 36);
            CHECK3D(cube.images.size() == 1 && cube.materials[0].textures[0].image == 0);
            CHECK3D(!cube.materials[0].unlit);
            Model model(cube);
            camera.position = {0, 0, 2};
            camera.target = {};
            const auto stats = renderer.Render(camera, model.Instances(), lights, settings);
            CHECK3D(stats.visible == 1 && stats.drawCalls == 1 && stats.triangles == 12);
            const auto pixels = renderer.ReadPixels();
            CHECK3D(pixels.size() == static_cast<std::size_t>(width * 48 * 4));
            // Distinct chromatic regions demonstrate that the actual imported texture was sampled.
            std::size_t red = 0, green = 0, blue = 0;
            for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
                if (int(pixels[i]) > int(pixels[i + 1]) + 20 &&
                    int(pixels[i]) > int(pixels[i + 2]) + 20)
                    ++red;
                if (int(pixels[i + 1]) > int(pixels[i]) + 20 &&
                    int(pixels[i + 1]) > int(pixels[i + 2]) + 20)
                    ++green;
                if (int(pixels[i + 2]) > int(pixels[i]) + 20 &&
                    int(pixels[i + 2]) > int(pixels[i + 1]) + 20)
                    ++blue;
            }
            CHECK3D(red > 10 && green > 10 && blue > 10);
            peak = std::max(peak, Render::RenderDevice::GetLiveResourceCount());
        }
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == gpuBaseline);
    }
    ModelData missing;
    std::string error;
    CHECK3D(!GltfLoader::Load(assets, "does-not-exist.gltf", missing, error));
    CHECK3D(!error.empty() && missing.meshes.empty());
    CHECK3D(Render::RenderDevice::GetLiveResourceCount() == gpuBaseline);
    CHECK3D(peak > gpuBaseline);
    std::cout << "mesh lifetime cycles=100, GPU resources baseline=" << gpuBaseline
              << " peak=" << peak << " final=" << Render::RenderDevice::GetLiveResourceCount()
              << '\n';
}
void Run(bool update) {
    Assets::AssetManager assets(nullptr, "tests/assets/gltf");
    auto cube = Load(assets, "BoxVertexColors/BoxVertexColors.glb");
    Renderer3D renderer(128, 128);
    Camera3D camera;
    camera.position = {2, 1.5f, 3};
    camera.target = {0.5f, 0.5f, 0.5f};
    Lighting lights;
    lights.ambientIntensity = 0;
    RenderSettings settings;
    settings.shadows = false;
    settings.skybox = false;
    settings.bloom = false;
    settings.fxaa = false;
    for (int variant = 0; variant < 3; ++variant) {
        auto data = cube;
        data.materials[0].metallic = variant == 0 ? 1.0f : (variant == 1 ? 0.0f : 0.5f);
        data.materials[0].roughness = variant == 0 ? 1.0f : (variant == 1 ? 0.25f : 0.7f);
        Model model(data);
        auto stats = renderer.Render(camera, model.Instances(), lights, settings);
        CHECK3D(stats.visible == 1 && stats.drawCalls == 1 && stats.triangles == 12);
        const auto image = renderer.ReadPixels();
        const std::string name =
            variant == 0 ? "cube-metal" : (variant == 1 ? "cube-dielectric" : "cube-mixed");
        Compare(image, name, 128, false);
        SavePPM("build/" + name + "-actual.ppm", 128, 128, image);
    }
    auto spheres = Load(assets, "MetalRoughSpheres/MetalRoughSpheres.gltf");
    Model grid(spheres);
    auto gridItems = grid.Instances();
    const auto bounds = grid.GetBounds();
    const Vec3 center = (bounds.min + bounds.max) / 2;
    const float radius = Length(bounds.max - bounds.min) / 2;
    camera.target = center;
    camera.position = center + Vec3{0, 0, radius * 2.6f};
    camera.farPlane = std::max(100.0f, radius * 5);
    lights.ambientIntensity = .3f;
    settings.skybox = true;
    renderer.Render(camera, gridItems, lights, settings);
    Compare(renderer.ReadPixels(), "metal-rough-spheres", 128, update);
    // Frustum culling and actual GL instancing of one shared primitive.
    Model model(cube);
    camera = Camera3D{};
    camera.position = {0.5f, 0.5f, 5};
    camera.target = {0.5f, 0.5f, 0.5f};
    auto items = model.Instances();
    const auto origin = items[0];
    items.push_back(origin);
    items.back().transform = TRS({1.2f, 0, 0});
    items.push_back(origin);
    items.back().transform = TRS({1000, 0, 0});
    auto stats = renderer.Render(camera, items, lights, settings);
    std::cout << "culling submitted=" << stats.submitted << " visible=" << stats.visible
              << " culled=" << stats.culled << " draw_calls=" << stats.drawCalls
              << " instances=" << stats.instances << "\n";
    CHECK3D(stats.submitted == 3 && stats.visible == 2 && stats.culled == 1);
    CHECK3D(stats.drawCalls == 1 && stats.instances == 2);
    settings.instancing = false;
    stats = renderer.Render(camera, items, lights, settings);
    CHECK3D(stats.drawCalls == 2);
    settings.instancing = true;
    settings.culling = false;
    stats = renderer.Render(camera, items, lights, settings);
    CHECK3D(stats.drawCalls == 1 && stats.instances == 3);
    settings.culling = true;
    // Depth visibility independent of submission order, including negative scale.
    auto order = items;
    order.pop_back();
    order[0].transform = TRS({0, 0, 0});
    order[1].transform = TRS({0, 0, -2});
    renderer.Render(camera, order, lights, settings);
    auto depthA = renderer.ReadPixels();
    std::reverse(order.begin(), order.end());
    renderer.Render(camera, order, lights, settings);
    CHECK3D(Difference(depthA, renderer.ReadPixels()) < .01);
    order[0].transform = TRS({1, 0, 0}, {}, {-1, 1, 1});
    renderer.Render(camera, order, lights, settings);
    CHECK3D(!renderer.ReadPixels().empty());
    // Texture origin and sRGB decode: a linear 0.216 sRGB texel, then ACES.
    ModelData textured;
    textured.meshes = decltype(textured.meshes){Quad3D()};
    Material mat;
    mat.unlit = true;
    mat.textures[0].image = 0;
    mat.textures[0].magFilter = 9728;
    mat.textures[0].minFilter = 9728;
    textured.materials = decltype(textured.materials){mat};
    textured.images = decltype(textured.images){
        {2, 2, {128, 0, 0, 255, 0, 128, 0, 255, 0, 0, 128, 255, 128, 128, 128, 255}}};
    Model textureModel(textured);
    camera = Camera3D{};
    lights = Lighting{};
    settings.skybox = false;
    renderer.Render(camera, textureModel.Instances(), lights, settings);
    const auto textureImage = renderer.ReadPixels();
    auto pixel = [&](int x, int y, int channel) {
        return textureImage[static_cast<std::size_t>((y * 128 + x) * 4 + channel)];
    };
    std::cout << "texture samples " << int(pixel(40, 88, 0)) << "," << int(pixel(88, 88, 1)) << ","
              << int(pixel(40, 40, 2)) << "\n";
    SavePPM("build/texture-actual.ppm", 128, 128, textureImage);
    CHECK3D(pixel(40, 88, 0) > 140 && pixel(40, 88, 0) < 160);
    CHECK3D(pixel(88, 88, 1) > 140 && pixel(88, 88, 0) < 3);
    CHECK3D(pixel(40, 40, 2) > 140 && pixel(40, 40, 0) < 3);
    // Ground plane and cube: directional CSM, then spot-only shadow coverage.
    auto white = cube;
    for (auto &v : white.meshes[0].vertices)
        for (float &c : v.color)
            c = 1;
    white.materials[0].metallic = 0;
    white.materials[0].roughness = .7f;
    Model box(white);
    ModelData floorData;
    auto floorMesh = Quad3D();
    for (auto &v : floorMesh.vertices) {
        v.position = {v.position.x * 4, -0.02f, -v.position.y * 4};
        v.normal = {0, 1, 0};
    }
    floorData.meshes = decltype(floorData.meshes){floorMesh};
    floorData.materials = decltype(floorData.materials){white.materials[0]};
    floorData.materials[0].doubleSided = true;
    Model floor(floorData);
    auto scene = box.Instances();
    auto ground = floor.Instances();
    scene.insert(scene.end(), ground.begin(), ground.end());
    camera.position = {2, 2.5f, 3};
    camera.target = {.5f, .3f, .5f};
    camera.farPlane = 30;
    lights.sun.direction = {-1, -2, 1};
    lights.ambientIntensity = .1f;
    settings.skybox = true;
    settings.shadowResolution = 512;
    renderer.Render(camera, scene, lights, settings);
    auto without = renderer.ReadPixels();
    settings.shadows = true;
    stats = renderer.Render(camera, scene, lights, settings);
    auto shadowed = renderer.ReadPixels();
    CHECK3D(stats.shadowDrawCalls > 0);
    std::cout << "directional delta=" << Difference(without, shadowed) << "\n";
    CHECK3D(Difference(without, shadowed) > .5);
    // Outside the projected caster/shadow footprint, the ground must remain lit.
    Bounds3D shadowVolume{{-.5f, 0, 0}, {1, 1, 1.5f}};
    float minX = 128, minY = 128, maxX = 0, maxY = 0;
    for (auto corner : shadowVolume.Corners()) {
        auto clip = TransformPoint(camera.ViewProjection(), corner);
        const float x = (clip.x * .5f + .5f) * 128, y = (clip.y * .5f + .5f) * 128;
        minX = std::min(minX, x);
        minY = std::min(minY, y);
        maxX = std::max(maxX, x);
        maxY = std::max(maxY, y);
    }
    std::size_t acnePixels = 0;
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
            if (float(x) >= minX - 3 && float(x) <= maxX + 3 && float(y) >= minY - 3 &&
                float(y) <= maxY + 3)
                continue;
            const auto i = static_cast<std::size_t>((y * 128 + x) * 4);
            int dark = 0;
            for (std::size_t c = 0; c < 3; ++c)
                dark += int(without[i + c]) - int(shadowed[i + c]);
            if (dark > 36)
                ++acnePixels;
        }
    std::cout << "out-of-footprint acne pixels=" << acnePixels << "\n";
    CHECK3D(acnePixels <= 10);
    Compare(shadowed, "directional-shadow", 128, update);
    lights.sun.intensity = 0;
    lights.spots.push_back({{2, 4, 2}, {-2, -4, -2}, {1, .85f, .65f}, 60, 15, .35f, .75f, true});
    renderer.Render(camera, scene, lights, settings);
    auto spot = renderer.ReadPixels();
    settings.shadows = false;
    renderer.Render(camera, scene, lights, settings);
    std::cout << "spot delta=" << Difference(spot, renderer.ReadPixels()) << "\n";
    const auto unshadowedSpot = renderer.ReadPixels();
    std::size_t darkened = 0;
    for (std::size_t i = 0; i < spot.size(); i += 4) {
        int delta = 0;
        for (std::size_t c = 0; c < 3; ++c)
            delta += int(unshadowedSpot[i + c]) - int(spot[i + c]);
        if (delta > 30)
            ++darkened;
    }
    std::cout << "spot shadow pixels=" << darkened << "\n";
    CHECK3D(darkened >= 20);
    Compare(spot, "spot-shadow", 128, update);
    // Point lights, bloom, grading and FXAA each change output, not just flags.
    lights.points.push_back({{0, 2, 2}, {1, 0.3f, .1f}, 80, 20});
    renderer.Render(camera, scene, lights, settings);
    auto point = renderer.ReadPixels();
    std::cout << "point delta=" << Difference(point, without) << "\n";
    CHECK3D(Difference(point, without) > 1);
    settings.bloom = true;
    settings.bloomThreshold = .2f;
    settings.bloomStrength = .3f;
    renderer.Render(camera, scene, lights, settings);
    auto bloom = renderer.ReadPixels();
    CHECK3D(Difference(point, bloom) > .1);
    settings.fxaa = true;
    renderer.Render(camera, scene, lights, settings);
    auto fxaa = renderer.ReadPixels();
    CHECK3D(Difference(bloom, fxaa) > .01);
    settings.saturation = 0;
    renderer.Render(camera, scene, lights, settings);
    auto graded = renderer.ReadPixels();
    CHECK3D(Difference(fxaa, graded) > .1);
    Compare(graded, "post-chain", 128, update);
    // Environment images feed both the sky and the diffuse/specular IBL.
    settings.skybox = false;
    settings.bloom = false;
    settings.fxaa = false;
    settings.saturation = 1;
    lights.sun.intensity = 0;
    lights.points.clear();
    lights.spots.clear();
    lights.ambientIntensity = 1;
    renderer.SetEnvironment(1, std::vector<Vec3>(6, {0, 0, 0}));
    renderer.Render(camera, scene, lights, settings);
    auto black = renderer.ReadPixels();
    renderer.SetEnvironment(1, std::vector<Vec3>(6, {1, .2f, .1f}));
    renderer.Render(camera, scene, lights, settings);
    CHECK3D(Difference(black, renderer.ReadPixels()) > 1);
    // Alpha mask rejection and back-to-front transparent ordering.
    ModelData alpha;
    alpha.meshes = decltype(alpha.meshes){Quad3D()};
    Material red;
    red.unlit = true;
    red.baseColor = {1, 0, 0, .5f};
    red.alphaMode = AlphaMode::Mask;
    red.alphaCutoff = .6f;
    alpha.materials = decltype(alpha.materials){red};
    Model masked(alpha);
    camera = Camera3D{};
    settings.skybox = false;
    lights.ambientIntensity = 0;
    renderer.Render(camera, masked.Instances(), lights, settings);
    auto maskPixels = renderer.ReadPixels();
    CHECK3D(maskPixels[(64 * 128 + 64) * 4] == 0);
    alpha.materials[0].alphaMode = AlphaMode::Blend;
    Model redModel(alpha);
    alpha.materials[0].baseColor = {0, 0, 1, .5f};
    Model blueModel(alpha);
    auto blendItems = redModel.Instances(TRS({0, 0, .2f}));
    auto blueItems = blueModel.Instances();
    blendItems.insert(blendItems.end(), blueItems.begin(), blueItems.end());
    renderer.Render(camera, blendItems, lights, settings);
    auto blendA = renderer.ReadPixels();
    std::reverse(blendItems.begin(), blendItems.end());
    renderer.Render(camera, blendItems, lights, settings);
    CHECK3D(Difference(blendA, renderer.ReadPixels()) < .01);
    CHECK3D(blendA[(64 * 128 + 64) * 4] > blendA[(64 * 128 + 64) * 4 + 2]);
    // A 3D pass must preserve state cached by the existing 2D renderer.
    glViewport(3, 4, 91, 92);
    glDepthMask(GL_FALSE);
    glClearDepth(.25);
    glEnable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, 1, 1);
    glActiveTexture(GL_TEXTURE3);
    renderer.Render(camera, scene, lights, settings);
    GLint viewport[4]{}, active = 0;
    GLboolean mask = GL_TRUE;
    GLdouble clearDepth = 0;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    glGetDoublev(GL_DEPTH_CLEAR_VALUE, &clearDepth);
    CHECK3D(viewport[0] == 3 && viewport[1] == 4 && viewport[2] == 91 && viewport[3] == 92);
    CHECK3D(active == GL_TEXTURE3 && mask == GL_FALSE &&
            Near3D(static_cast<float>(clearDepth), .25f));
    CHECK3D(glIsEnabled(GL_BLEND) && glIsEnabled(GL_SCISSOR_TEST));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glClearDepth(1);
    // P25: untextured resource construction restores the caller's buffer
    // bindings and active unit without synchronizing queries, and GL errors
    // raised after an upload are still reported (by the next Render).
    {
        GLuint userVao = 0, userBuffer = 0;
        glGenVertexArrays(1, &userVao);
        glGenBuffers(1, &userBuffer);
        glBindVertexArray(userVao);
        glBindBuffer(GL_ARRAY_BUFFER, userBuffer);
        glActiveTexture(GL_TEXTURE2);
        { Model streamed(floorData); }
        GLint vaoAfter = 0, bufferAfter = 0, activeAfter = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vaoAfter);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &bufferAfter);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeAfter);
        CHECK3D(GLuint(vaoAfter) == userVao && GLuint(bufferAfter) == userBuffer &&
                activeAfter == GL_TEXTURE2);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glActiveTexture(GL_TEXTURE0);
        glDeleteBuffers(1, &userBuffer);
        glDeleteVertexArrays(1, &userVao);
        Model pending(floorData);
        glEnable(0x7fff); // GL_INVALID_ENUM after an unchecked upload
        bool reported = false;
        try {
            renderer.Render(camera, scene, lights, settings);
        } catch (const std::runtime_error &error) {
            reported = std::string(error.what()).find("upload") != std::string::npos;
        }
        CHECK3D(reported);
    }
    bool measured = false;
    for (int i = 0; i < 12; ++i) {
        stats = renderer.Render(camera, scene, lights, settings);
        renderer.ReadPixels();
        measured = measured || stats.gpuTimeAvailable;
    }
    CHECK3D(measured);
    CHECK3D(stats.gpuMilliseconds >= 0 && std::isfinite(stats.cpuMilliseconds));
    renderer.Resize(64, 32);
    CHECK3D(renderer.GetWidth() == 64 && renderer.GetHeight() == 32);
    renderer.Render(camera, scene, lights, settings);
    CHECK3D(renderer.ReadPixels().size() == 64u * 32u * 4u);
    bool failed = false;
    try {
        Renderer3D invalid(0, 32);
    } catch (const std::invalid_argument &) {
        failed = true;
    }
    CHECK3D(failed);
}
} // namespace
int main(int argc, char **argv) {
    if (!std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        return 77;
    const bool update = argc == 2 && std::string(argv[1]) == "--write-references";
    try {
        Window window;
        WindowConfig config;
        config.title = "3D image regressions";
        config.width = 128;
        config.height = 128;
        config.vsync = false;
        if (!window.Create(config))
            return 1;
        const auto before = Render::RenderDevice::GetLiveResourceCount();
        MeshLifetimeQualification();
        Run(update);
        std::cout << "GPU resources before=" << before
                  << " after=" << Render::RenderDevice::GetLiveResourceCount() << "\n";
        CHECK3D(Render::RenderDevice::GetLiveResourceCount() == before);
    } catch (const std::exception &e) {
        std::cerr << "3D exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "3D image failures=" << failures << '\n';
    return failures ? 1 : 0;
}
