// JsonAsset.hpp
//
// P07: a parsed JSON document queried by path. The vendored parser is hidden
// behind this header.
//
// ENG-P0-003 (F03/F08): the document keeps every value's kind and every
// container's exact size, so `[]`, `{}`, `false`, `null` and a missing value
// are all distinguishable. Parsing is strict: duplicate keys, trailing
// content, out-of-range numbers, and input beyond the limits below fail the
// whole parse, and a failed Parse leaves the asset invalid and empty.
//
// Paths: segments are separated by '.'. An object member is named by its key
// and an array element by its decimal index without leading zeros
// ("layers.0.data.12"). A key that itself contains '.' or '\' is written with
// a backslash escape ("a\.b" for the key "a.b"); EscapeKey() builds a segment.
// The empty path names the root value. Lookups walk the tree, so they cost
// O(depth * log(members)), never a scan of the whole document.
#pragma once

#include "Asset.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Assets {

class JsonAsset final : public Asset {
  public:
    enum class Kind { Missing, Null, Bool, Number, String, Array, Object };

    // Parse limits. The defaults match the engine-wide asset policy; callers
    // that read small user files (bindings, saves) may pass tighter limits.
    struct Limits {
        std::size_t maxDepth = 128;                        // nested arrays/objects
        std::size_t maxNodes = 512u * 1024u;               // values, including the root
        std::size_t maxDecodedBytes = 64u * 1024u * 1024u; // approximate decoded size
    };

    JsonAsset();
    ~JsonAsset() override;

    JsonAsset(const JsonAsset &) = delete;
    JsonAsset &operator=(const JsonAsset &) = delete;
    JsonAsset(JsonAsset &&) noexcept;
    JsonAsset &operator=(JsonAsset &&) noexcept;

    // Parses one JSON document. Returns false and fills error (with the line)
    // on malformed or over-limit input; the object is then invalid and empty.
    bool Parse(std::string_view text, std::string &error);
    bool Parse(std::string_view text, std::string &error, const Limits &limits);
    // Compatibility overload for the bounded flattened-map API.
    bool Parse(std::string_view text, std::string &error, std::size_t maxDecodedBytes);
    std::size_t GetMemoryBytes() const noexcept;

    bool IsValid() const noexcept;
    // True when a value of any kind (including null or an empty container)
    // exists at path.
    bool Has(std::string_view path) const noexcept;
    Kind GetKind(std::string_view path) const noexcept;
    bool IsArray(std::string_view path) const noexcept { return GetKind(path) == Kind::Array; }
    bool IsObject(std::string_view path) const noexcept { return GetKind(path) == Kind::Object; }
    // Exact element count of the array at path; zero when absent or not an array.
    std::size_t GetArraySize(std::string_view path) const noexcept;
    // Exact member count of the object at path; zero when absent or not an object.
    std::size_t GetObjectSize(std::string_view path) const noexcept;
    // Member keys of the object at path in ascending byte order (unescaped).
    std::vector<std::string> GetKeys(std::string_view path) const;

    // Typed reads return the fallback when the value is absent or of another kind.
    std::string GetString(std::string_view path, std::string fallback = {}) const;
    double GetNumber(std::string_view path, double fallback = 0.0) const;
    bool GetBool(std::string_view path, bool fallback = false) const;

    // Escapes '.' and '\' in an object key so it can be used as one path segment.
    static std::string EscapeKey(std::string_view key);

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

const char *ToString(JsonAsset::Kind kind) noexcept;

} // namespace Engine::Assets
