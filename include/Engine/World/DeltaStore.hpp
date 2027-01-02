#pragma once

#include "Engine/Gameplay/SaveGame.hpp"

#include <optional>
#include <vector>

namespace Engine::World {
// Integer world coordinates use floor division, not truncation toward zero.
std::int64_t ChunkCoordinate(std::int64_t coordinate, std::int64_t size);

// Caller supplies immutable generator identity and canonical base digest.
// Single owner thread/process per path; no automatic upgrade or rebase.
struct ChunkBase {
    std::int64_t algorithm, seed, revision;
    std::string hash;
};
struct ChunkEdit {
    std::int64_t x, z;
    std::optional<std::int64_t> value; // absence removes an override
};

class DeltaStore {
  public:
    bool Open(const std::filesystem::path &path, const ChunkBase &base, std::string &error);
    bool Apply(const std::vector<ChunkEdit> &edits, std::string &error);
    std::optional<std::int64_t> Get(std::int64_t x, std::int64_t z) const;
    std::int64_t Revision() const noexcept { return m_Data.GetInt("transaction"); }

  private:
    static std::string Key(std::int64_t x, std::int64_t z);
    std::filesystem::path m_Path;
    Gameplay::SaveData m_Data;
    bool m_Ready = false;
};
} // namespace Engine::World
