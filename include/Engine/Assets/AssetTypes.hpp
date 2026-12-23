// AssetTypes.hpp
//
// P07: concrete asset payloads. TextureAsset owns the GPU texture; AssetManager
// must release it before the render device and window.
#pragma once

#include "Asset.hpp"
#include "Engine/Render/Texture2D.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Engine::Render3D {
class Model;
struct ModelData;
} // namespace Engine::Render3D

namespace Engine::Assets {
class AsyncAssetLoader;

class ModelAsset final : public Asset {
  public:
    const std::shared_ptr<Render3D::Model> &GetModel() const { return m_Model; }
    const std::shared_ptr<const Render3D::ModelData> &GetData() const { return m_Data; }

  private:
    friend class AssetManager;
    std::shared_ptr<Render3D::Model> m_Model;
    std::shared_ptr<const Render3D::ModelData> m_Data;
};

class TextureAsset final : public Asset {
  public:
    TextureAsset() = default;
    TextureAsset(const TextureAsset &) = delete;
    TextureAsset &operator=(const TextureAsset &) = delete;
    TextureAsset(TextureAsset &&) noexcept = default;
    TextureAsset &operator=(TextureAsset &&) noexcept = default;

    const Render::Texture2D &GetTexture() const noexcept { return m_Texture; }
    int GetWidth() const noexcept { return m_Width; }
    int GetHeight() const noexcept { return m_Height; }
    int GetChannels() const noexcept { return m_Channels; }

  private:
    friend class AssetManager;
    Render::Texture2D m_Texture;
    int m_Width = 0;
    int m_Height = 0;
    int m_Channels = 0;
};

// Compressed source retained independently by active voices; no audio device required.
class AudioAsset final : public Asset {
  public:
    std::shared_ptr<const std::vector<unsigned char>> GetEncodedData() const { return m_Data; }
    std::uint32_t GetChannels() const noexcept { return m_Channels; }
    std::uint32_t GetSampleRate() const noexcept { return m_SampleRate; }

  private:
    friend class AssetManager;
    std::shared_ptr<const std::vector<unsigned char>> m_Data;
    std::uint32_t m_Channels = 0, m_SampleRate = 0;
};

class TextAsset final : public Asset {
  public:
    TextAsset() = default;
    TextAsset(const TextAsset &) = delete;
    TextAsset &operator=(const TextAsset &) = delete;
    TextAsset(TextAsset &&) noexcept = default;
    TextAsset &operator=(TextAsset &&) noexcept = default;

    const std::string &GetText() const noexcept { return m_Text; }
    std::size_t GetSize() const noexcept { return m_Text.size(); }

  private:
    friend class AssetManager;
    std::string m_Text;
};

} // namespace Engine::Assets
