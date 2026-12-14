// Camera2D.cpp
// P08: virtual-resolution projection and deterministic resize policy.
#include "Engine/Render2D/Camera2D.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Render2D {

void Camera2D::SetVirtualResolution(float width, float height) noexcept {
    // ENG-P1-006: NaN and infinity used to pass the `<= 0` test.
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) {
        return;
    }
    m_VirtualWidth = width;
    m_VirtualHeight = height;
    m_Position = {width * 0.5f, height * 0.5f};
}

void Camera2D::SetWindowSize(int width, int height) noexcept {
    m_WindowWidth = std::max(0, width);
    m_WindowHeight = std::max(0, height);
}

void Camera2D::SetZoom(float zoom) noexcept {
    if (zoom > 0.0f && std::isfinite(zoom)) {
        m_Zoom = zoom;
    }
}

Viewport Camera2D::ComputeViewport() const noexcept {
    Viewport result;
    if (m_WindowWidth <= 0 || m_WindowHeight <= 0 || m_VirtualWidth <= 0.0f ||
        m_VirtualHeight <= 0.0f) {
        return result;
    }

    const float fitX = static_cast<float>(m_WindowWidth) / m_VirtualWidth;
    const float fitY = static_cast<float>(m_WindowHeight) / m_VirtualHeight;
    float scale = std::min(fitX, fitY);
    if (m_IntegerScaling && std::floor(scale) >= 1.0f) {
        scale = std::floor(scale);
    }
    if (scale <= 0.0f) {
        scale = 1.0f;
    }

    result.width = std::max(1, static_cast<int>(m_VirtualWidth * scale));
    result.height = std::max(1, static_cast<int>(m_VirtualHeight * scale));
    result.x = (m_WindowWidth - result.width) / 2;
    result.y = (m_WindowHeight - result.height) / 2;
    result.scale = scale;
    return result;
}

Mat4 Camera2D::GetProjection() const noexcept {
    const float halfWidth = m_VirtualWidth / (2.0f * m_Zoom);
    const float halfHeight = m_VirtualHeight / (2.0f * m_Zoom);
    // Y-down world coordinates: top edge is position.y - halfHeight.
    return Mat4::Orthographic(m_Position.x - halfWidth, m_Position.x + halfWidth,
                              m_Position.y + halfHeight, m_Position.y - halfHeight);
}

// ENG-P1-006 (F07): screen coordinates are framebuffer pixels with a top-left
// origin. The projection maps the visible world rectangle (virtual size divided
// by zoom) onto the GL viewport rectangle, whose origin is bottom-left and
// whose size was truncated to whole pixels, so the exact per-axis scale is
// viewport size * zoom / virtual size, and the viewport's top edge in screen
// space is windowHeight - viewport.y - viewport.height.
Vec2 Camera2D::ScreenToWorld(Vec2 screen) const noexcept {
    const Viewport viewport = ComputeViewport();
    if (viewport.width <= 0 || viewport.height <= 0) {
        return m_Position;
    }
    const float scaleX = static_cast<float>(viewport.width) * m_Zoom / m_VirtualWidth;
    const float scaleY = static_cast<float>(viewport.height) * m_Zoom / m_VirtualHeight;
    const float top = static_cast<float>(m_WindowHeight - viewport.y - viewport.height);
    const float halfWidth = m_VirtualWidth / (2.0f * m_Zoom);
    const float halfHeight = m_VirtualHeight / (2.0f * m_Zoom);
    return {m_Position.x - halfWidth + (screen.x - static_cast<float>(viewport.x)) / scaleX,
            m_Position.y - halfHeight + (screen.y - top) / scaleY};
}

Vec2 Camera2D::WorldToScreen(Vec2 world) const noexcept {
    const Viewport viewport = ComputeViewport();
    const float scaleX = static_cast<float>(viewport.width) * m_Zoom / m_VirtualWidth;
    const float scaleY = static_cast<float>(viewport.height) * m_Zoom / m_VirtualHeight;
    const float top = static_cast<float>(m_WindowHeight - viewport.y - viewport.height);
    const float halfWidth = m_VirtualWidth / (2.0f * m_Zoom);
    const float halfHeight = m_VirtualHeight / (2.0f * m_Zoom);
    return {static_cast<float>(viewport.x) + (world.x - m_Position.x + halfWidth) * scaleX,
            top + (world.y - m_Position.y + halfHeight) * scaleY};
}

} // namespace Engine::Render2D
