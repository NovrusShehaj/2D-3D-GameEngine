// Asset.hpp
//
// P07: common metadata for loaded and placeholder assets.
#pragma once

#include <string>
#include <utility>

namespace Engine::Assets {

class AssetManager;

class Asset {
  public:
    virtual ~Asset() = default;

    Asset(const Asset &) = delete;
    Asset &operator=(const Asset &) = delete;
    Asset(Asset &&) noexcept = default;
    Asset &operator=(Asset &&) noexcept = default;

    bool IsPlaceholder() const noexcept { return m_Placeholder; }
    const std::string &GetError() const noexcept { return m_Error; }
    const std::string &GetSourcePath() const noexcept { return m_SourcePath; }

  protected:
    Asset() = default;
    friend class AssetManager;

    void MarkLoaded(std::string sourcePath) {
        m_SourcePath = std::move(sourcePath);
        m_Error.clear();
        m_Placeholder = false;
    }

    void MarkPlaceholder(std::string sourcePath, std::string error) {
        m_SourcePath = std::move(sourcePath);
        m_Error = std::move(error);
        m_Placeholder = true;
    }

  private:
    std::string m_SourcePath;
    std::string m_Error;
    bool m_Placeholder = false;
};

} // namespace Engine::Assets
