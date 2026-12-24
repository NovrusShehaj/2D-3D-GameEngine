#include "Engine/Physics3D/World.hpp"
#include "Engine/Scene/Scene.hpp"
#include <chrono>
#include <cstring>
#include <iostream>
using namespace Engine;
using namespace Engine::Physics3D;
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
BodyDesc Box(Vec3 position, Vec3 half = {.5f, .5f, .5f}, Motion motion = Motion::Static) {
    BodyDesc b;
    b.pose.position = position;
    b.shape.halfExtents = half;
    b.motion = motion;
    return b;
}
void Basics() {
    World world;
    world.SetLayerCollision(1, 2, false);
    auto floor = world.AddBody(Box({0, -.5f, 0}, {10, .5f, 10}));
    auto body = world.AddBody(Box({0, 3, 0}, {.5f, .5f, .5f}, Motion::Dynamic));
    for (int i = 0; i < 240; ++i)
        world.Step();
    std::cout << "resting box y=" << world.GetPose(body).position.y << "\n";
    CHECK(std::abs(world.GetPose(body).position.y - .5f) < .03f);
    CHECK(world.RayCast({0, 5, 0}, {0, -10, 0}).body == body);
    CHECK(world.RayCast({0, 5, 0}, {0, -10, 0}, ~0u, body).body == floor);
    Shape sphere;
    sphere.kind = Shape::Kind::Sphere;
    sphere.radius = .2f;
    CHECK(world.ShapeCast(sphere, {{2, 3, 0}, {}}, {0, -10, 0}).body == floor);
    CHECK(!world.Overlap(sphere, {{0, .5f, 0}, {}}).empty());
    CHECK(world.Overlap(sphere, {{20, 20, 20}, {}}).empty());
    auto before = world.GetPose(body);
    world.AddImpulse(body, {1, 3, 0});
    world.Step();
    const auto previous = world.Interpolate(body, 0), current = world.Interpolate(body, 1),
               middle = world.Interpolate(body, .5f);
    CHECK(previous.position.y == before.position.y);
    CHECK(std::abs(middle.position.y - (previous.position.y + current.position.y) * .5f) < 1e-5f);
    Scene::Scene scene;
    auto entity = scene.CreateEntity();
    scene.Add(entity, Scene::Transform3D{});
    world.SyncTransforms(scene, {{body, entity}}, .5f);
    CHECK(scene.Get<Scene::Transform3D>(entity)->position.y == middle.position.y);
    // A later invalid binding must fail before any earlier transform is written.
    bool threw = false;
    auto *firstTransform = scene.Get<Scene::Transform3D>(entity);
    firstTransform->position = {7, 8, 9};
    const auto nonRoot = scene.CreateEntity();
    scene.Add(nonRoot, Scene::Transform3D{});
    const auto parent = scene.CreateEntity();
    scene.Add(parent, Scene::Transform3D{});
    CHECK(scene.SetParent(nonRoot, parent));
    threw = false;
    try {
        world.SyncTransforms(scene, {{body, entity}, {body, nonRoot}}, .5f);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    CHECK(firstTransform->position.x == 7 && firstTransform->position.y == 8 &&
          firstTransform->position.z == 9);
    threw = false;
    try {
        world.SyncTransforms(scene, {{body, entity}, {body, scene.CreateEntity()}}, .5f);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    CHECK(firstTransform->position.x == 7 && firstTransform->position.y == 8 &&
          firstTransform->position.z == 9);
    CHECK(!world.DebugDraw().empty());
    CHECK(world.RemoveBody(body));
    CHECK(!world.RemoveBody(body));
    try {
        world.GetPose(body);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    for (auto kind : {Shape::Kind::Sphere, Shape::Kind::Capsule, Shape::Kind::Cylinder,
                      Shape::Kind::ConvexHull, Shape::Kind::TriangleMesh}) {
        auto b = Box({20, 3, 0});
        b.shape.kind = kind;
        b.shape.vertices = decltype(b.shape.vertices){{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        b.shape.indices = decltype(b.shape.indices){0, 2, 1, 0, 1, 3};
        auto id = world.AddBody(b);
        CHECK(world.RemoveBody(id));
    }
    world.Shutdown();
    CHECK(world.GetBodyCount() == 0 && world.GetCharacterCount() == 0 &&
          world.GetConstraintCount() == 0);
    world.Shutdown();
}
std::vector<float> Replay(int rate) {
    World world;
    world.AddBody(Box({0, -.5f, 0}, {20, .5f, 20}));
    std::vector<BodyId> boxes;
    for (int i = 0; i < 10; ++i)
        boxes.push_back(world.AddBody(
            Box({0, .5f + 1.01f * static_cast<float>(i), 0}, {.5f, .5f, .5f}, Motion::Dynamic)));
    auto projectile = Box({-5, 1, 3}, {.1f, .1f, .1f}, Motion::Dynamic);
    projectile.velocity = {500, 0, 0};
    projectile.continuous = true;
    const auto bullet = world.AddBody(projectile);
    world.AddBody(Box({0, 2, 3}, {.01f, 2, 2}));
    std::vector<float> trace;
    double accumulator = 0;
    int tick = 0, frame = 0;
    while (tick < 1200) {
        accumulator += rate > 0 ? 1.0 / rate : (frame++ % 3 == 0 ? .001 : .004);
        while (accumulator + 1e-12 >= 1.0 / 60 && tick < 1200) {
            world.Step();
            for (auto id : boxes) {
                auto p = world.GetPose(id);
                trace.insert(trace.end(), {p.position.x, p.position.y, p.position.z, p.rotation.x,
                                           p.rotation.y, p.rotation.z, p.rotation.w});
            }
            CHECK(world.GetPose(bullet).position.x < .1f);
            if (tick > 1000)
                CHECK(std::abs(world.GetPose(boxes.back()).position.y - 9.5f) < .15f);
            ++tick;
            accumulator -= 1.0 / 60;
        }
    }
    return trace;
}
void Constraints() {
    World world;
    auto anchor = world.AddBody(Box({0, 5, 0}, {.1f, .1f, .1f}));
    auto bob = world.AddBody(Box({0, 3, 0}, {.3f, .3f, .3f}, Motion::Dynamic));
    ConstraintDesc c;
    c.first = anchor;
    c.second = bob;
    c.kind = ConstraintDesc::Kind::Distance;
    c.anchorFirst = {0, 5, 0};
    c.anchorSecond = {0, 3, 0};
    c.minDistance = c.maxDistance = 2;
    auto distance = world.AddConstraint(c);
    world.AddImpulse(bob, {3, 0, 0});
    for (int i = 0; i < 240; ++i)
        world.Step();
    CHECK(std::abs(Length(world.GetPose(anchor).position - world.GetPose(bob).position) - 2) <
          .06f);
    CHECK(world.RemoveConstraint(distance));
    c.kind = ConstraintDesc::Kind::Fixed;
    auto fixed = world.AddConstraint(c);
    for (int i = 0; i < 120; ++i)
        world.Step();
    CHECK(world.GetConstraintCount() == 1);
    CHECK(world.RemoveConstraint(fixed));
    c.kind = ConstraintDesc::Kind::Hinge;
    c.anchorFirst = c.anchorSecond = {0, 5, 0};
    c.axis = {0, 0, 1};
    c.minAngle = -.3f;
    c.maxAngle = .3f;
    auto hinge = world.AddConstraint(c);
    CHECK(hinge);
    world.Step();
    CHECK(world.RemoveBody(bob));
    CHECK(world.GetConstraintCount() == 0);
}
void Layers() {
    World world;
    world.SetLayerCollision(1, 2, false);
    auto floor = Box({0, -.5f, 0}, {5, .5f, 5});
    floor.layer = 1;
    auto floorId = world.AddBody(floor);
    auto moving = Box({0, 2, 0}, {.2f, .2f, .2f}, Motion::Dynamic);
    moving.layer = 2;
    world.AddBody(moving);
    for (int i = 0; i < 90; ++i)
        world.Step();
    CHECK(world.RayCast({0, 5, 0}, {0, -6, 0}, 1u << 1).body == floorId);
    CHECK(world.RayCast({0, 5, 0}, {0, -6, 0}, 1u << 2).body == 0);
}
std::vector<float> Characters(int renderRate) {
    std::vector<float> trace;
    World world;
    world.AddBody(Box({5, -.5f, 0}, {15, .5f, 3}));
    for (int i = 0; i < 6; ++i) {
        const float h = .15f * static_cast<float>(i + 1);
        world.AddBody(Box({2 + .6f * static_cast<float>(i), h * .5f, 0}, {.3f, h * .5f, 2}));
    }
    auto ramp = Box({8, 1.75f, 0}, {3, .1f, 2});
    const float angle = .3f;
    ramp.pose.rotation = {0, 0, std::sin(angle * .5f), std::cos(angle * .5f)};
    world.AddBody(ramp);
    auto character = world.AddCharacter({{0, .95f, 0}, {}});
    float maxHeight = 0;
    int tick = 0, frame = 0;
    double accumulator = 0;
    while (tick < 300) {
        accumulator += renderRate > 0 ? 1.0 / renderRate : (++frame % 3 == 0 ? .001 : .004);
        while (accumulator + 1e-12 >= 1.0 / 60 && tick < 300) {
            ++tick;
            accumulator -= 1.0 / 60;
            world.SetCharacterInput(character, {2, 0, 0});
            world.Step();
            maxHeight = std::max(maxHeight, world.GetCharacterPose(character).position.y);
            const auto p = world.GetCharacterPose(character).position;
            trace.insert(trace.end(), {p.x, p.y, p.z});
        }
    }
    const auto position = world.GetCharacterPose(character).position;
    std::cout << "stairs/slope x=" << position.x << " max_y=" << maxHeight << '\n';
    CHECK(position.x > 7.5f);
    CHECK(maxHeight > 2.2f);
    CHECK(world.IsCharacterGrounded(character));
    const auto hit = world.RayCast(position + Vec3{0, 3, 0}, {0, -4, 0});
    CHECK(hit.body == character && hit.character);
    CHECK(world.RayCast(position + Vec3{0, 3, 0}, {0, -4, 0}, ~0u, character).body != character);
    Shape probe;
    probe.kind = Shape::Kind::Sphere;
    probe.radius = .1f;
    const auto overlaps = world.Overlap(probe, {position, {}});
    CHECK(std::find(overlaps.begin(), overlaps.end(), character) != overlaps.end());
    CHECK(world.GetPose(character).position.x == position.x);
    world.SetCharacterInput(character, {}, true);
    world.Step();
    CHECK(world.GetCharacterPose(character).position.y > position.y);
    CHECK(world.RemoveCharacter(character));
    CHECK(world.GetCharacterCount() == 0);
    World carry;
    auto platform = carry.AddBody(Box({0, 0, 0}, {3, .2f, 3}, Motion::Kinematic));
    auto rider = carry.AddCharacter({{0, 1.12f, 0}, {}});
    for (int i = 0; i < 30; ++i)
        carry.Step();
    for (int i = 0; i < 120; ++i) {
        carry.MoveKinematic(platform, {{static_cast<float>(i + 1) * .01f, 0, 0}, {}});
        carry.Step();
    }
    std::cout << "platform carry x=" << carry.GetCharacterPose(rider).position.x << '\n';
    CHECK(carry.GetCharacterPose(rider).position.x > .9f);
    World steep;
    steep.AddBody(Box({0, -.5f, 0}, {10, .5f, 3}));
    auto wallSlope = Box({3, 2.4f, 0}, {3, .1f, 2});
    wallSlope.pose.rotation = {0, 0, std::sin(.525f), std::cos(.525f)};
    steep.AddBody(wallSlope);
    auto climber = steep.AddCharacter({{0, .95f, 0}, {}});
    for (int i = 0; i < 240; ++i) {
        steep.SetCharacterInput(climber, {2, 0, 0});
        steep.Step();
    }
    std::cout << "steep slope rejected x=" << steep.GetCharacterPose(climber).position.x << '\n';
    CHECK(steep.GetCharacterPose(climber).position.x < 2);
    return trace;
}
// P25 regression: maxBodies above ~8k needs a contact buffer larger than the
// 16 MiB temp arena; the world must step instead of aborting in Jolt.
void LargeCapacity() {
    World world({1.0f / 60, {0, -9.81f, 0}, 16384, 2});
    world.AddBody(Box({0, -.5f, 0}, {50, .5f, 50}));
    std::vector<BodyId> boxes;
    for (int i = 0; i < 64; ++i)
        boxes.push_back(world.AddBody(Box({float(i % 8) * 2 - 8, 1 + float(i / 8) * 1.1f, 0},
                                          {.5f, .5f, .5f}, Motion::Dynamic)));
    for (int i = 0; i < 120; ++i)
        world.Step();
    CHECK(world.GetBodyCount() == 65 && world.GetPose(boxes[0]).position.y < 1);
    std::cout << "large-capacity world stepped bodies=" << world.GetBodyCount() << '\n';
}
int main(int argc, char **) {
    LargeCapacity();
    try {
        if (argc > 1) {
            World world;
            world.AddBody(Box({0, -.5f, 0}, {100, .5f, 100}));
            for (int i = 0; i < 1000; ++i)
                world.AddBody(Box({float(i % 50) * 1.2f, .5f + float(i / 50) * 1.1f, 0},
                                  {.5f, .5f, .5f}, Motion::Dynamic));
            const auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < 300; ++i)
                world.Step();
            std::cout << "bodies,steps,microseconds\n1000,300,"
                      << std::chrono::duration<double, std::micro>(
                             std::chrono::steady_clock::now() - start)
                             .count()
                      << '\n';
            return 0;
        }
        Basics();
        Constraints();
        Layers();
        const auto characterTrace = Characters(60);
        for (int rate : {30, 144, 0}) {
            const auto trace = Characters(rate);
            CHECK(trace.size() == characterTrace.size());
            CHECK(std::memcmp(trace.data(), characterTrace.data(), trace.size() * sizeof(float)) ==
                  0);
        }
        const auto reference = Replay(60);
        for (int rate : {30, 144, 0}) {
            auto trace = Replay(rate);
            CHECK(trace.size() == reference.size());
            CHECK(std::memcmp(trace.data(), reference.data(), trace.size() * sizeof(float)) == 0);
        }
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "3D physics failures=" << failures << '\n';
    return failures ? 1 : 0;
}
