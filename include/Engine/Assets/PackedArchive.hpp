#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace Engine::Assets {
struct CookInput {
    std::string name, source;
};
struct PackedEntry {
    std::string name;
    std::uint64_t offset = 0, size = 0, checksum = 0;
};
// Deterministic, versioned little-endian archive; names and ranges validated.
// Each Read opens an independent stream, so immutable readers are thread-safe.
class PackedArchive {
  public:
    explicit PackedArchive(std::filesystem::path path);
    const std::vector<PackedEntry> &GetEntries() const;
    std::vector<unsigned char> Read(const std::string &name,
                                    std::size_t maxBytes = 64u * 1024u * 1024u) const;
    std::uint64_t GetSize() const;
    static void
    CookGenerated(const std::filesystem::path &output, std::vector<std::string> names,
                  const std::function<std::vector<unsigned char>(const std::string &)> &generate);
    static void Cook(const std::filesystem::path &assetRoot, std::vector<CookInput> inputs,
                     const std::filesystem::path &output);

  private:
    struct Impl;
    std::shared_ptr<const Impl> m_Impl;
};
} // namespace Engine::Assets
