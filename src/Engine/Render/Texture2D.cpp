// Texture2D.cpp
// P06: RGBA8/RGB8/R8 texture upload and sampler state.
#include "Engine/Render/Texture2D.hpp"

#include "Engine/Core/Log.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

namespace Engine::Render {
namespace {

bool ToGlFormat(TextureFormat format, GLenum &external, GLenum &internal) noexcept {
    switch (format) {
    case TextureFormat::RGBA8:
        external = GL_RGBA;
        internal = GL_RGBA8;
        return true;
    case TextureFormat::RGB8:
        external = GL_RGB;
        internal = GL_RGB8;
        return true;
    case TextureFormat::R8:
        external = GL_RED;
        internal = GL_R8;
        return true;
    }
    return false;
}

GLint ToGlFilter(TextureFilter filter) noexcept {
    return filter == TextureFilter::Linear ? GL_LINEAR : GL_NEAREST;
}

GLint ToGlWrap(TextureWrap wrap) noexcept {
    return wrap == TextureWrap::Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
}

} // namespace

Texture2D::~Texture2D() { Destroy(); }

Texture2D::Texture2D(Texture2D &&other) noexcept
    : m_Handle(other.m_Handle), m_Width(other.m_Width), m_Height(other.m_Height),
      m_Format(other.m_Format), m_Filter(other.m_Filter), m_Wrap(other.m_Wrap) {
    other.m_Handle = 0;
    other.m_Width = 0;
    other.m_Height = 0;
}

Texture2D &Texture2D::operator=(Texture2D &&other) noexcept {
    if (this != &other) {
        Destroy();
        m_Handle = other.m_Handle;
        m_Width = other.m_Width;
        m_Height = other.m_Height;
        m_Format = other.m_Format;
        m_Filter = other.m_Filter;
        m_Wrap = other.m_Wrap;
        other.m_Handle = 0;
        other.m_Width = 0;
        other.m_Height = 0;
    }
    return *this;
}

// ENG-P3-001: creation and sampler changes restore the texture bound to the
// active unit and the unpack alignment, so they never disturb a draw's
// bindings. A failed Create keeps the previous texture.
bool Texture2D::Create(const TextureDesc &desc) {
    GLenum external = 0;
    GLenum internal = 0;
    if (desc.width <= 0 || desc.height <= 0 || !ToGlFormat(desc.format, external, internal)) {
        Log::Error("[render] texture requires positive dimensions and a supported format");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] texture creation requires a live GL context");
        return false;
    }

    Detail::ClearGlErrors();
    GLuint handle = 0;
    glGenTextures(1, &handle);
    if (handle == 0) {
        Log::Error("[render] texture allocation failed");
        return false;
    }
    Detail::AddResource(Detail::ResourceKind::Texture);

    GLint previousTexture = 0;
    GLint previousAlignment = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
    glBindTexture(GL_TEXTURE_2D, handle);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, ToGlFilter(desc.filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, ToGlFilter(desc.filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, ToGlWrap(desc.wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, ToGlWrap(desc.wrap));
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internal), desc.width, desc.height, 0,
                 external, GL_UNSIGNED_BYTE, desc.pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    if (Detail::CheckGlError("texture upload")) {
        glDeleteTextures(1, &handle);
        Detail::RemoveResource(Detail::ResourceKind::Texture);
        return false;
    }

    Destroy();
    m_Handle = handle;
    m_Width = desc.width;
    m_Height = desc.height;
    m_Format = desc.format;
    m_Filter = desc.filter;
    m_Wrap = desc.wrap;
    return true;
}

void Texture2D::Destroy() noexcept {
    if (m_Handle != 0) {
        GLuint handle = m_Handle;
        if (Detail::IsContextLive()) {
            glDeleteTextures(1, &handle);
        } else {
            Detail::NoteOrphanedRelease();
        }
        m_Handle = 0;
        Detail::RemoveResource(Detail::ResourceKind::Texture);
    }
    m_Width = 0;
    m_Height = 0;
}

void Texture2D::SetFilter(TextureFilter filter) noexcept {
    if (m_Handle == 0 || !Detail::IsContextLive()) {
        return;
    }
    m_Filter = filter;
    GLint previous = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, m_Handle);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, ToGlFilter(filter));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, ToGlFilter(filter));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
}

void Texture2D::SetWrap(TextureWrap wrap) noexcept {
    if (m_Handle == 0 || !Detail::IsContextLive()) {
        return;
    }
    m_Wrap = wrap;
    GLint previous = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, m_Handle);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, ToGlWrap(wrap));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, ToGlWrap(wrap));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
}

} // namespace Engine::Render
