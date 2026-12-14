// RenderDevice.hpp
//
// P06: OpenGL 3.3 device state, draw submission, and diagnostics. The public
// API exposes no GL types. One device belongs to one live Window/context and
// must outlive every resource created while it is current.
//
// ENG-P1-007 (F10): GPU objects must be released while their context is live.
// Members of a derived Application satisfy this automatically (the window is
// destroyed by ~Application, after derived members). No engine GL wrapper
// calls GL without a live context: creation fails and a late release is
// skipped and counted (GetOrphanedReleaseCount).
#pragma once

#include "Engine/Math/Mat4.hpp"
#include "RenderTypes.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace Engine {

class Window;

} // namespace Engine

namespace Engine::Render {

class IndexBuffer;
class Shader;
class Texture2D;
class VertexBuffer;

class RenderDevice {
  public:
    explicit RenderDevice(Window &window);
    ~RenderDevice();

    RenderDevice(const RenderDevice &) = delete;
    RenderDevice &operator=(const RenderDevice &) = delete;

    bool IsValid() const noexcept;

    // Renderer/version string for logs and image-test evidence.
    std::string GetRendererInfo() const;

    void SetViewport(int x, int y, int width, int height) noexcept;
    void Clear(Color color, bool clearDepth = true) noexcept;

    void SetDepthTest(bool enabled) noexcept;
    void SetDepthWrite(bool enabled) noexcept;
    void SetBlend(bool enabled) noexcept;
    void SetBlendMode(BlendMode mode) noexcept;
    void SetScissor(bool enabled, int x, int y, int width, int height) noexcept;

    void BindTexture(const Texture2D &texture, std::uint32_t unit = 0) noexcept;

    void SetUniformInt(const Shader &shader, const char *name, int value) noexcept;
    void SetUniformFloat(const Shader &shader, const char *name, float value) noexcept;
    void SetUniformVec4(const Shader &shader, const char *name, Color value) noexcept;
    void SetUniformMat4(const Shader &shader, const char *name, const Mat4 &value) noexcept;

    void Draw(const VertexBuffer &vertices, const VertexLayout &layout, const Shader &shader,
              PrimitiveType primitive, std::uint32_t count,
              const IndexBuffer *indices = nullptr) noexcept;

    // Reads RGBA8 pixels from the currently bound framebuffer, bottom-up.
    bool ReadPixels(int x, int y, int width, int height, std::vector<unsigned char> &rgba) const;

    std::uint64_t GetDrawCallCount() const noexcept { return m_DrawCalls; }
    // Vertex attribute locations enabled in the device's vertex array by the
    // last Draw (bit n = location n). Exactly the last layout's locations.
    std::uint32_t GetEnabledAttributeMask() const noexcept { return m_EnabledAttributes; }
    std::uint64_t GetStateChangeCount() const noexcept { return m_StateChanges; }
    std::uint64_t GetErrorCount() const noexcept { return m_ErrorCount; }
    void ResetCounters() noexcept;

    // Process-wide count across shaders, buffers, textures, framebuffers,
    // renderbuffers, and vertex arrays. Zero after all resources are destroyed.
    static std::uint64_t GetLiveResourceCount() noexcept;
    // ENG-P1-007: process-wide count of GPU objects released after their GL
    // context was destroyed. Their GL deletes are skipped (no GL call is ever
    // made without a live context), so this stays zero when every GPU object
    // is released before the window, as Application's teardown order ensures
    // for members of the derived application.
    static std::uint64_t GetOrphanedReleaseCount() noexcept;

  private:
    Window *m_Window = nullptr;
    std::uint32_t m_VertexArray = 0;
    std::uint32_t m_EnabledAttributes = 0;
    bool m_DepthTest = false;
    bool m_DepthWrite = true;
    BlendMode m_BlendMode = BlendMode::None;
    bool m_Scissor = false;
    int m_ViewportX = 0;
    int m_ViewportY = 0;
    int m_ViewportWidth = 0;
    int m_ViewportHeight = 0;
    int m_ScissorX = 0;
    int m_ScissorY = 0;
    int m_ScissorWidth = 0;
    int m_ScissorHeight = 0;
    std::uint64_t m_DrawCalls = 0;
    std::uint64_t m_StateChanges = 0;
    std::uint64_t m_ErrorCount = 0;
};

} // namespace Engine::Render
