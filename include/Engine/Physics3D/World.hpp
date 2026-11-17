#pragma once
#include "Engine/Math/DebugLine3D.hpp"
#include "Engine/Math/Math3D.hpp"
#include "Engine/Scene/Entity.hpp"
#include <cstdint>
#include <memory>
#include <vector>
namespace Engine::Scene {
class Scene;
}
namespace Engine::Physics3D {
using BodyId = std::uint64_t;
using CharacterId = std::uint64_t;
using ConstraintId = std::uint64_t;
struct Pose {
    Vec3 position;
    Quaternion rotation;
};
enum class Motion { Static, Kinematic, Dynamic };
struct Shape {
    enum class Kind { Box, Sphere, Capsule, Cylinder, ConvexHull, TriangleMesh, HeightField };
    Kind kind = Kind::Box;
    Vec3 halfExtents{.5f, .5f, .5f};
    float radius = .5f, halfHeight = .5f;
    std::uint32_t heightSamples = 0;
    float heightSpacing = 1;
    std::vector<float> heights;
    std::vector<Vec3> vertices;
    std::vector<std::uint32_t> indices;
};
struct BodyDesc {
    Shape shape;
    Pose pose;
    Motion motion = Motion::Static;
    Vec3 velocity;
    std::uint8_t layer = 0;
    float mass = 1, friction = .7f, restitution = 0;
    bool continuous = false;
};
struct WorldConfig {
    float fixedDelta = 1.0f / 60;
    Vec3 gravity{0, -9.81f, 0};
    std::uint32_t maxBodies = 4096;
    int workerThreads = 2;
};
struct Hit {
    BodyId body = 0;
    float fraction = 1;
    Vec3 position, normal;
    bool character = false;
};
struct ConstraintDesc {
    enum class Kind { Fixed, Distance, Hinge };
    Kind kind = Kind::Fixed;
    BodyId first = 0, second = 0;
    Vec3 anchorFirst, anchorSecond, axis{0, 1, 0};
    float minDistance = 0, maxDistance = 1, minAngle = -3.14159265f, maxAngle = 3.14159265f;
};
struct CharacterSettings {
    float radius = .3f, halfHeight = .6f, maxSlopeRadians = .7853982f, stepHeight = .35f,
          stickDistance = .3f, jumpSpeed = 5;
    std::uint8_t layer = 0;
};
struct TransformBinding {
    BodyId body;
    Scene::Entity entity;
};
// One control thread; Step joins Jolt jobs before returning. IDs belong to this
// world and are never reused. All getters reject stale IDs. Metres, Y-up.
class World {
  public:
    explicit World(WorldConfig config = {});
    ~World();
    World(const World &) = delete;
    World &operator=(const World &) = delete;
    void SetLayerCollision(std::uint8_t a, std::uint8_t b, bool enabled); // before first body
    BodyId AddBody(const BodyDesc &desc);
    bool RemoveBody(BodyId id);
    Pose GetPose(BodyId id) const;
    Pose Interpolate(BodyId id, float alpha) const;
    Vec3 GetVelocity(BodyId id) const;
    void SetVelocity(BodyId id, Vec3 velocity);
    void MoveKinematic(BodyId id, Pose target);
    void Teleport(BodyId id, Pose target);
    void AddImpulse(BodyId id, Vec3 impulse);
    ConstraintId AddConstraint(const ConstraintDesc &desc);
    bool RemoveConstraint(ConstraintId id);
    CharacterId AddCharacter(Pose pose, CharacterSettings settings = {});
    bool RemoveCharacter(CharacterId id);
    void SetCharacterInput(CharacterId id, Vec3 horizontalVelocity, bool jump = false);
    Pose GetCharacterPose(CharacterId id, float alpha = 1) const;
    bool IsCharacterGrounded(CharacterId id) const;
    void Step();
    // Subtracts offset from every pose/contact; velocities and constraints persist.
    void Rebase(Vec3 offset);
    Hit RayCast(Vec3 origin, Vec3 displacement, std::uint32_t mask = ~0u, BodyId ignore = 0) const;
    Hit ShapeCast(const Shape &shape, Pose start, Vec3 displacement, std::uint32_t mask = ~0u,
                  BodyId ignore = 0) const;
    std::vector<BodyId> Overlap(const Shape &shape, Pose pose, std::uint32_t mask = ~0u,
                                BodyId ignore = 0) const;
    // Root Transform3D entities only; preserves authored scale, rejects stale links.
    void SyncTransforms(Scene::Scene &scene, const std::vector<TransformBinding> &bindings,
                        float alpha = 1) const;
    std::vector<DebugLine3D> DebugDraw() const;
    std::size_t GetBodyCount() const noexcept;
    std::size_t GetCharacterCount() const noexcept;
    std::size_t GetConstraintCount() const noexcept;
    void Shutdown() noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
    Impl &Data() const;
};
} // namespace Engine::Physics3D
