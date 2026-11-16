// VertexBuffer.hpp
//
// P06: RAII vertex buffer. Must be created and destroyed on the main thread
// while the owning Window's GL context is current.
#pragma once

#include "RenderTypes.hpp"

#include <cstddef>
#include <cstdint>

namespace Engine::Render {

class RenderDevice;

class VertexBuffer {
  public:
    VertexBuffer() noexcept = default;
    ~VertexBuffer();

    VertexBuffer(const VertexBuffer &) = delete;
    VertexBuffer &operator=(const VertexBuffer &) = delete;
    VertexBuffer(VertexBuffer &&other) noexcept;
    VertexBuffer &operator=(VertexBuffer &&other) noexcept;

    bool Create(const void *data, std::size_t size, BufferUsage usage = BufferUsage::Static);
    bool Update(const void *data, std::size_t size, std::size_t offset = 0);
    void Destroy() noexcept;

    bool IsValid() const noexcept { return m_Handle != 0; }
    std::size_t GetSize() const noexcept { return m_Size; }

  private:
    friend class RenderDevice;

    std::uint32_t m_Handle = 0;
    std::size_t m_Size = 0;
};

} // namespace Engine::Render
