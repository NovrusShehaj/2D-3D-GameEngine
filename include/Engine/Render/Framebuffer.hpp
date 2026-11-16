// Framebuffer.hpp
//
// P06: RGBA8 colour + depth framebuffer used by image tests. Bind() selects the
// framebuffer; set the viewport through RenderDevice. Unbind() returns to the
// default target.
#pragma once

#include <cstdint>
#include <vector>

namespace Engine::Render {

class Framebuffer {
  public:
    Framebuffer() noexcept = default;
    ~Framebuffer();

    Framebuffer(const Framebuffer &) = delete;
    Framebuffer &operator=(const Framebuffer &) = delete;
    Framebuffer(Framebuffer &&other) noexcept;
    Framebuffer &operator=(Framebuffer &&other) noexcept;

    bool Create(int width, int height);
    void Destroy() noexcept;

    bool IsValid() const noexcept { return m_Framebuffer != 0; }
    int GetWidth() const noexcept { return m_Width; }
    int GetHeight() const noexcept { return m_Height; }

    void Bind() const noexcept;
    static void Unbind() noexcept;

    // Reads the RGBA8 colour attachment bottom-up (OpenGL row order).
    bool ReadPixels(std::vector<unsigned char> &rgba) const;

  private:
    std::uint32_t m_Framebuffer = 0;
    std::uint32_t m_ColorTexture = 0;
    std::uint32_t m_DepthBuffer = 0;
    int m_Width = 0;
    int m_Height = 0;
};

} // namespace Engine::Render
