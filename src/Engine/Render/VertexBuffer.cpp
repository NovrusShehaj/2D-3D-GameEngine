// VertexBuffer.cpp
// P06: RAII GL_ARRAY_BUFFER creation with error containment.
#include "Engine/Render/VertexBuffer.hpp"

#include "Engine/Core/Log.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

#include <utility>

namespace Engine::Render {
namespace {
GLenum ToGlUsage(BufferUsage usage) noexcept {
    return usage == BufferUsage::Dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
}
} // namespace

VertexBuffer::~VertexBuffer() { Destroy(); }

VertexBuffer::VertexBuffer(VertexBuffer &&other) noexcept
    : m_Handle(other.m_Handle), m_Size(other.m_Size) {
    other.m_Handle = 0;
    other.m_Size = 0;
}

VertexBuffer &VertexBuffer::operator=(VertexBuffer &&other) noexcept {
    if (this != &other) {
        Destroy();
        m_Handle = other.m_Handle;
        m_Size = other.m_Size;
        other.m_Handle = 0;
        other.m_Size = 0;
    }
    return *this;
}

bool VertexBuffer::Create(const void *data, std::size_t size, BufferUsage usage) {
    Destroy();
    if (data == nullptr || size == 0) {
        Log::Error("[render] vertex buffer requires non-null data and a positive size");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] vertex buffer creation requires a live GL context");
        return false;
    }

    Detail::ClearGlErrors();
    GLuint handle = 0;
    glGenBuffers(1, &handle);
    if (handle == 0) {
        Log::Error("[render] vertex buffer allocation failed");
        return false;
    }
    Detail::AddResource(Detail::ResourceKind::Buffer);

    glBindBuffer(GL_ARRAY_BUFFER, handle);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(size), data, ToGlUsage(usage));
    if (Detail::CheckGlError("vertex buffer upload")) {
        glDeleteBuffers(1, &handle);
        Detail::RemoveResource(Detail::ResourceKind::Buffer);
        return false;
    }

    m_Handle = handle;
    m_Size = size;
    return true;
}

bool VertexBuffer::Update(const void *data, std::size_t size, std::size_t offset) {
    if (m_Handle == 0 || data == nullptr || size == 0 || offset > m_Size ||
        size > m_Size - offset) {
        Log::Error("[render] vertex buffer update rejected (invalid range)");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] vertex buffer update requires a live GL context");
        return false;
    }
    Detail::ClearGlErrors();
    glBindBuffer(GL_ARRAY_BUFFER, m_Handle);
    glBufferSubData(GL_ARRAY_BUFFER, static_cast<GLintptr>(offset), static_cast<GLsizeiptr>(size),
                    data);
    return !Detail::CheckGlError("vertex buffer update");
}

void VertexBuffer::Destroy() noexcept {
    if (m_Handle != 0) {
        GLuint handle = m_Handle;
        if (Detail::IsContextLive()) {
            glDeleteBuffers(1, &handle);
        } else {
            Detail::NoteOrphanedRelease();
        }
        m_Handle = 0;
        Detail::RemoveResource(Detail::ResourceKind::Buffer);
    }
    m_Size = 0;
}

} // namespace Engine::Render
