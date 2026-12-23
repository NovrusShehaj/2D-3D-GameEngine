// P23 IK: analytic two-bone reach, bone-length preservation, pole bending,
// unreachable targets, weights, and foot placement on steps and slopes using the
// authored 13-joint walker.
#include "Engine/Animation/IK.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Render3D/Model.hpp"
#include <cmath>
#include <iostream>
using namespace Engine;
using namespace Engine::Animation;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
Vec3 P(const Pose &pose, std::size_t i) {
    return {pose.world[i].m[12], pose.world[i].m[13], pose.world[i].m[14]};
}
std::size_t Node(const Render3D::ModelData &d, const char *name) {
    for (std::size_t i = 0; i < d.nodes.size(); ++i)
        if (d.nodes[i].name == name)
            return i;
    throw std::runtime_error(std::string("missing node ") + name);
}
void TwoBone(const Render3D::ModelData &d) {
    const auto &rig = d.rig;
    const TwoBoneChain left{Node(d, "LeftUpLeg"), Node(d, "LeftLeg"), Node(d, "LeftFoot")};
    auto pose = RestPose(rig);
    UpdateWorld(rig, pose);
    const auto hip = P(pose, left.root), knee = P(pose, left.mid), ankle = P(pose, left.end);
    const float thigh = Length(knee - hip), shin = Length(ankle - knee);
    const Vec3 target = ankle + Vec3{.05f, .25f, .12f};
    const auto r = SolveTwoBone(rig, pose, left, target, knee + Vec3{0, 0, 1});
    const auto k2 = P(pose, left.mid), a2 = P(pose, left.end);
    std::cout << "two-bone error=" << r.error << " knee z=" << k2.z << '\n';
    CHECK(r.reachable && r.error < 1e-3f);
    CHECK(std::abs(Length(k2 - P(pose, left.root)) - thigh) < 1e-4f);
    CHECK(std::abs(Length(a2 - k2) - shin) < 1e-4f);
    CHECK(Length(P(pose, left.root) - hip) < 1e-5f); // the root joint does not translate
    CHECK(k2.z > (hip.z + a2.z) / 2 + .05f);         // the knee bends towards the pole
    // Pole behind: the knee bends backwards instead.
    auto back = RestPose(rig);
    SolveTwoBone(rig, back, left, target, knee + Vec3{0, 0, -1});
    CHECK(P(back, left.mid).z < (hip.z + P(back, left.end).z) / 2 - .05f);
    // Unreachable: full extension towards the target.
    auto far = RestPose(rig);
    const Vec3 away = hip + Vec3{0, -3, .5f};
    const auto u = SolveTwoBone(rig, far, left, away, knee + Vec3{0, 0, 1});
    const auto reach = P(far, left.end) - hip;
    CHECK(!u.reachable && std::abs(Length(reach) - (thigh + shin)) < 2e-3f);
    CHECK(Dot(Normalize(reach), Normalize(away - hip)) > .9999f);
    // Weights blend from the input pose.
    auto none = RestPose(rig);
    SolveTwoBone(rig, none, left, target, knee + Vec3{0, 0, 1}, 0);
    CHECK(Length(P(none, left.end) - ankle) < 1e-5f);
    auto half = RestPose(rig);
    const auto h = SolveTwoBone(rig, half, left, target, knee + Vec3{0, 0, 1}, .5f);
    CHECK(h.error > 1e-3f && Length(P(half, left.end) - target) < Length(ankle - target));
    const auto rejects = [&](auto f) {
        try {
            f();
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    auto pose2 = RestPose(rig);
    CHECK(rejects([&] { SolveTwoBone(rig, pose2, {left.root, left.end, left.mid}, target, {}); }));
    CHECK(rejects([&] { SolveTwoBone(rig, pose2, left, {std::nanf(""), 0, 0}, {}); }));
    CHECK(rejects([&] { SolveTwoBone(rig, pose2, left, target, {}, 2); }));
}
FootPlacement Feet(const Render3D::ModelData &d) {
    FootPlacementSettings s;
    s.pelvis = Node(d, "Hips");
    return FootPlacement(
        {{{Node(d, "LeftUpLeg"), Node(d, "LeftLeg"), Node(d, "LeftFoot")}, .08f},
         {{Node(d, "RightUpLeg"), Node(d, "RightLeg"), Node(d, "RightFoot")}, .08f}},
        s);
}
void Placement(const Render3D::ModelData &d) {
    const auto &rig = d.rig;
    const auto leftFoot = Node(d, "LeftFoot"), rightFoot = Node(d, "RightFoot");
    // Step: ground under the left foot (+X) is 0.2 m higher; right foot on y=0.
    const GroundQuery step = [](Vec3 from, Vec3 to) {
        GroundProbe g;
        const float y = from.x > 10 ? .2f : 0;
        if (from.y >= y && to.y <= y) {
            g.hit = true;
            g.position = {from.x, y, from.z};
        }
        return g;
    };
    auto feet = Feet(d);
    auto pose = RestPose(rig);
    const auto model = TRS({10, 0, -4});
    auto r = feet.Apply(rig, pose, model, step, 0);
    UpdateWorld(rig, pose);
    std::cout << "step: pelvis=" << r.pelvisOffset << " left=" << P(pose, leftFoot).y
              << " right=" << P(pose, rightFoot).y << " errors=" << r.errors[0] << ','
              << r.errors[1] << '\n';
    CHECK(std::abs(r.pelvisOffset) < 1e-5f && r.grounded[0] && r.grounded[1]);
    CHECK(std::abs(P(pose, leftFoot).y - .28f) < 2e-3f &&
          std::abs(P(pose, rightFoot).y - .08f) < 2e-3f);
    CHECK(r.errors[0] < 2e-3f && r.errors[1] < 2e-3f);
    // Drop: the right foot's ground is 0.25 m lower, so the pelvis lowers.
    const GroundQuery drop = [](Vec3 from, Vec3 to) {
        GroundProbe g;
        const float y = from.x < 10 ? -.25f : 0;
        if (from.y >= y && to.y <= y) {
            g.hit = true;
            g.position = {from.x, y, from.z};
        }
        return g;
    };
    feet.Reset();
    auto lowered = RestPose(rig);
    r = feet.Apply(rig, lowered, model, drop, 0);
    const auto hips = Node(d, "Hips");
    CHECK(std::abs(r.pelvisOffset + .25f) < 1e-5f);
    CHECK(std::abs(P(lowered, hips).y - (.95f - .25f)) < 1e-4f);
    CHECK(std::abs(P(lowered, rightFoot).y - (-.25f + .08f)) < 2e-3f &&
          std::abs(P(lowered, leftFoot).y - .08f) < 2e-3f);
    // 15 degree slope (rising towards +Z) during the walk cycle: smoothed placement.
    const float slope = std::tan(15 * 3.14159265f / 180);
    const GroundQuery ramp = [slope](Vec3 from, Vec3 to) {
        GroundProbe g;
        const float y = from.z * slope;
        if (from.y >= y && to.y <= y) {
            g.hit = true;
            g.position = {from.x, y, from.z};
            g.normal = Normalize(Vec3{0, 1, -slope});
        }
        return g;
    };
    feet.Reset();
    Animator animator(rig, d.clips);
    std::size_t walk = 0;
    for (std::size_t i = 0; i < d.clips.size(); ++i)
        if (d.clips[i].name == "walk")
            walk = i;
    animator.Play(walk);
    float worst = 0, maxPelvis = 0;
    for (int frame = 0; frame < 120; ++frame) {
        animator.Update(1.0f / 60);
        auto p = animator.GetPose();
        const auto rr = feet.Apply(rig, p, TRS({0, 0, 0}), ramp, 1.0f / 60);
        if (frame > 30)
            worst = std::max({worst, rr.errors[0], rr.errors[1]});
        maxPelvis = std::min(maxPelvis, rr.pelvisOffset);
        for (const auto &m : p.world)
            for (float v : m.m)
                CHECK(std::isfinite(v));
    }
    std::cout << "slope walk: worst IK error=" << worst << " pelvis=" << maxPelvis << '\n';
    CHECK(worst < 2e-3f && maxPelvis < -.01f);
    // Smoothing converges exponentially instead of snapping.
    feet.Reset();
    auto first = RestPose(rig);
    feet.Apply(rig, first, model, step, 0);
    const GroundQuery flat = [](Vec3 from, Vec3 to) {
        GroundProbe g;
        if (from.y >= 0 && to.y <= 0) {
            g.hit = true;
            g.position = {from.x, 0, from.z};
        }
        return g;
    };
    auto next = RestPose(rig);
    const auto moved = feet.Apply(rig, next, model, flat, 1.0f / 60);
    CHECK(moved.footOffsets[0] > .1f && moved.footOffsets[0] < .2f);
    FootPlacementReport settled;
    for (int i = 0; i < 60; ++i) {
        auto again = RestPose(rig);
        settled = feet.Apply(rig, again, model, flat, 1.0f / 60);
    }
    CHECK(settled.footOffsets[0] < .001f);
}
} // namespace
int main() {
    try {
        Assets::AssetManager assets(nullptr, "samples/OpenWorld/assets");
        Render3D::ModelData walker;
        std::string error;
        if (!Render3D::GltfLoader::Load(assets, "openworld/models/walker.gltf", walker, error))
            throw std::runtime_error(error);
        std::cout << "walker joints=" << walker.rig.parents.size()
                  << " clips=" << walker.clips.size() << '\n';
        CHECK(walker.rig.parents.size() == 14 && walker.clips.size() == 3);
        TwoBone(walker);
        Placement(walker);
    } catch (const std::exception &e) {
        std::cerr << "IK exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "IK failures=" << failures << '\n';
    return failures ? 1 : 0;
}
