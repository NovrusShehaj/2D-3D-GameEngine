#include <Engine/Audio/AudioSystem.hpp>
#include <Engine/Core/Application.hpp>
#include <Engine/Memory/Memory.hpp>
#include <Engine/Physics2D/World.hpp>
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
    Engine::Physics2D::World world;
    auto body = world.Add({{0, 0, 1, 1}});
    world.Move(body, {1, 0});
    Engine::Audio::AudioSystem audio(true);
    const auto pcm = audio.Mix(48);
    audio.Shutdown();
    return ok && world.Get(body)->bounds.x == 1 && pcm.size() == 96 &&
                   audio.GetLiveVoiceCount() == 0
               ? 0
               : 1;
}
