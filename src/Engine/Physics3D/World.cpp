#include <Jolt/Jolt.h> // Must precede every other Jolt header.

#include "Engine/Physics3D/World.hpp"
#include "Engine/Scene/Scene.hpp"
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLockMulti.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Constraints/DistanceConstraint.h>
#include <Jolt/Physics/Constraints/FixedConstraint.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Vehicle/VehicleCollisionTester.h>
#include <Jolt/Physics/Vehicle/VehicleConstraint.h>
#include <Jolt/Physics/Vehicle/WheeledVehicleController.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Renderer/DebugRendererSimple.h>
#include <algorithm>
#include <map>
#include <mutex>
#include <stdexcept>
namespace Engine::Physics3D {
namespace {
JPH::Vec3 J(Vec3 v) {
    if (!IsFinite(v))
        throw std::invalid_argument("nonfinite vector");
    return {v.x, v.y, v.z};
}
Vec3 E(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }
JPH::Quat J(Quaternion q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!std::isfinite(l) || l < 1e-8f)
        throw std::invalid_argument("invalid rotation");
    return JPH::Quat(q.x / l, q.y / l, q.z / l, q.w / l);
}
Quaternion E(JPH::QuatArg q) { return {q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }
Pose Blend(Pose a, Pose b, float t) {
    if (!std::isfinite(t) || t < 0 || t > 1)
        throw std::invalid_argument("interpolation alpha");
    return {a.position * (1 - t) + b.position * t, E(J(a.rotation).SLERP(J(b.rotation), t))};
}
struct Runtime {
    Runtime() {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory;
        JPH::RegisterTypes();
    }
    ~Runtime() {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
};
std::shared_ptr<Runtime> Acquire() {
    static std::mutex mutex;
    static std::weak_ptr<Runtime> weak;
    std::lock_guard<std::mutex> guard(mutex);
    auto runtime = weak.lock();
    if (!runtime) {
        runtime = std::make_shared<Runtime>();
        weak = runtime;
    }
    return runtime;
}
JPH::RefConst<JPH::Shape> MakeShape(const Shape &s) {
    if (static_cast<unsigned>(s.kind) > 6)
        throw std::invalid_argument("invalid shape kind");
    if (!IsFinite(s.halfExtents) || !std::isfinite(s.radius) || !std::isfinite(s.halfHeight))
        throw std::invalid_argument("invalid shape");
    JPH::ShapeSettings::ShapeResult result;
    switch (s.kind) {
    case Shape::Kind::Box:
        if (s.halfExtents.x <= 0 || s.halfExtents.y <= 0 || s.halfExtents.z <= 0)
            throw std::invalid_argument("invalid box");
        result =
            JPH::BoxShapeSettings(
                J(s.halfExtents),
                std::min(.05f, std::min({s.halfExtents.x, s.halfExtents.y, s.halfExtents.z}) * .5f))
                .Create();
        break;
    case Shape::Kind::Sphere:
        if (s.radius <= 0)
            throw std::invalid_argument("invalid sphere");
        result = JPH::SphereShapeSettings(s.radius).Create();
        break;
    case Shape::Kind::Capsule:
        if (s.radius <= 0 || s.halfHeight <= 0)
            throw std::invalid_argument("invalid capsule");
        result = JPH::CapsuleShapeSettings(s.halfHeight, s.radius).Create();
        break;
    case Shape::Kind::Cylinder:
        if (s.radius <= 0 || s.halfHeight <= 0)
            throw std::invalid_argument("invalid cylinder");
        result = JPH::CylinderShapeSettings(s.halfHeight, s.radius, std::min(.05f, s.radius * .1f))
                     .Create();
        break;
    case Shape::Kind::ConvexHull: {
        if (s.vertices.size() < 4 || s.vertices.size() > 100000)
            throw std::invalid_argument("invalid hull");
        JPH::Array<JPH::Vec3> points;
        for (auto p : s.vertices)
            points.push_back(J(p));
        result = JPH::ConvexHullShapeSettings(points).Create();
        break;
    }
    case Shape::Kind::HeightField: {
        if (s.heightSamples < 5 || s.heightSamples > 1025 ||
            s.heights.size() != std::size_t(s.heightSamples) * s.heightSamples ||
            !std::isfinite(s.heightSpacing) || s.heightSpacing <= 0)
            throw std::invalid_argument("invalid heightfield");
        for (float h : s.heights)
            if (!std::isfinite(h) || std::abs(h) > 100000)
                throw std::invalid_argument("invalid height sample");
        JPH::HeightFieldShapeSettings settings(s.heights.data(), JPH::Vec3::sZero(),
                                               JPH::Vec3(s.heightSpacing, 1, s.heightSpacing),
                                               s.heightSamples);
        settings.mBitsPerSample = 16;
        result = settings.Create();
        break;
    }
    case Shape::Kind::TriangleMesh: {
        if (s.vertices.empty() || s.vertices.size() > 1000000 || s.indices.empty() ||
            s.indices.size() > 3000000 || s.indices.size() % 3)
            throw std::invalid_argument("invalid mesh shape");
        JPH::VertexList vertices;
        for (auto p : s.vertices) {
            (void)J(p);
            vertices.emplace_back(p.x, p.y, p.z);
        }
        JPH::IndexedTriangleList triangles;
        for (std::size_t i = 0; i < s.indices.size(); i += 3) {
            for (std::size_t k = 0; k < 3; ++k)
                if (s.indices[i + k] >= vertices.size())
                    throw std::invalid_argument("shape index");
            triangles.emplace_back(s.indices[i], s.indices[i + 1], s.indices[i + 2]);
        }
        result = JPH::MeshShapeSettings(vertices, triangles).Create();
        break;
    }
    }
    if (result.HasError())
        throw std::invalid_argument(result.GetError().c_str());
    return result.Get();
}
struct Broad final : JPH::BroadPhaseLayerInterface {
    JPH::uint GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer l) const override {
        return JPH::BroadPhaseLayer(static_cast<JPH::uint8>(l >= 32));
    }
};
struct BroadFilter final : JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer l, JPH::BroadPhaseLayer b) const override {
        return l >= 32 || b.GetValue() == 1;
    }
};
struct Pairs final : JPH::ObjectLayerPairFilter {
    std::array<std::uint32_t, 32> masks;
    Pairs() { masks.fill(~0u); }
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        return (a >= 32 || b >= 32) && (masks[a & 31] & (1u << (b & 31))) &&
               (masks[b & 31] & (1u << (a & 31)));
    }
};
struct Layers final : JPH::ObjectLayerFilter {
    std::uint32_t mask;
    explicit Layers(std::uint32_t m) : mask(m) {}
    bool ShouldCollide(JPH::ObjectLayer l) const override { return (mask & (1u << (l & 31))) != 0; }
};
struct Skip final : JPH::BodyFilter {
    JPH::BodyID id;
    explicit Skip(JPH::BodyID i) : id(i) {}
    bool ShouldCollide(const JPH::BodyID &other) const override { return other != id; }
};
} // namespace
struct World::Impl {
    std::shared_ptr<Runtime> runtime = Acquire();
    WorldConfig config;
    Broad broad;
    BroadFilter broadFilter;
    Pairs pairs;
    // Large maxBodies settings need contact buffers beyond the fast 16 MiB arena
    // (about 480 bytes per potential constraint): fall back to malloc then.
    JPH::TempAllocatorImplWithMallocFallback temporary{16u * 1024u * 1024u};
    JPH::JobSystemThreadPool jobs;
    JPH::PhysicsSystem system;
    struct Body {
        JPH::BodyID id;
        Motion motion;
        Pose previous, current;
    };
    struct Character {
        JPH::Ref<JPH::CharacterVirtual> object;
        CharacterSettings settings;
        Pose previous, current;
        Vec3 desired;
        bool jump = false;
    };
    struct Constraint {
        JPH::Ref<JPH::Constraint> object;
        BodyId a, b;
    };
    struct WheelLocal {
        Vec3 position;
        Quaternion rotation;
    };
    struct Vehicle {
        JPH::Ref<JPH::VehicleConstraint> constraint;
        JPH::Ref<JPH::VehicleCollisionTesterCastCylinder> tester;
        std::vector<WheelLocal> previous, current;
        VehicleInput input;
    };
    std::map<BodyId, Body> bodies;
    std::map<VehicleId, Vehicle> vehicles;
    std::map<CharacterId, Character> characters;
    std::map<ConstraintId, Constraint> constraints;
    std::uint64_t next = 1;
    bool layersFrozen = false;
    std::size_t broadPhaseChanges = 0;
    void MaintainBroadPhase() {
        // Jolt retires tree nodes during updates/optimization. Streaming while
        // paused must also maintain the tree, even with few live bodies.
        const auto interval = std::min<std::size_t>(256, config.maxBodies / 4);
        if (++broadPhaseChanges >= interval) {
            system.OptimizeBroadPhase();
            broadPhaseChanges = 0;
        }
    }
    explicit Impl(WorldConfig c)
        : config(c), jobs(JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, c.workerThreads) {
        system.Init(c.maxBodies, 0, c.maxBodies * 4, c.maxBodies * 4, broad, broadFilter, pairs);
        system.SetGravity(J(c.gravity));
    }
    Body &Find(BodyId id) {
        auto it = bodies.find(id);
        if (it == bodies.end())
            throw std::invalid_argument("stale physics body");
        return it->second;
    }
    const Body &Find(BodyId id) const {
        auto it = bodies.find(id);
        if (it == bodies.end())
            throw std::invalid_argument("stale physics body");
        return it->second;
    }
    JPH::BodyID QueryId(BodyId id) const {
        auto b = bodies.find(id);
        if (b != bodies.end())
            return b->second.id;
        auto c = characters.find(id);
        if (c != characters.end())
            return c->second.object->GetInnerBodyID();
        throw std::invalid_argument("stale query object");
    }
    void RecordWheels(Vehicle &v, bool both) {
        v.previous = v.current;
        v.current.resize(v.constraint->GetWheels().size());
        for (JPH::uint i = 0; i < v.current.size(); ++i) {
            const auto m =
                v.constraint->GetWheelLocalTransform(i, JPH::Vec3::sAxisX(), JPH::Vec3::sAxisY());
            v.current[i] = {E(m.GetTranslation()), E(m.GetQuaternion())};
        }
        if (both)
            v.previous = v.current;
    }
    void DropVehicle(std::map<VehicleId, Vehicle>::iterator it) {
        system.RemoveStepListener(it->second.constraint);
        system.RemoveConstraint(it->second.constraint);
        vehicles.erase(it);
    }
    ~Impl() {
        while (!vehicles.empty())
            DropVehicle(vehicles.begin());
        characters.clear();
        for (auto &[id, c] : constraints) {
            (void)id;
            system.RemoveConstraint(c.object);
        }
        constraints.clear();
        auto &bi = system.GetBodyInterface();
        for (auto &[id, b] : bodies) {
            (void)id;
            bi.RemoveBody(b.id);
            bi.DestroyBody(b.id);
        }
        bodies.clear();
    }
};
World::Impl &World::Data() const {
    if (!m_Impl)
        throw std::logic_error("physics world shut down");
    return *m_Impl;
}
World::World(WorldConfig config) {
    if (!std::isfinite(config.fixedDelta) || config.fixedDelta <= 0 || config.fixedDelta > .1f ||
        !IsFinite(config.gravity) || config.maxBodies < 16 || config.maxBodies > 65536 ||
        config.workerThreads < 1 || config.workerThreads > 32)
        throw std::invalid_argument("invalid physics configuration");
    m_Impl = std::make_unique<Impl>(config);
}
World::~World() = default;
void World::SetLayerCollision(std::uint8_t a, std::uint8_t b, bool enabled) {
    auto &p = Data();
    if (a >= 32 || b >= 32 || p.layersFrozen)
        throw std::invalid_argument("layers must be configured before bodies");
    if (enabled) {
        p.pairs.masks[a] |= 1u << b;
        p.pairs.masks[b] |= 1u << a;
    } else {
        p.pairs.masks[a] &= ~(1u << b);
        p.pairs.masks[b] &= ~(1u << a);
    }
}
BodyId World::AddBody(const BodyDesc &d) {
    auto &p = Data();
    if (static_cast<unsigned>(d.motion) > 2)
        throw std::invalid_argument("invalid motion kind");
    if (d.layer >= 32 || !std::isfinite(d.mass) || d.mass <= 0 || !std::isfinite(d.friction) ||
        d.friction < 0 || !std::isfinite(d.restitution) || d.restitution < 0 || d.restitution > 1 ||
        ((d.shape.kind == Shape::Kind::TriangleMesh || d.shape.kind == Shape::Kind::HeightField) &&
         d.motion != Motion::Static))
        throw std::invalid_argument("invalid body");
    auto shape = MakeShape(d.shape);
    const auto motion = d.motion == Motion::Static
                            ? JPH::EMotionType::Static
                            : (d.motion == Motion::Kinematic ? JPH::EMotionType::Kinematic
                                                             : JPH::EMotionType::Dynamic);
    const auto layer =
        static_cast<JPH::ObjectLayer>(d.layer + (d.motion == Motion::Static ? 0 : 32));
    JPH::BodyCreationSettings settings(shape, J(d.pose.position), J(d.pose.rotation), motion,
                                       layer);
    settings.mFriction = d.friction;
    settings.mRestitution = d.restitution;
    settings.mLinearVelocity = J(d.velocity);
    settings.mMotionQuality =
        d.continuous ? JPH::EMotionQuality::LinearCast : JPH::EMotionQuality::Discrete;
    settings.mUserData = p.next;
    settings.mMaxLinearVelocity = 1000;
    if (d.motion == Motion::Dynamic) {
        settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        settings.mMassPropertiesOverride.mMass = d.mass;
    }
    p.MaintainBroadPhase();
    auto id = p.system.GetBodyInterface().CreateAndAddBody(
        settings,
        d.motion == Motion::Static ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (id.IsInvalid())
        throw std::runtime_error("physics body capacity");
    const auto key = p.next++;
    try {
        p.bodies.emplace(key, Impl::Body{id, d.motion, d.pose, d.pose});
    } catch (...) {
        p.system.GetBodyInterface().RemoveBody(id);
        p.system.GetBodyInterface().DestroyBody(id);
        throw;
    }
    p.layersFrozen = true;
    return key;
}
bool World::RemoveBody(BodyId id) {
    if (!m_Impl)
        return false;
    auto &p = Data();
    auto it = p.bodies.find(id);
    if (it == p.bodies.end())
        return false;
    if (auto v = p.vehicles.find(id); v != p.vehicles.end())
        p.DropVehicle(v);
    for (auto c = p.constraints.begin(); c != p.constraints.end();)
        if (c->second.a == id || c->second.b == id) {
            p.system.RemoveConstraint(c->second.object);
            c = p.constraints.erase(c);
        } else
            ++c;
    p.system.GetBodyInterface().RemoveBody(it->second.id);
    p.system.GetBodyInterface().DestroyBody(it->second.id);
    p.bodies.erase(it);
    return true;
}
Pose World::GetPose(BodyId id) const {
    if (Data().characters.count(id))
        return GetCharacterPose(id);
    return Data().Find(id).current;
}
Pose World::Interpolate(BodyId id, float alpha) const {
    if (Data().characters.count(id))
        return GetCharacterPose(id, alpha);
    const auto &b = Data().Find(id);
    return Blend(b.previous, b.current, alpha);
}
Vec3 World::GetVelocity(BodyId id) const {
    if (Data().characters.count(id))
        return E(Data().characters.at(id).object->GetLinearVelocity());
    return E(Data().system.GetBodyInterface().GetLinearVelocity(Data().Find(id).id));
}
void World::SetVelocity(BodyId id, Vec3 v) {
    auto &p = Data();
    auto &b = p.Find(id);
    if (b.motion == Motion::Static)
        throw std::invalid_argument("static velocity");
    p.system.GetBodyInterface().SetLinearVelocity(b.id, J(v));
}
void World::MoveKinematic(BodyId id, Pose target) {
    auto &p = Data();
    auto &b = p.Find(id);
    if (b.motion != Motion::Kinematic)
        throw std::invalid_argument("kinematic body required");
    p.system.GetBodyInterface().MoveKinematic(b.id, J(target.position), J(target.rotation),
                                              p.config.fixedDelta);
}
void World::Teleport(BodyId id, Pose target) {
    auto &p = Data();
    auto &b = p.Find(id);
    p.MaintainBroadPhase();
    p.system.GetBodyInterface().SetPositionAndRotation(b.id, J(target.position), J(target.rotation),
                                                       JPH::EActivation::Activate);
    b.previous = b.current = target;
}
void World::AddImpulse(BodyId id, Vec3 impulse) {
    auto &p = Data();
    auto &b = p.Find(id);
    if (b.motion != Motion::Dynamic)
        throw std::invalid_argument("dynamic body required");
    p.system.GetBodyInterface().AddImpulse(b.id, J(impulse));
}
ConstraintId World::AddConstraint(const ConstraintDesc &d) {
    auto &p = Data();
    if (static_cast<unsigned>(d.kind) > 2)
        throw std::invalid_argument("invalid constraint kind");
    if (d.first == d.second)
        throw std::invalid_argument("distinct constraint bodies required");
    if (p.Find(d.first).motion != Motion::Dynamic && p.Find(d.second).motion != Motion::Dynamic)
        throw std::invalid_argument("constraint needs dynamic body");
    const JPH::BodyID ids[] = {p.Find(d.first).id, p.Find(d.second).id};
    JPH::BodyLockMultiWrite lock(p.system.GetBodyLockInterface(), ids, 2);
    auto *a = lock.GetBody(0), *b = lock.GetBody(1);
    JPH::Ref<JPH::Constraint> constraint;
    if (d.kind == ConstraintDesc::Kind::Fixed) {
        JPH::FixedConstraintSettings s;
        s.mAutoDetectPoint = true;
        constraint = s.Create(*a, *b);
    } else if (d.kind == ConstraintDesc::Kind::Distance) {
        if (!std::isfinite(d.minDistance) || !std::isfinite(d.maxDistance) || d.minDistance < 0 ||
            d.maxDistance < d.minDistance)
            throw std::invalid_argument("distance limits");
        JPH::DistanceConstraintSettings s;
        s.mPoint1 = J(d.anchorFirst);
        s.mPoint2 = J(d.anchorSecond);
        s.mMinDistance = d.minDistance;
        s.mMaxDistance = d.maxDistance;
        constraint = s.Create(*a, *b);
    } else {
        if (!std::isfinite(d.minAngle) || !std::isfinite(d.maxAngle) || d.minAngle > d.maxAngle ||
            d.minAngle < -3.14159265f || d.maxAngle > 3.14159265f)
            throw std::invalid_argument("hinge limits");
        const auto axis = Normalize(d.axis);
        const auto normal =
            Normalize(Cross(axis, std::abs(axis.y) > .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
        JPH::HingeConstraintSettings s;
        s.mPoint1 = J(d.anchorFirst);
        s.mPoint2 = J(d.anchorSecond);
        s.mHingeAxis1 = s.mHingeAxis2 = J(axis);
        s.mNormalAxis1 = s.mNormalAxis2 = J(normal);
        s.mLimitsMin = d.minAngle;
        s.mLimitsMax = d.maxAngle;
        constraint = s.Create(*a, *b);
    }
    const auto id = p.next++;
    p.constraints.emplace(id, Impl::Constraint{constraint, d.first, d.second});
    p.system.AddConstraint(constraint);
    return id;
}
bool World::RemoveConstraint(ConstraintId id) {
    if (!m_Impl)
        return false;
    auto &p = Data();
    auto it = p.constraints.find(id);
    if (it == p.constraints.end())
        return false;
    p.system.RemoveConstraint(it->second.object);
    p.constraints.erase(it);
    return true;
}
CharacterId World::AddCharacter(Pose pose, CharacterSettings s) {
    auto &p = Data();
    const float values[] = {s.radius,     s.halfHeight,    s.maxSlopeRadians,
                            s.stepHeight, s.stickDistance, s.jumpSpeed};
    for (float v : values)
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("invalid character");
    if (s.radius <= 0 || s.halfHeight <= 0 || s.maxSlopeRadians >= 1.57f || s.layer >= 32)
        throw std::invalid_argument("invalid character shape/slope");
    Shape shape;
    shape.kind = Shape::Kind::Capsule;
    shape.radius = s.radius;
    shape.halfHeight = s.halfHeight;
    auto capsule = MakeShape(shape);
    JPH::CharacterVirtualSettings settings;
    settings.mShape = capsule;
    settings.mMaxSlopeAngle = s.maxSlopeRadians;
    settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -s.radius);
    settings.mInnerBodyShape = capsule;
    settings.mInnerBodyLayer = static_cast<JPH::ObjectLayer>(32 + s.layer);
    if (p.bodies.size() + p.characters.size() >= p.config.maxBodies)
        throw std::runtime_error("physics body capacity");
    p.MaintainBroadPhase();
    const auto id = p.next++;
    auto object = JPH::Ref<JPH::CharacterVirtual>(
        new JPH::CharacterVirtual(&settings, J(pose.position), J(pose.rotation), id, &p.system));
    p.characters.emplace(id, Impl::Character{object, s, pose, pose, {}, false});
    p.layersFrozen = true;
    return id;
}
bool World::RemoveCharacter(CharacterId id) { return m_Impl && Data().characters.erase(id) > 0; }
void World::SetCharacterInput(CharacterId id, Vec3 v, bool jump) {
    auto &p = Data();
    auto it = p.characters.find(id);
    if (it == p.characters.end() || !IsFinite(v) || std::abs(v.y) > 1e-6f || Length(v) > 100)
        throw std::invalid_argument("character input");
    it->second.desired = v;
    it->second.jump = jump;
}
Pose World::GetCharacterPose(CharacterId id, float alpha) const {
    auto it = Data().characters.find(id);
    if (it == Data().characters.end())
        throw std::invalid_argument("stale character");
    return Blend(it->second.previous, it->second.current, alpha);
}
bool World::IsCharacterGrounded(CharacterId id) const {
    auto it = Data().characters.find(id);
    if (it == Data().characters.end())
        throw std::invalid_argument("stale character");
    return it->second.object->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}
VehicleId World::AddVehicle(const VehicleDesc &d) {
    auto &p = Data();
    const auto finite = [](float v) { return std::isfinite(v); };
    const float scalars[] = {d.mass,   d.centerOfMassDrop, d.friction,           d.maxEngineTorque,
                             d.minRpm, d.maxRpm,           d.maxPitchRollRadians};
    for (float v : scalars)
        if (!finite(v) || v < 0)
            throw std::invalid_argument("invalid vehicle");
    if (!IsFinite(d.halfExtents) || d.halfExtents.x <= .05f || d.halfExtents.y <= .05f ||
        d.halfExtents.z <= .05f || d.mass <= 0 || d.mass > 100000 || d.minRpm >= d.maxRpm ||
        d.maxPitchRollRadians > 3.14159266f || d.axles.empty() || d.axles.size() > 4 ||
        d.layer >= 32 || d.centerOfMassDrop >= d.halfExtents.y * 4)
        throw std::invalid_argument("invalid vehicle");
    float share = 0;
    for (const auto &a : d.axles) {
        const float values[] = {
            a.forward,           a.height,          a.halfTrack,      a.wheelRadius,
            a.wheelWidth,        a.suspensionMin,   a.suspensionMax,  a.suspensionFrequency,
            a.suspensionDamping, a.maxSteerRadians, a.maxBrakeTorque, a.maxHandBrakeTorque,
            a.engineTorqueShare};
        for (float v : values)
            if (!finite(v))
                throw std::invalid_argument("invalid vehicle axle");
        if (a.halfTrack <= 0 || a.wheelRadius <= .05f || a.wheelWidth <= .01f ||
            a.suspensionMin < 0 || a.suspensionMax <= a.suspensionMin ||
            a.suspensionFrequency <= 0 || a.suspensionDamping < 0 || a.maxSteerRadians < 0 ||
            a.maxSteerRadians > 1.2f || a.maxBrakeTorque < 0 || a.maxHandBrakeTorque < 0 ||
            a.engineTorqueShare < 0)
            throw std::invalid_argument("invalid vehicle axle");
        share += a.engineTorqueShare;
    }
    if (share <= 0)
        throw std::invalid_argument("vehicle needs a driven axle");
    if (p.bodies.size() + p.characters.size() >= p.config.maxBodies)
        throw std::runtime_error("physics body capacity");
    auto box = JPH::BoxShapeSettings(J(d.halfExtents), .05f).Create();
    if (box.HasError())
        throw std::invalid_argument(box.GetError().c_str());
    auto shape =
        JPH::OffsetCenterOfMassShapeSettings(JPH::Vec3(0, -d.centerOfMassDrop, 0), box.Get())
            .Create();
    if (shape.HasError())
        throw std::invalid_argument(shape.GetError().c_str());
    const auto layer = static_cast<JPH::ObjectLayer>(d.layer + 32);
    JPH::BodyCreationSettings settings(shape.Get(), J(d.pose.position), J(d.pose.rotation),
                                       JPH::EMotionType::Dynamic, layer);
    settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
    settings.mMassPropertiesOverride.mMass = d.mass;
    settings.mFriction = d.friction;
    settings.mMaxLinearVelocity = 200;
    // Cars cover 0.7 m per step at 150 km/h: sweep the chassis to avoid tunnelling.
    settings.mMotionQuality = JPH::EMotionQuality::LinearCast;
    settings.mUserData = p.next;
    p.MaintainBroadPhase();
    auto &bi = p.system.GetBodyInterface();
    auto *body = bi.CreateBody(settings);
    if (!body)
        throw std::runtime_error("physics body capacity");
    const auto bodyId = body->GetID();
    JPH::VehicleConstraintSettings vehicle;
    vehicle.mMaxPitchRollAngle = d.maxPitchRollRadians;
    auto *controller = new JPH::WheeledVehicleControllerSettings;
    vehicle.mController = controller;
    controller->mEngine.mMaxTorque = d.maxEngineTorque;
    controller->mEngine.mMinRPM = d.minRpm;
    controller->mEngine.mMaxRPM = d.maxRpm;
    controller->mDifferentials.clear();
    for (std::size_t axle = 0; axle < d.axles.size(); ++axle) {
        const auto &a = d.axles[axle];
        for (int side = 0; side < 2; ++side) {
            auto *w = new JPH::WheelSettingsWV;
            const float x = side == 0 ? a.halfTrack : -a.halfTrack;
            w->mPosition = JPH::Vec3(x, a.height, a.forward);
            w->mSuspensionForcePoint = JPH::Vec3(x, a.height - a.suspensionMax, a.forward);
            w->mSuspensionMinLength = a.suspensionMin;
            w->mSuspensionMaxLength = a.suspensionMax;
            w->mSuspensionSpring.mFrequency = a.suspensionFrequency;
            w->mSuspensionSpring.mDamping = a.suspensionDamping;
            w->mRadius = a.wheelRadius;
            w->mWidth = a.wheelWidth;
            w->mMaxSteerAngle = a.maxSteerRadians;
            w->mMaxBrakeTorque = a.maxBrakeTorque;
            w->mMaxHandBrakeTorque = a.maxHandBrakeTorque;
            vehicle.mWheels.push_back(w);
        }
        const auto left = static_cast<int>(axle * 2), right = left + 1;
        if (a.engineTorqueShare > 0) {
            JPH::VehicleDifferentialSettings differential;
            differential.mLeftWheel = left;
            differential.mRightWheel = right;
            differential.mEngineTorqueRatio = a.engineTorqueShare / share;
            controller->mDifferentials.push_back(differential);
        }
        if (a.antiRollBar) {
            JPH::VehicleAntiRollBar bar;
            bar.mLeftWheel = left;
            bar.mRightWheel = right;
            vehicle.mAntiRollBars.push_back(bar);
        }
    }
    const auto key = p.next++;
    Impl::Vehicle v;
    v.constraint = new JPH::VehicleConstraint(*body, vehicle);
    v.tester = new JPH::VehicleCollisionTesterCastCylinder(layer, .05f);
    v.constraint->SetVehicleCollisionTester(v.tester);
    // Jolt 5 recommends this longitudinal limit for its stock tyre curves (see
    // its VehicleConstraintTest): grip scales with suspension load.
    static_cast<JPH::WheeledVehicleController *>(v.constraint->GetController())
        ->SetTireMaxImpulseCallback([](JPH::uint, float &longitudinal, float &lateral,
                                       float suspension, float longitudinalFriction,
                                       float lateralFriction, float, float, float) {
            longitudinal = 10.0f * longitudinalFriction * suspension;
            lateral = lateralFriction * suspension;
        });
    try {
        bi.AddBody(bodyId, JPH::EActivation::Activate);
        p.bodies.emplace(key, Impl::Body{bodyId, Motion::Dynamic, d.pose, d.pose});
        p.system.AddConstraint(v.constraint);
        p.system.AddStepListener(v.constraint);
        p.RecordWheels(v, true);
        p.vehicles.emplace(key, std::move(v));
    } catch (...) {
        p.system.RemoveStepListener(v.constraint);
        p.system.RemoveConstraint(v.constraint);
        p.bodies.erase(key);
        if (bi.IsAdded(bodyId))
            bi.RemoveBody(bodyId);
        bi.DestroyBody(bodyId);
        throw;
    }
    p.layersFrozen = true;
    return key;
}
bool World::RemoveVehicle(VehicleId id) {
    if (!m_Impl || !Data().vehicles.count(id))
        return false;
    return RemoveBody(id);
}
bool World::IsVehicle(BodyId id) const { return m_Impl && Data().vehicles.count(id) != 0; }
void World::SetVehicleInput(VehicleId id, VehicleInput in) {
    auto &p = Data();
    auto it = p.vehicles.find(id);
    const float values[] = {in.throttle, in.steer, in.brake, in.handBrake};
    for (float v : values)
        if (!std::isfinite(v))
            throw std::invalid_argument("vehicle input");
    if (it == p.vehicles.end() || std::abs(in.throttle) > 1 || std::abs(in.steer) > 1 ||
        in.brake < 0 || in.brake > 1 || in.handBrake < 0 || in.handBrake > 1)
        throw std::invalid_argument("vehicle input");
    it->second.input = in;
    static_cast<JPH::WheeledVehicleController *>(it->second.constraint->GetController())
        ->SetDriverInput(in.throttle, in.steer, in.brake, in.handBrake);
}
VehicleState World::GetVehicleState(VehicleId id, float alpha) const {
    auto &p = Data();
    auto it = p.vehicles.find(id);
    if (it == p.vehicles.end())
        throw std::invalid_argument("stale vehicle");
    const auto &v = it->second;
    VehicleState s;
    s.chassis = Interpolate(id, alpha);
    const auto bodyId = p.Find(id).id;
    auto &bi = p.system.GetBodyInterface();
    s.velocity = E(bi.GetLinearVelocity(bodyId));
    s.angularVelocity = E(bi.GetAngularVelocity(bodyId));
    s.forwardSpeed = Dot(s.velocity, Rotate(s.chassis.rotation, Vec3{0, 0, 1}));
    const auto *controller =
        static_cast<const JPH::WheeledVehicleController *>(v.constraint->GetController());
    s.engineRpm = controller->GetEngine().GetCurrentRPM();
    s.gear = controller->GetTransmission().GetCurrentGear();
    const auto chassis = J(s.chassis.rotation);
    for (std::size_t i = 0; i < v.current.size(); ++i) {
        const auto &a = v.previous[i], &b = v.current[i];
        const auto local = Blend({a.position, a.rotation}, {b.position, b.rotation}, alpha);
        WheelState w;
        w.pose.position = s.chassis.position + E(chassis * J(local.position));
        w.pose.rotation = E((chassis * J(local.rotation)).Normalized());
        const auto *wheel = v.constraint->GetWheel(static_cast<JPH::uint>(i));
        w.contact = wheel->HasContact();
        w.suspensionLength = wheel->GetSuspensionLength();
        w.angularVelocity = wheel->GetAngularVelocity();
        if (w.contact) {
            w.contactPosition = E(JPH::Vec3(wheel->GetContactPosition()));
            w.contactNormal = E(wheel->GetContactNormal());
        }
        s.wheels.push_back(w);
    }
    return s;
}
void World::Step() {
    auto &p = Data();
    for (auto &[id, b] : p.bodies) {
        (void)id;
        b.previous = b.current;
    }
    for (auto &[id, v] : p.vehicles) {
        const auto &in = v.input;
        if (in.throttle != 0 || in.steer != 0 || in.brake != 0 || in.handBrake != 0)
            p.system.GetBodyInterface().ActivateBody(p.Find(id).id);
    }
    const auto result = p.system.Update(p.config.fixedDelta, 1, &p.temporary, &p.jobs);
    p.broadPhaseChanges = 0;
    if (result != JPH::EPhysicsUpdateError::None)
        throw std::runtime_error("Jolt update capacity exceeded");
    for (auto &[id, v] : p.vehicles) {
        (void)id;
        p.RecordWheels(v, false);
    }
    for (auto &[id, b] : p.bodies) {
        (void)id;
        JPH::RVec3 position;
        JPH::Quat rotation;
        p.system.GetBodyInterface().GetPositionAndRotation(b.id, position, rotation);
        b.current = {E(position), E(rotation)};
    }
    for (auto &[id, c] : p.characters) {
        (void)id;
        c.previous = c.current;
        c.object->UpdateGroundVelocity();
        auto velocity = c.object->GetLinearVelocity();
        const auto ground = c.object->GetGroundVelocity();
        const bool grounded =
            c.object->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
        velocity = J(c.desired) + JPH::Vec3(0, grounded ? ground.GetY() : velocity.GetY(), 0);
        if (grounded)
            velocity += JPH::Vec3(ground.GetX(), 0, ground.GetZ());
        if (grounded && c.jump)
            velocity += JPH::Vec3(0, c.settings.jumpSpeed, 0);
        velocity += J(p.config.gravity) * p.config.fixedDelta;
        c.jump = false;
        c.object->SetLinearVelocity(velocity);
        JPH::CharacterVirtual::ExtendedUpdateSettings settings;
        settings.mWalkStairsStepUp = {0, c.settings.stepHeight, 0};
        settings.mStickToFloorStepDown = {0, -c.settings.stickDistance, 0};
        c.object->ExtendedUpdate(
            p.config.fixedDelta, J(p.config.gravity), settings,
            p.system.GetDefaultBroadPhaseLayerFilter(
                static_cast<JPH::ObjectLayer>(32 + c.settings.layer)),
            p.system.GetDefaultLayerFilter(static_cast<JPH::ObjectLayer>(32 + c.settings.layer)),
            {}, {}, p.temporary);
        c.current = {E(c.object->GetPosition()), E(c.object->GetRotation())};
    }
}
void World::Rebase(Vec3 offset) {
    auto &p = Data();
    const auto delta = J(offset);
    auto &bi = p.system.GetBodyInterface();
    for (auto &[id, b] : p.bodies) {
        (void)id;
        b.previous.position += -offset;
        b.current.position += -offset;
        p.MaintainBroadPhase();
        bi.SetPosition(b.id, J(b.current.position), JPH::EActivation::DontActivate);
    }
    for (auto &[id, c] : p.characters) {
        (void)id;
        c.previous.position += -offset;
        c.current.position += -offset;
        p.MaintainBroadPhase();
        c.object->SetPosition(J(c.current.position));
    }
    for (auto &[id, c] : p.characters) {
        (void)id;
        c.object->RefreshContacts(
            p.system.GetDefaultBroadPhaseLayerFilter(
                static_cast<JPH::ObjectLayer>(32 + c.settings.layer)),
            p.system.GetDefaultLayerFilter(static_cast<JPH::ObjectLayer>(32 + c.settings.layer)),
            {}, {}, p.temporary);
    }
    (void)delta;
}
Hit World::RayCast(Vec3 origin, Vec3 displacement, std::uint32_t mask, BodyId ignore) const {
    auto &p = Data();
    if (Length(displacement) < 1e-8f)
        throw std::invalid_argument("zero ray direction");
    JPH::RayCastResult hit;
    const auto skipped = ignore ? p.QueryId(ignore) : JPH::BodyID{};
    if (!p.system.GetNarrowPhaseQuery().CastRay({J(origin), J(displacement)}, hit, {}, Layers(mask),
                                                Skip(skipped)))
        return {};
    const auto id = p.system.GetBodyInterface().GetUserData(hit.mBodyID);
    const auto normal =
        hit.mFraction == 0 ? -Normalize(displacement)
                           : E(p.system.GetBodyInterface()
                                   .GetTransformedShape(hit.mBodyID)
                                   .GetWorldSpaceSurfaceNormal(
                                       hit.mSubShapeID2, J(origin + displacement * hit.mFraction)));
    return {id, hit.mFraction, origin + displacement * hit.mFraction, normal,
            p.characters.count(id) != 0};
}
Hit World::ShapeCast(const Shape &shape, Pose start, Vec3 displacement, std::uint32_t mask,
                     BodyId ignore) const {
    auto &p = Data();
    if (shape.kind == Shape::Kind::TriangleMesh || shape.kind == Shape::Kind::HeightField)
        throw std::invalid_argument("query shape must be convex");
    auto s = MakeShape(shape);
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> hits;
    auto cast = JPH::RShapeCast::sFromWorldTransform(
        s, JPH::Vec3::sReplicate(1),
        JPH::RMat44::sRotationTranslation(J(start.rotation), J(start.position)), J(displacement));
    p.system.GetNarrowPhaseQuery().CastShape(cast, {}, JPH::RVec3::sZero(), hits, {}, Layers(mask),
                                             Skip(ignore ? p.QueryId(ignore) : JPH::BodyID{}));
    if (!hits.HadHit())
        return {};
    auto &hit = hits.mHit;
    const auto id = p.system.GetBodyInterface().GetUserData(hit.mBodyID2);
    return {id, hit.mFraction, E(hit.mContactPointOn2),
            hit.mPenetrationAxis.LengthSq() > 1e-12f ? -E(hit.mPenetrationAxis.Normalized())
                                                     : Vec3{0, 1, 0},
            p.characters.count(id) != 0};
}
std::vector<BodyId> World::Overlap(const Shape &shape, Pose pose, std::uint32_t mask,
                                   BodyId ignore) const {
    auto &p = Data();
    if (shape.kind == Shape::Kind::TriangleMesh || shape.kind == Shape::Kind::HeightField)
        throw std::invalid_argument("query shape must be convex");
    auto s = MakeShape(shape);
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> hits;
    p.system.GetNarrowPhaseQuery().CollideShape(
        s, JPH::Vec3::sReplicate(1),
        JPH::RMat44::sRotationTranslation(J(pose.rotation), J(pose.position))
            .PreTranslated(s->GetCenterOfMass()),
        {}, JPH::RVec3::sZero(), hits, {}, Layers(mask),
        Skip(ignore ? p.QueryId(ignore) : JPH::BodyID{}));
    std::vector<BodyId> out;
    for (auto &hit : hits.mHits) {
        auto id = p.system.GetBodyInterface().GetUserData(hit.mBodyID2);
        if (id)
            out.push_back(id);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
void World::SyncTransforms(Scene::Scene &scene, const std::vector<TransformBinding> &bindings,
                           float alpha) const {
    // Validate and resolve every binding before writing any transform: a stale
    // body or non-root entity later in the batch must not leave earlier entities
    // partially updated.
    struct Update {
        Scene::Transform3D *transform;
        Pose pose;
    };
    std::vector<Update> updates;
    updates.reserve(bindings.size());
    for (auto b : bindings) {
        auto *t = scene.Get<Scene::Transform3D>(b.entity);
        const auto *h = scene.Get<Scene::Hierarchy>(b.entity);
        if (!t || (h && h->parent.IsValid()))
            throw std::invalid_argument("physics sync requires root Transform3D");
        updates.push_back({t, Interpolate(b.body, alpha)});
    }
    for (auto &update : updates) {
        update.transform->position = update.pose.position;
        update.transform->rotation = update.pose.rotation;
    }
}
std::vector<DebugLine3D> World::DebugDraw() const {
    struct Draw final : JPH::DebugRendererSimple {
        std::vector<DebugLine3D> lines;
        void DrawLine(JPH::RVec3Arg a, JPH::RVec3Arg b, JPH::ColorArg c) override {
            if (lines.size() < 1000000)
                lines.push_back({E(a), E(b), {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f}});
        }
        void DrawTriangle(JPH::RVec3Arg a, JPH::RVec3Arg b, JPH::RVec3Arg c, JPH::ColorArg color,
                          ECastShadow) override {
            DrawLine(a, b, color);
            DrawLine(b, c, color);
            DrawLine(c, a, color);
        }
        void DrawText3D(JPH::RVec3Arg, const JPH::string_view &, JPH::ColorArg, float) override {}
    } draw;
    draw.SetCameraPos(JPH::RVec3(0, 5, 10));
    JPH::BodyManager::DrawSettings settings;
    settings.mDrawShape = true;
    settings.mDrawShapeWireframe = true;
    Data().system.DrawBodies(settings, &draw);
    for (const auto &[id, c] : Data().characters) {
        (void)id;
        c.object->GetShape()->Draw(&draw, c.object->GetCenterOfMassTransform(),
                                   JPH::Vec3::sReplicate(1), JPH::Color::sGreen, false, true);
    }
    return std::move(draw.lines);
}
std::size_t World::GetBodyCount() const noexcept { return m_Impl ? Data().bodies.size() : 0; }
std::size_t World::GetCharacterCount() const noexcept {
    return m_Impl ? Data().characters.size() : 0;
}
std::size_t World::GetConstraintCount() const noexcept {
    return m_Impl ? Data().constraints.size() : 0;
}
std::size_t World::GetVehicleCount() const noexcept { return m_Impl ? Data().vehicles.size() : 0; }
void World::Shutdown() noexcept { m_Impl.reset(); }
} // namespace Engine::Physics3D
