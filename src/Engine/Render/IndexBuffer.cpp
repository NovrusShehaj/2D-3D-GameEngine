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

// ENG-P3-001 (F10): GL_ELEMENT_ARRAY_BUFFER is vertex-array state, so binding
// it to upload changed whichever VAO happened to be bound (and with no VAO in
// a core profile it is not valid at all). Uploads now use GL_COPY_WRITE_BUFFER
// and restore its binding; RenderDevice::Draw binds the element buffer inside
// its own VAO. A failed Create keeps the previous buffer.
bool IndexBuffer::Create(const std::uint32_t *indices, std::uint32_t count, BufferUsage usage) {
    if (indices == nullptr || count == 0 ||
        static_cast<std::size_t>(count) >
            std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t)) {
        Log::Error("[render] index buffer requires non-null indices and a valid count");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] index buffer creation requires a live GL context");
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
    GLint previous = 0;
    glGetIntegerv(GL_COPY_WRITE_BUFFER, &previous); // the binding (3.1+ query name)
    glBindBuffer(GL_COPY_WRITE_BUFFER, handle);
    glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(bytes), indices, ToGlUsage(usage));
    glBindBuffer(GL_COPY_WRITE_BUFFER, static_cast<GLuint>(previous));
    if (Detail::CheckGlError("index buffer upload")) {
        glDeleteBuffers(1, &handle);
        Detail::RemoveResource(Detail::ResourceKind::Buffer);
        return false;
    }

    Destroy();
    m_Handle = handle;
    m_Count = count;
    return true;
}

bool IndexBuffer::Update(const std::uint32_t *indices, std::uint32_t count, std::uint32_t offset) {
    if (m_Handle == 0 || indices == nullptr || count == 0 || offset > m_Count ||
        count > m_Count - offset) {
        Log::Error("[render] index buffer update rejected (invalid range)");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] index buffer update requires a live GL context");
        return false;
    }
    Detail::ClearGlErrors();
    GLint previous = 0;
    glGetIntegerv(GL_COPY_WRITE_BUFFER, &previous); // the binding (3.1+ query name)
    glBindBuffer(GL_COPY_WRITE_BUFFER, m_Handle);
    const std::size_t byteOffset = static_cast<std::size_t>(offset) * sizeof(std::uint32_t);
    const std::size_t byteSize = static_cast<std::size_t>(count) * sizeof(std::uint32_t);
    glBufferSubData(GL_COPY_WRITE_BUFFER, static_cast<GLintptr>(byteOffset),
                    static_cast<GLsizeiptr>(byteSize), indices);
    glBindBuffer(GL_COPY_WRITE_BUFFER, static_cast<GLuint>(previous));
    return !Detail::CheckGlError("index buffer update");
}

void IndexBuffer::Destroy() noexcept {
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
    m_Count = 0;
}

} // namespace Engine::Render
