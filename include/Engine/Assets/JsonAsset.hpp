// JsonAsset.hpp
//
// P07: parsed JSON flattened to dotted scalar paths. The vendored parser is
// hidden behind this header.
#pragma once

#include "Asset.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

namespace Engine::Assets {

class JsonAsset final : public Asset {
  public:
    JsonAsset();
    ~JsonAsset() override;

    JsonAsset(const JsonAsset &) = delete;
    JsonAsset &operator=(const JsonAsset &) = delete;
    JsonAsset(JsonAsset &&) noexcept;
    JsonAsset &operator=(JsonAsset &&) noexcept;

    // Parses one JSON document. Returns false and fills error on malformed
    // input; the object remains invalid.
    bool Parse(std::string_view text, std::string &error,
               std::size_t maxDecodedBytes = 64u * 1024u * 1024u);
    std::size_t GetMemoryBytes() const noexcept;

    bool IsValid() const noexcept;
    // True when any JSON value exists at path, including null and empty
    // containers (an empty object or array has no scalar descendants).
    bool Has(std::string_view path) const noexcept;
    // True when path names a JSON array. An empty array is still an array, so
    // this distinguishes "present but empty" from "not an array at all".
    bool IsArray(std::string_view path) const noexcept;
    // Number of indexed elements at path (contiguous array keys flattened as
    // path.0, path.1, ...). Returns zero when absent/not an array.
    std::size_t GetArraySize(std::string_view path) const noexcept;

    std::string GetString(std::string_view path, std::string fallback = {}) const;
    double GetNumber(std::string_view path, double fallback = 0.0) const;
    bool GetBool(std::string_view path, bool fallback = false) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

} // namespace Engine::Assets
