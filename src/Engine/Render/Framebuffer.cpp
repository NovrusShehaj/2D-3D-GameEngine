// Framebuffer.cpp
// P06: colour+depth render target with completeness and readback checks.
#include "Engine/Render/Framebuffer.hpp"

#include "Engine/Core/Log.hpp"
#include "GlUtil.hpp"
#include "RenderCounters.hpp"

#include <glad/gl.h>

#include <utility>

namespace Engine::Render {

Framebuffer::~Framebuffer() { Destroy(); }

Framebuffer::Framebuffer(Framebuffer &&other) noexcept
    : m_Framebuffer(other.m_Framebuffer), m_ColorTexture(other.m_ColorTexture),
      m_DepthBuffer(other.m_DepthBuffer), m_Width(other.m_Width), m_Height(other.m_Height) {
    other.m_Framebuffer = 0;
    other.m_ColorTexture = 0;
    other.m_DepthBuffer = 0;
    other.m_Width = 0;
    other.m_Height = 0;
}

Framebuffer &Framebuffer::operator=(Framebuffer &&other) noexcept {
    if (this != &other) {
        Destroy();
        m_Framebuffer = other.m_Framebuffer;
        m_ColorTexture = other.m_ColorTexture;
        m_DepthBuffer = other.m_DepthBuffer;
        m_Width = other.m_Width;
        m_Height = other.m_Height;
        other.m_Framebuffer = 0;
        other.m_ColorTexture = 0;
        other.m_DepthBuffer = 0;
        other.m_Width = 0;
        other.m_Height = 0;
    }
    return *this;
}

// ENG-P3-001: the new attachments are built aside and adopted only when the
// framebuffer is complete, so a failed resize keeps the previous target. The
// framebuffer, texture and renderbuffer bindings in effect before the call are
// restored afterwards.
bool Framebuffer::Create(int width, int height) {
    if (width <= 0 || height <= 0) {
        Log::Error("[render] framebuffer requires positive dimensions");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] framebuffer creation requires a live GL context");
        return false;
    }

    Detail::ClearGlErrors();
    GLint previousDraw = 0;
    GLint previousRead = 0;
    GLint previousTexture = 0;
    GLint previousRenderbuffer = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previousDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousRead);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer);

    GLuint framebuffer = 0;
    GLuint color = 0;
    GLuint depth = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &color);
    glGenRenderbuffers(1, &depth);
    const auto release = [&]() {
        if (depth != 0) {
            glDeleteRenderbuffers(1, &depth);
        }
        if (color != 0) {
            glDeleteTextures(1, &color);
        }
        if (framebuffer != 0) {
            glDeleteFramebuffers(1, &framebuffer);
        }
    };
    const auto restore = [&]() {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(previousDraw));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousRead));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer));
    };
    if (framebuffer == 0 || color == 0 || depth == 0) {
        Log::Error("[render] framebuffer attachment allocation failed");
        release();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    restore();
    if (status != GL_FRAMEBUFFER_COMPLETE || Detail::CheckGlError("framebuffer create")) {
        Log::Error("[render] framebuffer incomplete: status ", static_cast<unsigned int>(status));
        release();
        return false;
    }

    Destroy();
    m_Framebuffer = framebuffer;
    m_ColorTexture = color;
    m_DepthBuffer = depth;
    Detail::AddResource(Detail::ResourceKind::Framebuffer);
    Detail::AddResource(Detail::ResourceKind::Texture);
    Detail::AddResource(Detail::ResourceKind::Renderbuffer);
    m_Width = width;
    m_Height = height;
    return true;
}

void Framebuffer::Destroy() noexcept {
    const bool live = Detail::IsContextLive();
    if (!live && (m_DepthBuffer != 0 || m_ColorTexture != 0 || m_Framebuffer != 0)) {
        Detail::NoteOrphanedRelease();
    }
    if (m_DepthBuffer != 0) {
        GLuint handle = m_DepthBuffer;
        if (live) {
            glDeleteRenderbuffers(1, &handle);
        }
        m_DepthBuffer = 0;
        Detail::RemoveResource(Detail::ResourceKind::Renderbuffer);
    }
    if (m_ColorTexture != 0) {
        GLuint handle = m_ColorTexture;
        if (live) {
            glDeleteTextures(1, &handle);
        }
        m_ColorTexture = 0;
        Detail::RemoveResource(Detail::ResourceKind::Texture);
    }
    if (m_Framebuffer != 0) {
        GLuint handle = m_Framebuffer;
        if (live) {
            glDeleteFramebuffers(1, &handle);
        }
        m_Framebuffer = 0;
        Detail::RemoveResource(Detail::ResourceKind::Framebuffer);
    }
    m_Width = 0;
    m_Height = 0;
}

void Framebuffer::Bind() const noexcept {
    if (m_Framebuffer != 0 && Detail::IsContextLive()) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);
    }
}

void Framebuffer::Unbind() noexcept {
    if (Detail::IsContextLive()) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
}

bool Framebuffer::ReadPixels(std::vector<unsigned char> &rgba) const {
    if (m_Framebuffer == 0 || m_Width <= 0 || m_Height <= 0 || !Detail::IsContextLive()) {
        return false;
    }

    const std::size_t bytes =
        static_cast<std::size_t>(m_Width) * static_cast<std::size_t>(m_Height) * 4u;
    std::vector<unsigned char> pixels(bytes);
    // ENG-P3-001: read through the read binding only and restore it, so the
    // caller's draw target is untouched.
    GLint previousRead = 0;
    GLint previousAlignment = 4;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousRead);
    glGetIntegerv(GL_PACK_ALIGNMENT, &previousAlignment);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_Framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, previousAlignment);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousRead));
    if (Detail::CheckGlError("framebuffer readback")) {
        return false;
    }
    rgba = std::move(pixels);
    return true;
}

} // namespace Engine::Render
