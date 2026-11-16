// IndexBuffer.cpp
// P06: RAII GL_ELEMENT_ARRAY_BUFFER creation with error containment.
#include "Engine/Render/IndexBuffer.hpp"

#include "Engine/Core/Log.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

#include <limits>

namespace Engine::Render {
namespace {
GLenum ToGlUsage(BufferUsage usage) noexcept {
    return usage == BufferUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
}
} // namespace

IndexBuffer::~IndexBuffer() { Destroy(); }

IndexBuffer::IndexBuffer(IndexBuffer &&other) noexcept
    : m_Handle(other.m_Handle), m_Count(other.m_Count) {
    other.m_Handle = 0;
    other.m_Count = 0;
}

IndexBuffer &IndexBuffer::operator=(IndexBuffer &&other) noexcept {
    if (this != &other) {
        Destroy();
        m_Handle = other.m_Handle;
        m_Count = other.m_Count;
        other.m_Handle = 0;
        other.m_Count = 0;
    }
    return *this;
}

bool IndexBuffer::Create(const std::uint32_t *indices, std::uint32_t count, BufferUsage usage) {
    Destroy();
    if (indices == nullptr || count == 0 ||
        static_cast<std::size_t>(count) >
            std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t)) {
        Log::Error("[render] index buffer requires non-null indices and a valid count");
        return false;
    }

    Detail::ClearGlErrors();
    GLuint handle = 0;
    glGenBuffers(1, &handle);
    if (handle == 0) {
        Log::Error("[render] index buffer allocation failed");
        return false;
    }
    Detail::AddResource(Detail::ResourceKind::Buffer);

    const std::size_t bytes = static_cast<std::size_t>(count) * sizeof(std::uint32_t);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, handle);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), indices,
                 ToGlUsage(usage));
    if (Detail::CheckGlError("index buffer upload")) {
        glDeleteBuffers(1, &handle);
        Detail::RemoveResource(Detail::ResourceKind::Buffer);
        return false;
    }

    m_Handle = handle;
    m_Count = count;
    return true;
}

void IndexBuffer::Destroy() noexcept {
    if (m_Handle != 0) {
        GLuint handle = m_Handle;
        glDeleteBuffers(1, &handle);
        m_Handle = 0;
        Detail::RemoveResource(Detail::ResourceKind::Buffer);
    }
    m_Count = 0;
}

} // namespace Engine::Render
