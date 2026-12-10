// Texture2D.hpp
//
// P06: RAII 2D texture. Upload is tightly packed rows in the requested format.
#pragma once

#include "RenderTypes.hpp"

#include <cstdint>

namespace Engine::Render {

class RenderDevice;

class Texture2D {
  public:
    Texture2D() noexcept = default;
    ~Texture2D();

    Texture2D(const Texture2D &) = delete;
    Texture2D &operator=(const Texture2D &) = delete;
    Texture2D(Texture2D &&other) noexcept;
    Texture2D &operator=(Texture2D &&other) noexcept;

    bool Create(const TextureDesc &desc);
    void Destroy() noexcept;

    bool IsValid() const noexcept { return m_Handle != 0; }
    int GetWidth() const noexcept { return m_Width; }
    int GetHeight() const noexcept { return m_Height; }
    TextureFormat GetFormat() const noexcept { return m_Format; }
    TextureFilter GetFilter() const noexcept { return m_Filter; }

    void SetFilter(TextureFilter filter) noexcept;
    void SetWrap(TextureWrap wrap) noexcept;

  private:
    friend class RenderDevice;

    std::uint32_t m_Handle = 0;
    int m_Width = 0;
    int m_Height = 0;
    TextureFormat m_Format = TextureFormat::RGBA8;
    TextureFilter m_Filter = TextureFilter::Nearest;
    TextureWrap m_Wrap = TextureWrap::ClampToEdge;
};

} // namespace Engine::Render
