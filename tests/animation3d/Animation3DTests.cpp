#include "Engine/Animation/SkeletalAnimation.hpp"
#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Render3D/Model.hpp"
#include <iostream>
using namespace Engine;
using namespace Engine::Animation;
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
bool Near(float a, float b) { return std::abs(a - b) < .0001f; }
Clip Translation(float distance, Interpolation interpolation = Interpolation::Linear) {
    Clip clip;
    clip.duration = 1;
    Channel c;
    c.node = 0;
    c.times = {0, 1};
    c.path = ChannelPath::Translation;
    c.interpolation = interpolation;
    c.values = decltype(c.values){KeyValue{0, 0, 0, 0}, KeyValue{distance, 0, 0, 0}};
    clip.channels = {c};
    return clip;
}
int main() {
    try {
        Rig rig;
        rig.parents = {-1, 0};
        rig.rest.resize(2);
        rig.rest[1].translation = {0, 1, 0};
        auto clip = Translation(2);
        auto pose = SampleClip(rig, clip, .25f, false);
        CHECK(Near(pose.local[0].translation.x, .5f));
        CHECK(Near(TransformPoint(pose.world[1], {}).x, .5f));
        CHECK(Near(SampleClip(rig, clip, 1.25f).local[0].translation.x, .5f));
        CHECK(Near(SampleClip(rig, clip, 2, false).local[0].translation.x, 2));
        auto step = Translation(2, Interpolation::Step);
        CHECK(SampleClip(rig, step, .9f, false).local[0].translation.x == 0);
        CHECK(SampleClip(rig, step, 1, false).local[0].translation.x == 2);
        auto cubic = Translation(2, Interpolation::CubicSpline);
        cubic.channels[0].values = decltype(cubic.channels[0].values){
            {0, 0, 0, 0}, {0, 0, 0, 0}, {2, 0, 0, 0}, {2, 0, 0, 0}, {2, 0, 0, 0}, {0, 0, 0, 0}};
        CHECK(Near(SampleClip(rig, cubic, .25f, false).local[0].translation.x, .5f));
        Clip rotation;
        rotation.duration = 1;
        Channel r;
        r.node = 0;
        r.path = ChannelPath::Rotation;
        r.times = {0, 1};
        r.values = decltype(r.values){{0, 0, 0, 1}, {0, 0, 1, 0}};
        rotation.channels = {r};
        auto q = SampleClip(rig, rotation, .5f, false).local[0].rotation;
        CHECK(Near(std::abs(q.z), std::sqrt(.5f)));
        CHECK(Near(std::abs(q.w), std::sqrt(.5f)));
        auto neg = Slerp({0, 0, 0, 1}, {0, 0, 0, -1}, .5f);
        CHECK(Near(neg.w, 1));
        std::vector<Clip> clips{Translation(0), Translation(2), Translation(4)};
        CHECK(
            Near(BlendSpace1D(rig, clips, {{0, 0}, {1, 1}}, .5f, .5f).local[0].translation.x, .5f));
        CHECK(Near(BlendSpace1D(rig, clips, {{0, 0}, {1, 1}}, 5, .5f).local[0].translation.x, 1));
        auto space = BlendSpace2D(rig, clips, {{{0, 0}, 0}, {{1, 0}, 1}, {{0, 1}, 2}}, {{0, 1, 2}},
                                  {.25f, .25f}, .5f);
        CHECK(Near(space.local[0].translation.x, .75f));
        CHECK(Near(BlendSpace2D(rig, clips, {{{0, 0}, 0}, {{1, 0}, 1}, {{0, 1}, 2}}, {{0, 1, 2}},
                                {2, 0}, .5f)
                       .local[0]
                       .translation.x,
                   1));
        Animator animator(rig, clips);
        animator.Play(1, false);
        animator.Update(.5f);
        CHECK(Near(animator.GetPose().local[0].translation.x, 1));
        animator.Play(2, false, .5f);
        animator.Update(.25f);
        CHECK(Near(animator.GetPose().local[0].translation.x, 1.25f));
        animator.Update(.25f);
        CHECK(Near(animator.GetPose().local[0].translation.x, 2));
        clips[1].events = {{.25f, "foot"}, {.75f, "hand"}};
        Animator events(rig, clips);
        events.Play(1);
        events.Update(.8f);
        auto names = events.TakeEvents();
        CHECK(names == std::vector<std::string>({"foot", "hand"}));
        events.Update(.5f);
        CHECK(events.TakeEvents() == std::vector<std::string>({"foot"}));
        events.SetRootMotion(0, true);
        events.Update(.4f);
        CHECK(Near(events.GetRootMotionDelta().x, .8f));
        CHECK(events.GetPose().local[0].translation.x == 0);
        Animator motion(rig, clips);
        motion.Play(1);
        motion.SetRootMotion(0, true);
        motion.Update(.8f);
        motion.Play(2, true, .5f);
        motion.Update(.25f);
        CHECK(Near(motion.GetRootMotionDelta().x, .75f));
        motion.Play(1, true, .5f); // Interrupt a fade without a position discontinuity.
        motion.Update(.25f);
        CHECK(Near(motion.GetRootMotionDelta().x, .25f));
        SkeletalStateMachine machine(
            rig, clips, {{"idle", 0, true, 1}, {"walk", 1, true, 1}},
            {{"idle", "walk", "speed", AnimationTransition::Comparison::Greater, .5f, .2f, 0}},
            "idle");
        machine.SetParameter("speed", 1);
        machine.Update(.1f);
        CHECK(machine.GetState() == "walk");
        CHECK(Near(machine.GetAnimator().GetPose().local[0].translation.x, .1f));
        Assets::AssetManager assets(nullptr, "tests/assets/animation3d");
        Render3D::ModelData model;
        std::string error;
        CHECK(Render3D::GltfLoader::Load(assets, "humanoid.gltf", model, error));
        if (!error.empty())
            std::cerr << error << '\n';
        CHECK(model.rig.skins.size() == 1 && model.rig.skins[0].joints.size() == 6);
        CHECK(model.clips.size() == 3);
        auto rest = RestPose(model.rig);
        auto skin = SkinMatrices(model.rig, rest, 0, 0);
        for (auto &m : skin)
            for (int i = 0; i < 16; ++i)
                CHECK(Near(m.m[i], i % 5 == 0 ? 1.0f : 0.0f));
        const auto walk = SampleClip(model.rig, model.clips[1], 0, false);
        CHECK(Near(walk.local[2].rotation.x, std::sin(.55f * .5f)));
        const auto midpoint = SampleClip(model.rig, model.clips[1], .25f, false);
        CHECK(Near(midpoint.local[2].rotation.x, 0));
        for (auto name :
             {"bad-joint.gltf", "bad-bind.gltf", "bad-channel.gltf", "bad-output.gltf",
              "bad-weight.gltf", "bad-vertex-joint.gltf", "bad-time.gltf", "bad-rotation.gltf"}) {
            CHECK(!Render3D::GltfLoader::Load(assets, name, model, error));
            CHECK(!error.empty());
        }
        bool threw = false;
        try {
            Rig bad = rig;
            bad.parents = {1, 0};
            (void)RestPose(bad);
        } catch (const std::invalid_argument &) {
            threw = true;
        }
        CHECK(threw);
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "animation failures=" << failures << '\n';
    return failures ? 1 : 0;
}
