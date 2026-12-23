#include <Engine/Animation/SkeletalAnimation.hpp>
#include <Engine/Assets/AssetManager.hpp>
#include <Engine/Audio/AudioSystem.hpp>
#include <Engine/Core/Application.hpp>
#include <Engine/Memory/Memory.hpp>
#include <Engine/Physics2D/World.hpp>
#include <Engine/Physics3D/World.hpp>
#include <Engine/Render3D/Renderer3D.hpp>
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
    Engine::Assets::AssetManager assets;
    Engine::Render3D::ModelData model;
    std::string error;
    const bool rejected =
        !Engine::Render3D::GltfLoader::Load(assets, "missing-model.gltf", model, error);
    return ok && world3d.GetPose(body3d).position.y == 0 && pose.local.empty() && rejected &&
                   frustum.IntersectsSphere({}, 1) && cascades[2].farDistance > camera.nearPlane &&
                   world.Get(body)->bounds.x == 1 && pcm.size() == 96 &&
                   audio.GetLiveVoiceCount() == 0
               ? 0
               : 1;
}
