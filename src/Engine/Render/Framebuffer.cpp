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

bool Framebuffer::Create(int width, int height) {
    Destroy();
    if (width <= 0 || height <= 0) {
        Log::Error("[render] framebuffer requires positive dimensions");
        return false;
    }
    if (!Detail::IsContextLive()) {
        Log::Error("[render] framebuffer creation requires a live GL context");
        return false;
    }

    Detail::ClearGlErrors();
    glGenFramebuffers(1, &m_Framebuffer);
    if (m_Framebuffer != 0) {
        Detail::AddResource(Detail::ResourceKind::Framebuffer);
    }
    glGenTextures(1, &m_ColorTexture);
    if (m_ColorTexture != 0) {
        Detail::AddResource(Detail::ResourceKind::Texture);
    }
    glGenRenderbuffers(1, &m_DepthBuffer);
    if (m_DepthBuffer != 0) {
        Detail::AddResource(Detail::ResourceKind::Renderbuffer);
    }
    if (m_Framebuffer == 0 || m_ColorTexture == 0 || m_DepthBuffer == 0) {
        Log::Error("[render] framebuffer attachment allocation failed");
        Destroy();
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);

    glBindTexture(GL_TEXTURE_2D, m_ColorTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ColorTexture, 0);

    glBindRenderbuffer(GL_RENDERBUFFER, m_DepthBuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_DepthBuffer);

    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE || Detail::CheckGlError("framebuffer create")) {
        Log::Error("[render] framebuffer incomplete: status ", static_cast<unsigned int>(status));
        Destroy();
        return false;
    }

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
    glBindFramebuffer(GL_FRAMEBUFFER, m_Framebuffer);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, m_Width, m_Height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (Detail::CheckGlError("framebuffer readback")) {
        return false;
    }
    rgba = std::move(pixels);
    return true;
}

} // namespace Engine::Render
