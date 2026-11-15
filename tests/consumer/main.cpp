#include <Engine/Core/Application.hpp>
#include <Engine/Memory/Memory.hpp>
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
    return ok ? 0 : 1;
}
