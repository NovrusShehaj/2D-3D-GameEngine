#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Assets {
struct ManifestEntry {
    std::string id, path, sha256;
    bool required = true;
    std::vector<std::string> dependencies;
};

// An immutable-by-interface, validated product asset inventory.
class Manifest {
  public:
    static bool Load(const std::filesystem::path &manifestFile,
                     const std::filesystem::path &productRoot, Manifest &out, std::string &error);
    const std::vector<ManifestEntry> &Entries() const noexcept { return entries_; }
    const std::filesystem::path &Root() const noexcept { return root_; }
    const ManifestEntry *Find(std::string_view id) const noexcept;
    bool Resolve(std::string_view id, std::filesystem::path &resolved, std::string &error) const;
    bool ReadVerified(std::string_view id, std::vector<unsigned char> &bytes, std::string &error,
                      std::size_t maxBytes = 64u * 1024u * 1024u) const;
    bool DependencyOrder(std::vector<std::string> &order, std::string &error) const;

  private:
    bool ReadEntry(std::string_view id, std::filesystem::path &resolved, std::string &bytes,
                   std::string &error, std::size_t maxBytes) const;
    std::filesystem::path root_;
    std::vector<ManifestEntry> entries_;
};
} // namespace Engine::Assets
