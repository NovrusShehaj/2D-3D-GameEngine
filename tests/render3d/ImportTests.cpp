#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Scene/SceneSerializer.hpp"
#include "TestSupport.hpp"
#include <chrono>
#include <filesystem>
#include <limits>
using namespace Engine;
using namespace Engine::Render3D;
void MathAndScene() {
    Camera3D camera;
    Frustum f(camera.ViewProjection());
    CHECK3D(f.Intersects({{-1, -1, -1}, {1, 1, 1}}));
    CHECK3D(!f.Intersects({{100, 100, 100}, {101, 101, 101}}));
    CHECK3D(!f.Intersects({{-1, -1, 4}, {1, 1, 5}}));
    CHECK3D(f.IntersectsSphere({}, 1));
    CHECK3D(!f.IntersectsSphere({100, 0, 0}, 1));
    CHECK3D(!f.IntersectsSphere({}, -1));
    auto transform = TRS({1, 2, 3}, {0, 0.38268343f, 0, 0.9238795f}, {2, 3, 4});
    auto point = TransformPoint(Inverse(transform), TransformPoint(transform, {3, 4, 5}));
    CHECK3D(Near3D(point.x, 3));
    CHECK3D(Near3D(point.y, 4));
    CHECK3D(Near3D(point.z, 5));
    auto bounds = Bounds3D{{-1, -1, -1}, {1, 1, 1}}.Transformed(transform);
    CHECK3D(bounds.IsValid());
    const auto cascades = BuildCascades(camera, {-1, -2, -1}, 1024, 0.6f);
    float previous = camera.nearPlane;
    for (auto &cascade : cascades) {
        CHECK3D(cascade.farDistance > previous);
        for (auto p : camera.SliceCorners(previous, cascade.farDistance)) {
            auto clip = TransformPoint(cascade.viewProjection, p);
            CHECK3D(std::abs(clip.x) < 1.01f && std::abs(clip.y) < 1.01f &&
                    std::abs(clip.z) < 1.01f);
        }
        previous = cascade.farDistance;
    }
    Scene::Scene scene;
    auto parent = scene.CreateEntity(), child = scene.CreateEntity();
    scene.Add(parent, Scene::Transform3D{{1, 0, 0}, {}, {2, 2, 2}});
    scene.Add(child, Scene::Transform3D{{0, 1, 0}, {}, {1, 1, 1}});
    CHECK3D(scene.SetParent(child, parent));
    CHECK3D(!scene.SetParent(parent, child));
    auto world = TransformPoint(scene.GetWorldTransform(child), {});
    CHECK3D(world.x == 1 && world.y == 2);
    std::string json, error;
    CHECK3D(Scene::SceneSerializer::Save(scene, json, error));
    CHECK3D(json.find("\"version\": 2") != std::string::npos);
    Scene::Scene loaded;
    CHECK3D(Scene::SceneSerializer::Load(json, loaded, error));
    std::string copy;
    CHECK3D(Scene::SceneSerializer::Save(loaded, copy, error));
    CHECK3D(json == copy);
    CHECK3D(scene.DestroyEntity(parent));
    CHECK3D(!scene.Get<Scene::Hierarchy>(child)->parent.IsValid());
    CHECK3D(Near3D(TransformPoint(scene.GetWorldTransform(child), {}).y, 1));
    CHECK3D(!Scene::SceneSerializer::Load(
        R"({"format":"GameEngine.Scene","version":2,"entities":[{"parent":1},{"parent":0}]})",
        loaded, error));
    CHECK3D(error.find("hierarchy") != std::string::npos);
    CHECK3D(loaded.GetEntityCount() == 2);
}
void Imports() {
    Assets::AssetManager assets(nullptr, "tests/assets/gltf");
    ModelData model;
    std::string error;
    CHECK3D(GltfLoader::Load(assets, "BoxVertexColors/BoxVertexColors.glb", model, error));
    if (!error.empty())
        std::cerr << error << '\n';
    CHECK3D(model.meshes.size() == 1);
    CHECK3D(model.meshes[0].vertices.size() == 24);
    CHECK3D(model.meshes[0].indices.size() == 36);
    CHECK3D(model.nodes.size() == 1);
    CHECK3D(GltfLoader::Load(assets, "MetalRoughSpheres/MetalRoughSpheres.gltf", model, error));
    if (!error.empty())
        std::cerr << error << '\n';
    CHECK3D(model.images.size() == 2);
    CHECK3D(!model.materials.empty());
    CHECK3D(GltfLoader::Load(assets, "triangle.gltf", model, error));
    CHECK3D(model.meshes[0].vertices.size() == 3);
    CHECK3D(model.nodes.size() == 2);
    CHECK3D(Near3D(TransformPoint(model.WorldTransform(1), {}).x, 2));
    CHECK3D(GltfLoader::Load(assets, "sparse.gltf", model, error));
    CHECK3D(Near3D(model.meshes[0].vertices[1].position.x, 1));
    CHECK3D(GltfLoader::Load(assets, "sparse-indices.gltf", model, error));
    CHECK3D(model.meshes[0].indices == std::vector<std::uint32_t>({0, 1, 2}));
    for (const char *name : {"textured.gltf", "textured.glb"}) {
        CHECK3D(GltfLoader::Load(assets, name, model, error));
        if (!error.empty())
            std::cerr << error << '\n';
        CHECK3D(model.images.size() == 1);
        CHECK3D(model.images[0].rgba[0] == 255 && model.images[0].rgba[1] == 0 &&
                model.images[0].rgba[2] == 0);
        CHECK3D(model.materials[0].textures[0].image == 0);
    }
    const auto count = model.meshes.size();
    CHECK3D(!GltfLoader::Load(assets, "../escape.gltf", model, error));
    CHECK3D(model.meshes.size() == count);
    CHECK3D(!error.empty());
    for (auto entry : std::filesystem::directory_iterator("tests/assets/gltf/malformed")) {
        const bool ok =
            GltfLoader::Load(assets, "malformed/" + entry.path().filename().string(), model, error);
        CHECK3D(!ok);
        CHECK3D(!error.empty());
    }
    for (const char *name :
         {"malformed/sparse-index-range.gltf", "malformed/sparse-index-order.gltf"}) {
        CHECK3D(!GltfLoader::Load(assets, name, model, error));
        CHECK3D(error.find("sparse") != std::string::npos);
    }
    // Deterministic GLB parser mutation corpus; valid mutations may import, but
    // every result must be contained and no sanitizer may report a finding.
    const auto root = std::filesystem::temp_directory_path() / "engine-gltf-corpus";
    std::filesystem::create_directories(root);
    Assets::AssetManager corpus(nullptr, root);
    std::ifstream in("tests/assets/gltf/BoxVertexColors/BoxVertexColors.glb", std::ios::binary);
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), {});
    for (std::size_t n = 0; n < bytes.size(); n += 31) {
        std::ofstream out(root / "cut.glb", std::ios::binary);
        out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(n));
        out.close();
        CHECK3D(!GltfLoader::Load(corpus, "cut.glb", model, error));
    }
    for (std::size_t n = 0; n < bytes.size(); n += 13) {
        auto mutated = bytes;
        mutated[n] ^= 0xff;
        std::ofstream out(root / "mutated.glb", std::ios::binary);
        out.write(reinterpret_cast<const char *>(mutated.data()),
                  static_cast<std::streamsize>(mutated.size()));
        out.close();
        (void)GltfLoader::Load(corpus, "mutated.glb", model, error);
    }
    std::filesystem::remove_all(root);
}
void NonAsciiModelPath() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto root = std::filesystem::temp_directory_path() /
                      std::filesystem::u8path(u8"engine-glTF-\u00e9\u00f1-\u4e16\u754c") /
                      std::to_string(stamp);
    std::filesystem::create_directories(root);
    const auto modelDirectory = std::filesystem::u8path(u8"mod\u00e8le-\u00e9");
    std::filesystem::copy("tests/assets/gltf/MetalRoughSpheres", root / modelDirectory,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::overwrite_existing);
    Assets::AssetManager assets(nullptr, root);
    const std::string relative = (modelDirectory / "MetalRoughSpheres.gltf").generic_u8string();
    ModelData model;
    std::string error;
    CHECK3D(GltfLoader::Load(assets, relative, model, error));
    if (!error.empty())
        std::cerr << error << '\n';
    CHECK3D(model.images.size() == 2);
    CHECK3D(!model.materials.empty());
    std::filesystem::remove_all(root);
}
int main() {
    try {
        MathAndScene();
        Imports();
        NonAsciiModelPath();
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "3D import/math failures=" << failures << '\n';
    return failures ? 1 : 0;
}
