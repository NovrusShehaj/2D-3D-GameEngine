#include "Engine/World/DeltaStore.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>

namespace Engine::World {
std::int64_t ChunkCoordinate(std::int64_t coordinate, std::int64_t size) {
    if (size <= 0)
        throw std::invalid_argument("chunk size must be positive");
    return coordinate / size - (coordinate % size < 0 ? 1 : 0);
}

std::string DeltaStore::Key(std::int64_t x, std::int64_t z) {
    return "edit." + std::to_string(x) + "." + std::to_string(z);
}

bool DeltaStore::Open(const std::filesystem::path &path, const ChunkBase &base,
                      std::string &error) {
    m_Ready = false;
    if (base.algorithm <= 0 || base.revision < 0 || base.hash.size() != 64 ||
        !std::all_of(base.hash.begin(), base.hash.end(),
                     [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); })) {
        error = "invalid chunk generator identity";
        return false;
    }
    Gameplay::SaveData candidate;
    const auto read = Gameplay::SaveFile::Read(path, candidate);
    if (read.status == Gameplay::SaveStatus::NotFound) {
        candidate.SetInt("algorithm", base.algorithm);
        candidate.SetInt("seed", base.seed);
        candidate.SetInt("baseRevision", base.revision);
        candidate.SetString("baseHash", base.hash);
        candidate.SetInt("transaction", 0);
    } else if (!read.Ok() || read.fromBackup) {
        error = "chunk store requires explicit recovery: " + read.error;
        return false;
    }
    using Type = Gameplay::SaveData::Type;
    if (!candidate.Has("algorithm", Type::Int) || !candidate.Has("seed", Type::Int) ||
        !candidate.Has("baseRevision", Type::Int) || !candidate.Has("baseHash", Type::String) ||
        !candidate.Has("transaction", Type::Int) || candidate.GetInt("transaction") < 0 ||
        candidate.GetInt("algorithm") != base.algorithm || candidate.GetInt("seed") != base.seed ||
        candidate.GetInt("baseRevision") != base.revision ||
        candidate.GetString("baseHash") != base.hash) {
        error = "chunk base mismatch: explicit migration required";
        return false;
    }
    m_Path = path;
    m_Data = std::move(candidate);
    m_Ready = true;
    error.clear();
    return true;
}

bool DeltaStore::Apply(const std::vector<ChunkEdit> &edits, std::string &error) {
    if (!m_Ready || edits.empty() || edits.size() > 4096 ||
        Revision() == std::numeric_limits<std::int64_t>::max()) {
        error = "invalid edit batch or store not ready";
        return false;
    }
    auto candidate = m_Data;
    std::set<std::string> unique;
    for (const auto &edit : edits) {
        const auto key = Key(edit.x, edit.z);
        if (!unique.insert(key).second) {
            error = "duplicate edit in batch";
            return false;
        }
        if (edit.value)
            candidate.SetInt(key, *edit.value);
        else
            candidate.Remove(key);
    }
    if (candidate.GetSize() > 65536) {
        error = "chunk edit limit exceeded";
        return false;
    }
    candidate.SetInt("transaction", Revision() + 1);
    if (!Gameplay::SaveFile::Write(m_Path, candidate, error)) {
        // Rename may already have occurred if final directory sync failed;
        // refuse further writes until caller explicitly reopens.
        m_Ready = false;
        return false;
    }
    m_Data = std::move(candidate);
    return true;
}
std::optional<std::int64_t> DeltaStore::Get(std::int64_t x, std::int64_t z) const {
    const auto key = Key(x, z);
    if (!m_Ready || !m_Data.Has(key, Gameplay::SaveData::Type::Int))
        return std::nullopt;
    return m_Data.GetInt(key);
}
} // namespace Engine::World
