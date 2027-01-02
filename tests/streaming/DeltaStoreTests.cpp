#include "../../src/Engine/Gameplay/AtomicFileDetail.hpp"
#include "Engine/Jobs/JobSystem.hpp"
#include "Engine/World/DeltaStore.hpp"

#include <chrono>
#include <iostream>

using namespace Engine::World;
using Engine::GameplayDetail::AtomicWriteStage;
AtomicWriteStage failureStage;
bool Fail(AtomicWriteStage stage, bool &crash) noexcept {
    crash = true;
    return stage == failureStage;
}
int main() {
    if (ChunkCoordinate(-1, 32) != -1 || ChunkCoordinate(-32, 32) != -1 ||
        ChunkCoordinate(-33, 32) != -2 || ChunkCoordinate(32, 32) != 1)
        return 1;
    const auto root = std::filesystem::temp_directory_path() /
                      ("engine-delta-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(root);
    std::string error;
    ChunkBase base{1, -42, 7, std::string(64, 'a')};
    DeltaStore a, b, reopened;
    std::vector<ChunkEdit> edits{{1, -1, 42}, {-5, 2, 7}};
    if (!a.Open(root / "a", base, error) || !b.Open(root / "b", base, error) ||
        !a.Apply(edits, error) || !b.Apply({edits[1], edits[0]}, error) ||
        !reopened.Open(root / "a", base, error) || reopened.Get(1, -1) != 42 ||
        reopened.Revision() != 1)
        return 2;
    std::string left, right;
    if (!Engine::Gameplay::ReadFile(root / "a", left, error) ||
        !Engine::Gameplay::ReadFile(root / "b", right, error) || left != right ||
        reopened.Apply({edits[0], edits[0]}, error) || reopened.Revision() != 1 ||
        !reopened.Apply({{1, -1, std::nullopt}}, error) || reopened.Get(1, -1))
        return 3;
    if (!a.Open(root / "a", base, error) || a.Get(1, -1) || a.Revision() != 2)
        return 4;
    for (auto stage : {AtomicWriteStage::TempShortWrite, AtomicWriteStage::TempWritten,
                       AtomicWriteStage::BackupStaged, AtomicWriteStage::BackupWritten,
                       AtomicWriteStage::DirectorySync}) {
        const auto path = root / ("fault-" + std::to_string(static_cast<int>(stage)));
        DeltaStore store, restart;
        if (!store.Open(path, base, error) || !store.Apply({{1, 1, 1}}, error))
            return 8;
        failureStage = stage;
        Engine::GameplayDetail::atomicWriteFailureHook = Fail;
        const bool passed = store.Apply({{1, 1, 2}, {2, 2, 3}}, error);
        Engine::GameplayDetail::atomicWriteFailureHook = nullptr;
        if (passed || store.Apply(edits, error) || !restart.Open(path, base, error))
            return 9;
        const bool committed = stage == AtomicWriteStage::DirectorySync;
        if (restart.Get(1, 1) != (committed ? 2 : 1) ||
            restart.Get(2, 2).has_value() != committed || restart.Revision() != (committed ? 2 : 1))
            return 10;
    }
    ++base.revision;
    if (a.Open(root / "a", base, error) || a.Apply(edits, error))
        return 5;
    std::filesystem::remove_all(root);
    Engine::Jobs::JobSystem pool(1, 1);
    std::promise<void> release, entered;
    auto gate = release.get_future();
    auto started = entered.get_future();
    auto first = pool.Submit([&] {
        entered.set_value();
        gate.wait();
    });
    started.wait();
    auto queued = pool.TrySubmit([] {}, Engine::Jobs::Priority::High);
    auto refused = pool.TrySubmit([] {});
    release.set_value();
    pool.Shutdown();
    if (!queued.valid() || refused.valid() || pool.TrySubmit([] {}).valid())
        return 6;
    first.get();
    queued.get();
    std::cout << "signed floor, canonical restart, duplicate rollback, base mismatch, bounded "
                 "admission passed\n";
}
