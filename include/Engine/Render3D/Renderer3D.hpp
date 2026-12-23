#pragma once
#include "Camera3D.hpp"
#include "Engine/Math/DebugLine3D.hpp"
#include "Model.hpp"
#include <cstdint>
#include <memory>
namespace Engine::Render3D {
class Renderer3D;
class Mesh {
  public:
    explicit Mesh(const MeshData &data);
    ~Mesh();
    Mesh(Mesh &&) noexcept;
    Mesh &operator=(Mesh &&) noexcept;
    Mesh(const Mesh &) = delete;
    Mesh &operator=(const Mesh &) = delete;
    Bounds3D GetBounds() const;

  private:
    friend class Renderer3D;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
class Model;
struct Instance {
    const Model *model = nullptr;
    std::size_t mesh = 0;
    Mat4 transform;
    std::shared_ptr<const std::vector<Mat4>> skinMatrices{};
    Bounds3D animatedBounds{};
    // P24: local-space box inside this instance's opaque geometry used as an
    // occluder when RenderSettings::occlusionCulling is set (invalid = none).
    Bounds3D occluder{};
    // P25: receivers that should not cast (e.g. heightfield terrain at low sun).
    bool castShadows = true;
};
// GL resources require the owning context on construction, use and destruction.
class Model {
  public:
    explicit Model(const ModelData &data, float anisotropy = 4);
    ~Model();
    Model(Model &&) noexcept;
    Model &operator=(Model &&) noexcept;
    Model(const Model &) = delete;
    Model &operator=(const Model &) = delete;
    std::vector<Instance> Instances(Mat4 root = Mat4::Identity(),
                                    const Animation::Pose *pose = nullptr) const;
    std::size_t GetMeshCount() const;
    Bounds3D GetBounds(Mat4 root = Mat4::Identity()) const;

  private:
    friend class Renderer3D;
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
struct DirectionalLight {
    Vec3 direction{-1, -2, -1}, color{1, 1, 1};
    float intensity = 3;
};
struct PointLight {
    Vec3 position{}, color{1, 1, 1};
    float intensity = 10, range = 20;
};
struct SpotLight {
    Vec3 position{0, 3, 0}, direction{0, -1, 0}, color{1, 1, 1};
    float intensity = 20, range = 20, innerAngle = 0.35f, outerAngle = 0.6f;
    bool shadow = true;
};
// Clustered lighting accepts up to 1024 point and 256 spot lights (the first
// four shadowed spots get shadow maps); the legacy uniform path keeps 8/4.
struct Lighting {
    DirectionalLight sun;
    std::vector<PointLight> points;
    std::vector<SpotLight> spots;
    float ambientIntensity = 0.3f;
};
struct RenderSettings {
    bool shadows = true, bloom = true, fxaa = true, culling = true, instancing = true,
         skybox = true;
    float exposure = 1, bloomThreshold = 1, bloomStrength = 0.08f;
    Vec3 lift{}, gamma{1, 1, 1}, gain{1, 1, 1};
    float saturation = 1;
    float shadowBias = 0.0005f, shadowSlopeBias = 0.002f, cascadeLambda = 0.6f;
    int shadowResolution = 1024;
    // P24 (ADR 0011). Clustered forward lighting replaces the uniform light loop.
    bool clusteredLighting = true;
    // Screen-space ambient occlusion (depth/normal prepass), applied to ambient light.
    bool ambientOcclusion = false;
    float aoRadius = .6f, aoIntensity = 1.2f;
    // Screen-space reflections composited over the lit image (needs the prepass).
    bool screenSpaceReflections = false;
    float ssrIntensity = .8f, ssrMaxDistance = 40, ssrMaxRoughness = .55f;
    bool reflectionProbes = true; // use captured probes when present
    // Height fog ray-marched against the sun's shadow cascades.
    bool volumetricFog = false;
    float fogDensity = .015f, fogHeightFalloff = .12f, fogBaseHeight = 0, fogAnisotropy = .45f,
          fogSunScattering = 1, fogMaxDistance = 300;
    Vec3 fogColor{.55f, .62f, .72f};
    int fogSteps = 24;
    bool occlusionCulling = false;
    float wetness = 0, rain = 0, time = 0; // weather surface/overlay controls
};
struct FrameStatistics {
    std::uint64_t frameIndex = 0, gpuSampleFrameIndex = 0;
    std::uint64_t skinnedInstances = 0, debugDrawCalls = 0;
    std::uint64_t submitted = 0, visible = 0, culled = 0, drawCalls = 0, shadowDrawCalls = 0,
                  instances = 0, triangles = 0, postDrawCalls = 0;
    double cpuMilliseconds = 0, gpuMilliseconds = 0;
    bool gpuTimeAvailable = false;
    // P24.
    std::uint64_t lights = 0, clusterReferences = 0, maxLightsPerCluster = 0, clusterOverflow = 0,
                  occluders = 0, occlusionCulled = 0, probes = 0;
    double clusterCpuMilliseconds = 0, occlusionCpuMilliseconds = 0;
    // GPU time per pass (previous available frame): shadows, prepass, ambient
    // occlusion, opaque+transparent, reflections, fog, post.
    std::array<double, 7> passMilliseconds{};
    bool passTimesAvailable = false;
    static const char *PassName(std::size_t pass);
};
struct Cascade {
    Mat4 viewProjection;
    float farDistance = 0;
};
std::array<Cascade, 3> BuildCascades(const Camera3D &camera, Vec3 lightDirection, int resolution,
                                     float lambda);
// Main/render-thread only. Owns HDR/post/shadow targets and asynchronous timer ring.
// Render writes an internal LDR target; ReadPixels or Present consumes it.
class Renderer3D {
  public:
    Renderer3D(int width, int height);
    ~Renderer3D();
    Renderer3D(const Renderer3D &) = delete;
    Renderer3D &operator=(const Renderer3D &) = delete;
    void Resize(int width, int height);
    // Six contiguous cube faces (+X,-X,+Y,-Y,+Z,-Z), linear RGB float radiance.
    // Convolves diffuse irradiance, GGX roughness mips and split-sum BRDF LUT.
    void SetEnvironment(int faceSize, const std::vector<Vec3> &radiance);
    // P24 reflection probes (at most two): box-projected, prefiltered cube
    // captures of the scene. Capture renders sky + lit opaque/transparent
    // geometry without shadows or screen-space effects.
    std::size_t AddReflectionProbe(Vec3 center, Vec3 halfExtents, int faceSize = 64);
    void CaptureReflectionProbe(std::size_t probe, const std::vector<Instance> &instances,
                                const Lighting &lighting = {}, const RenderSettings &settings = {});
    void ClearReflectionProbes();
    std::size_t GetReflectionProbeCount() const;
    FrameStatistics Render(const Camera3D &camera, const std::vector<Instance> &instances,
                           const Lighting &lighting = {}, const RenderSettings &settings = {},
                           const std::vector<DebugLine3D> &debugLines = {});
    void Present(int framebufferWidth, int framebufferHeight);
    std::vector<unsigned char> ReadPixels() const; // RGBA, bottom-up
    int GetWidth() const;
    int GetHeight() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Render3D
