// JsonAsset.hpp
//
// P07: parsed JSON flattened to dotted scalar paths. The vendored parser is
// hidden behind this header.
#pragma once

#include "Asset.hpp"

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
    bool Parse(std::string_view text, std::string &error);

    bool IsValid() const noexcept;
    bool Has(std::string_view path) const noexcept;

    std::string GetString(std::string_view path, std::string fallback = {}) const;
    double GetNumber(std::string_view path, double fallback = 0.0) const;
    bool GetBool(std::string_view path, bool fallback = false) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};

} // namespace Engine::Assets
