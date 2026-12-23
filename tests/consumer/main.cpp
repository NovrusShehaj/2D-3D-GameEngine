#include <Engine/AI/BehaviorTree.hpp>
#include <Engine/Animation/SkeletalAnimation.hpp>
#include <Engine/Assets/AssetManager.hpp>
#include <Engine/Audio/AudioSystem.hpp>
#include <Engine/Core/Application.hpp>
#include <Engine/Jobs/JobSystem.hpp>
#include <Engine/Memory/Memory.hpp>
#include <Engine/Navigation/NavMesh.hpp>
#include <Engine/Physics2D/World.hpp>
#include <Engine/Physics3D/World.hpp>
#include <Engine/Render3D/Atmosphere.hpp>
#include <Engine/Render3D/LightClusters.hpp>
#include <Engine/Render3D/Renderer3D.hpp>
#include <Engine/Scripting/LuaRuntime.hpp>
#include <Engine/World/Terrain.hpp>
#include <limits>
#include <stdexcept>
// Forces application symbols and transitive static dependencies to link.
double ReadClock(const Engine::Application &app) { return app.GetTime(); }
int main() {
    if (!Engine::Memory::Init())
        return 1;
    auto *pool = Engine::Memory::GetPoolAllocator();
    void *ptr = pool->Allocate(64, 16);
    const bool ok = ptr != nullptr;
    pool->Deallocate(ptr);
    Engine::Memory::Shutdown();
    Engine::Jobs::JobSystem jobs(1);
    int result = 0;
    jobs.Submit([&] { result = 42; }).get();
    jobs.Shutdown();
    Engine::Scripting::LuaRuntime script({});
    std::string scriptError;
    if (!script.Load("value=42", scriptError))
        return 1;
    double scriptValue = 0;
    if (!script.GetNumber("value", scriptValue) || scriptValue != 42)
        return 1;
    const auto lod = Engine::World::SelectLod({{0}, {1}}, 10000, 1, 720, 2);
    Engine::Physics3D::World world3d;
    auto body3d = world3d.AddBody({});
    world3d.Step();
    const auto pose = Engine::Animation::RestPose({});
    Engine::Physics2D::World world;
    auto body = world.Add({{0, 0, 1, 1}});
    world.Move(body, {1, 0});
    Engine::Audio::AudioSystem audio(true);
    const auto pcm = audio.Mix(48);
    audio.Shutdown();
    Engine::Render3D::Camera3D camera;
    const Engine::Frustum frustum(camera.ViewProjection());
    const auto cascades = Engine::Render3D::BuildCascades(camera, {-1, -2, -1}, 512, .6f);
    // P23-P25: Recast/Detour objects, behaviour trees and P24 lighting link
    // from the installed static library.
    Engine::Navigation::NavMesh nav;
    Engine::Navigation::TileGeometry ground;
    ground.vertices = decltype(ground.vertices){{-4, 0, -4}, {36, 0, -4}, {36, 0, 36}, {-4, 0, 36}};
    ground.indices = decltype(ground.indices){0, 2, 1, 0, 3, 2};
    const auto tile = Engine::Navigation::BuildTile(nav.GetConfig(), {0, 0}, ground);
    const bool added = tile.tile && nav.AddTile(tile.tile);
    const auto path = nav.FindPath({2, 0, 2}, {28, 0, 28});
    Engine::AI::BehaviorTree tree;
    tree.SetRoot(tree.Condition([](const Engine::AI::Blackboard &, void *) { return true; }));
    Engine::AI::BehaviorInstance brain(tree);
    Engine::AI::Blackboard blackboard;
    const bool ticked = brain.Tick(blackboard, .1f) == Engine::AI::Status::Success;
    Engine::Render3D::Lighting lighting;
    lighting.points.push_back({{0, 1, -5}, {1, 1, 1}, 1, 4});
    const auto clusters = Engine::Render3D::BuildLightClusters(camera, lighting);
    auto invalid = camera;
    invalid.verticalFov = std::numeric_limits<float>::infinity();
    bool cameraRejected = false;
    try {
        Engine::Render3D::ValidateCamera(invalid);
    } catch (const std::invalid_argument &) {
        cameraRejected = true;
    }
    const auto sky = Engine::Render3D::EvaluateSky(12);
    const bool advanced = added && path.status == Engine::Navigation::PathStatus::Complete &&
                          ticked && clusters.references > 0 && cameraRejected &&
                          sky.sunElevation > 0;
    Engine::Assets::AssetManager assets;
    Engine::Render3D::ModelData model;
    std::string error;
    const bool rejected =
        !Engine::Render3D::GltfLoader::Load(assets, "missing-model.gltf", model, error);
    return ok && advanced && result == 42 && lod == 1 && world3d.GetPose(body3d).position.y == 0 &&
                   pose.local.empty() && rejected && frustum.IntersectsSphere({}, 1) &&
                   cascades[2].farDistance > camera.nearPlane && world.Get(body)->bounds.x == 1 &&
                   pcm.size() == 96 && audio.GetLiveVoiceCount() == 0
               ? 0
               : 1;
}
