// RenderDevice.cpp
// P06: GL 3.3 state, draw submission, counters, and contained error reporting.
#include "Engine/Render/RenderDevice.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Platform/Window.hpp"
#include "Engine/Render/IndexBuffer.hpp"
#include "Engine/Render/Shader.hpp"
#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render/VertexBuffer.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

#include <climits>
#include <cstdint>
#include <string>
#include <utility>

namespace Engine::Render {
namespace {

GLenum ToGlPrimitive(PrimitiveType primitive) noexcept {
    return primitive == PrimitiveType::Lines ? GL_LINES : GL_TRIANGLES;
}

} // namespace

RenderDevice::RenderDevice(Window &window) : m_Window(&window) {
    if (!window.HasOpenGLContext()) {
        Log::Error("[render] RenderDevice requires a Window with an OpenGL context");
        return;
    }

    Detail::ClearGlErrors();
    glGenVertexArrays(1, &m_VertexArray);
    if (m_VertexArray == 0) {
        Log::Error("[render] RenderDevice vertex-array allocation failed");
        return;
    }
    Detail::AddResource(Detail::ResourceKind::VertexArray);

    glBindVertexArray(m_VertexArray);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glBindVertexArray(0);

    if (Detail::CheckGlError("render device create")) {
        GLuint handle = m_VertexArray;
        glDeleteVertexArrays(1, &handle);
        m_VertexArray = 0;
        Detail::RemoveResource(Detail::ResourceKind::VertexArray);
    }
}

RenderDevice::~RenderDevice() {
    if (m_VertexArray != 0) {
        GLuint handle = m_VertexArray;
        // ENG-P1-007 (F10): never call GL once the context is gone.
        if (Detail::IsContextLive()) {
            glDeleteVertexArrays(1, &handle);
        } else {
            Detail::NoteOrphanedRelease();
        }
        m_VertexArray = 0;
        Detail::RemoveResource(Detail::ResourceKind::VertexArray);
    }
}

bool RenderDevice::IsValid() const noexcept {
    return m_VertexArray != 0 && m_Window != nullptr && m_Window->HasOpenGLContext() &&
           Detail::IsContextLive();
}

std::string RenderDevice::GetRendererInfo() const {
    if (!Detail::IsContextLive()) {
        return "unavailable";
    }
    const GLubyte *renderer = glGetString(GL_RENDERER);
    const GLubyte *version = glGetString(GL_VERSION);
    if (renderer == nullptr) {
        return "unavailable";
    }
    std::string result(reinterpret_cast<const char *>(renderer));
    if (version != nullptr) {
        result += " (";
        result += reinterpret_cast<const char *>(version);
        result += ')';
    }
    return result;
}

void RenderDevice::SetViewport(int x, int y, int width, int height) noexcept {
    if (!IsValid()) {
        return;
    }
    if (x == m_ViewportX && y == m_ViewportY && width == m_ViewportWidth &&
        height == m_ViewportHeight) {
        return;
    }
    m_ViewportX = x;
    m_ViewportY = y;
    m_ViewportWidth = width;
    m_ViewportHeight = height;
    glViewport(x, y, width, height);
    ++m_StateChanges;
}

void RenderDevice::Clear(Color color, bool clearDepth) noexcept {
    if (!IsValid()) {
        return;
    }
    glClearColor(color.r, color.g, color.b, color.a);
    GLbitfield bits = GL_COLOR_BUFFER_BIT;
    if (clearDepth) {
        bits |= GL_DEPTH_BUFFER_BIT;
    }
    glClear(bits);
}

void RenderDevice::SetDepthTest(bool enabled) noexcept {
    if (!IsValid() || m_DepthTest == enabled) {
        return;
    }
    m_DepthTest = enabled;
    if (enabled) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    ++m_StateChanges;
}

void RenderDevice::SetDepthWrite(bool enabled) noexcept {
    if (!IsValid() || m_DepthWrite == enabled) {
        return;
    }
    m_DepthWrite = enabled;
    glDepthMask(enabled ? GL_TRUE : GL_FALSE);
    ++m_StateChanges;
}

void RenderDevice::SetBlend(bool enabled) noexcept {
    SetBlendMode(enabled ? BlendMode::Alpha : BlendMode::None);
}

void RenderDevice::SetBlendMode(BlendMode mode) noexcept {
    if (!IsValid() || m_BlendMode == mode) {
        return;
    }
    m_BlendMode = mode;
    if (mode == BlendMode::None) {
        glDisable(GL_BLEND);
    } else {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, mode == BlendMode::Additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    }
    ++m_StateChanges;
}

void RenderDevice::SetScissor(bool enabled, int x, int y, int width, int height) noexcept {
    if (!IsValid()) {
        return;
    }
    const bool rectChanged =
        x != m_ScissorX || y != m_ScissorY || width != m_ScissorWidth || height != m_ScissorHeight;
    if (m_Scissor != enabled || (enabled && rectChanged)) {
        m_Scissor = enabled;
        m_ScissorX = x;
        m_ScissorY = y;
        m_ScissorWidth = width;
        m_ScissorHeight = height;
        ++m_StateChanges;
    }
    if (enabled) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(x, y, width, height);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
}

void RenderDevice::BindTexture(const Texture2D &texture, std::uint32_t unit) noexcept {
    if (!IsValid() || !texture.IsValid()) {
        return;
    }
    if (unit >= 32) {
        Log::Error("[render] texture unit ", unit, " is out of range");
        ++m_ErrorCount;
        return;
    }
    glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
    glBindTexture(GL_TEXTURE_2D, texture.m_Handle);
    if (Detail::CheckGlError("texture bind")) {
        ++m_ErrorCount;
    }
}

void RenderDevice::SetUniformInt(const Shader &shader, const char *name, int value) noexcept {
    if (!IsValid() || !shader.IsValid() || name == nullptr) {
        return;
    }
    glUseProgram(shader.m_Program);
    const GLint location = glGetUniformLocation(shader.m_Program, name);
    if (location >= 0) {
        glUniform1i(location, value);
        if (Detail::CheckGlError("uniform int")) {
            ++m_ErrorCount;
        }
    }
}

void RenderDevice::SetUniformFloat(const Shader &shader, const char *name, float value) noexcept {
    if (!IsValid() || !shader.IsValid() || name == nullptr) {
        return;
    }
    glUseProgram(shader.m_Program);
    const GLint location = glGetUniformLocation(shader.m_Program, name);
    if (location >= 0) {
        glUniform1f(location, value);
        if (Detail::CheckGlError("uniform float")) {
            ++m_ErrorCount;
        }
    }
}

void RenderDevice::SetUniformVec4(const Shader &shader, const char *name, Color value) noexcept {
    if (!IsValid() || !shader.IsValid() || name == nullptr) {
        return;
    }
    glUseProgram(shader.m_Program);
    const GLint location = glGetUniformLocation(shader.m_Program, name);
    if (location >= 0) {
        glUniform4f(location, value.r, value.g, value.b, value.a);
        if (Detail::CheckGlError("uniform vec4")) {
            ++m_ErrorCount;
        }
    }
}

void RenderDevice::SetUniformMat4(const Shader &shader, const char *name,
                                  const Mat4 &value) noexcept {
    if (!IsValid() || !shader.IsValid() || name == nullptr) {
        return;
    }
    glUseProgram(shader.m_Program);
    const GLint location = glGetUniformLocation(shader.m_Program, name);
    if (location >= 0) {
        glUniformMatrix4fv(location, 1, GL_FALSE, value.Data());
        if (Detail::CheckGlError("uniform mat4")) {
            ++m_ErrorCount;
        }
    }
}

void RenderDevice::Draw(const VertexBuffer &vertices, const VertexLayout &layout,
                        const Shader &shader, PrimitiveType primitive, std::uint32_t count,
                        const IndexBuffer *indices) noexcept {
    if (!IsValid() || !vertices.IsValid() || !layout.IsValid() || !shader.IsValid() || count == 0 ||
        count > static_cast<std::uint32_t>(INT_MAX) ||
        (indices != nullptr && !indices->IsValid())) {
        Log::Error("[render] Draw rejected: invalid device, resource, layout, or count");
        ++m_ErrorCount;
        return;
    }

    glUseProgram(shader.m_Program);
    glBindVertexArray(m_VertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, vertices.m_Handle);
    std::uint32_t wanted = 0;
    for (const VertexAttribute &attribute : layout.GetAttributes()) {
        wanted |= 1u << attribute.location;
        glEnableVertexAttribArray(attribute.location);
        glVertexAttribPointer(
            static_cast<GLuint>(attribute.location), static_cast<GLint>(attribute.components),
            GL_FLOAT, GL_FALSE, static_cast<GLsizei>(layout.GetStride()),
            reinterpret_cast<const void *>(static_cast<std::uintptr_t>(attribute.offset)));
    }
    // ENG-P3-001 (F10): disable attributes the previous layout enabled and this
    // one does not, so a shader input left over from layout A never reads A's
    // buffer (with A's stride) while drawing layout B.
    const std::uint32_t stale = m_EnabledAttributes & ~wanted;
    for (std::uint32_t location = 0; location < 32; ++location) {
        if ((stale >> location) & 1u) {
            glDisableVertexAttribArray(location);
        }
    }
    m_EnabledAttributes = wanted;

    if (indices != nullptr) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices->m_Handle);
        glDrawElements(ToGlPrimitive(primitive), static_cast<GLsizei>(count), GL_UNSIGNED_INT,
                       nullptr);
    } else {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        glDrawArrays(ToGlPrimitive(primitive), 0, static_cast<GLsizei>(count));
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    ++m_DrawCalls;
    if (Detail::CheckGlError("draw")) {
        ++m_ErrorCount;
    }
}

bool RenderDevice::ReadPixels(int x, int y, int width, int height,
                              std::vector<unsigned char> &rgba) const {
    if (!IsValid() || width <= 0 || height <= 0) {
        return false;
    }
    const std::size_t bytes =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    std::vector<unsigned char> pixels(bytes);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(x, y, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    if (Detail::CheckGlError("default framebuffer readback")) {
        return false;
    }
    rgba = std::move(pixels);
    return true;
}

void RenderDevice::ResetCounters() noexcept {
    m_DrawCalls = 0;
    m_StateChanges = 0;
    m_ErrorCount = 0;
}

std::uint64_t RenderDevice::GetLiveResourceCount() noexcept {
    return Detail::GetLiveResourceCount();
}

std::uint64_t RenderDevice::GetOrphanedReleaseCount() noexcept {
    return Detail::GetOrphanedReleaseCount();
}

} // namespace Engine::Render
