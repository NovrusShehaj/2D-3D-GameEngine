#pragma once
#include "Engine/Animation/SkeletalAnimation.hpp"
#include "Engine/Math/Math3D.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/RenderTypes.hpp"
#include <string>
#include <vector>
namespace Engine::Assets {
class AssetManager;
}
namespace Engine::Render3D {
struct Vertex {
    Vec3 position;
    Vec3 normal{0, 1, 0};
    Vec2 uv, uv1;
    float color[4] = {1, 1, 1, 1};
    std::array<std::uint16_t, 4> joints{};
    std::array<float, 4> weights{};
};
struct Image {
    int width = 0, height = 0;
    std::vector<unsigned char> rgba;
};
struct TextureView {
    int image = -1, texCoord = 0;
    Vec2 offset{}, scale{1, 1};
    float rotation = 0;
    int wrapS = 10497, wrapT = 10497, minFilter = 9987, magFilter = 9729;
};
enum class AlphaMode { Opaque, Mask, Blend };
struct Material {
    Render::Color baseColor{1, 1, 1, 1};
    Vec3 emissive{};
    float metallic = 1, roughness = 1, normalScale = 1, occlusionStrength = 1, alphaCutoff = 0.5f;
    bool doubleSided = false, unlit = false;
    AlphaMode alphaMode = AlphaMode::Opaque;
    // base colour, metallic/roughness, normal, occlusion, emissive (sRGB: 0,4).
    std::array<TextureView, 5> textures;
};
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::size_t material = 0;
    Bounds3D bounds;
};
struct ModelNode {
    std::string name;
    Mat4 local;
    int parent = -1, skin = -1;
    std::vector<std::size_t> meshes;
};
struct ModelData {
    std::vector<MeshData> meshes;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<ModelNode> nodes;
    std::vector<std::size_t> roots;
    Animation::Rig rig;
    std::vector<Animation::Clip> clips;
    Mat4 WorldTransform(std::size_t node) const;
};
// CPU-only importer; every external URI is resolved under AssetManager's root.
// Transactional output; returns a diagnostic on invalid/unsupported content.
class GltfLoader {
  public:
    static bool Load(Assets::AssetManager &assets, const std::string &relative, ModelData &output,
                     std::string &error);
};
} // namespace Engine::Render3D
