// IndexBuffer.hpp
//
// P06: RAII 32-bit index buffer.
#pragma once

#include "RenderTypes.hpp"

#include <cstdint>

namespace Engine::Render {

class RenderDevice;

class IndexBuffer {
  public:
    IndexBuffer() noexcept = default;
    ~IndexBuffer();

    IndexBuffer(const IndexBuffer &) = delete;
    IndexBuffer &operator=(const IndexBuffer &) = delete;
    IndexBuffer(IndexBuffer &&other) noexcept;
    IndexBuffer &operator=(IndexBuffer &&other) noexcept;

    bool Create(const std::uint32_t *indices, std::uint32_t count,
                BufferUsage usage = BufferUsage::Static);
    bool Update(const std::uint32_t *indices, std::uint32_t count, std::uint32_t offset = 0);
    void Destroy() noexcept;

    bool IsValid() const noexcept { return m_Handle != 0; }
    std::uint32_t GetCount() const noexcept { return m_Count; }

  private:
    friend class RenderDevice;

    std::uint32_t m_Handle = 0;
    std::uint32_t m_Count = 0;
};

} // namespace Engine::Render
