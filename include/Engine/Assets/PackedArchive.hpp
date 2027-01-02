#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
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
// Read() throws this when an entry is missing, exceeds the requested byte
// budget or fails its checksum: content validation failures are permanent for
// an immutable archive. File I/O failures remain plain std::runtime_error.
class PackedArchiveContentError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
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
    // Verify every payload checksum using a bounded buffer and one file stream.
    void VerifyAll() const;
    // The validation pass follows input order; the publication pass follows
    // canonical archive order. A generator must return the same bytes in both.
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
