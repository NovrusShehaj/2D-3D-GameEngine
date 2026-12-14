// Camera2D.hpp
//
// P08: 2D camera with a virtual resolution and aspect-preserving viewport.
// The documented resize policy is: keep the virtual aspect ratio, centre the
// viewport, and use an integer scale when integer scaling is enabled and the
// window is at least as large as the virtual resolution; otherwise use the
// largest fractional aspect-fit scale. Black bars can remain.
#pragma once

#include "Engine/Math/Mat4.hpp"
#include "Engine/Math/Vec2.hpp"

namespace Engine::Render2D {

struct Viewport {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    float scale = 1.0f;
};

class Camera2D {
  public:
    Camera2D() noexcept = default;

    // Ignored unless both sizes are finite and positive.
    void SetVirtualResolution(float width, float height) noexcept;
    void SetWindowSize(int width, int height) noexcept;
    void SetPosition(Vec2 position) noexcept { m_Position = position; }
    void SetZoom(float zoom) noexcept;
    void SetIntegerScaling(bool enabled) noexcept { m_IntegerScaling = enabled; }

    Vec2 GetPosition() const noexcept { return m_Position; }
    float GetZoom() const noexcept { return m_Zoom; }
    float GetVirtualWidth() const noexcept { return m_VirtualWidth; }
    float GetVirtualHeight() const noexcept { return m_VirtualHeight; }
    bool UsesIntegerScaling() const noexcept { return m_IntegerScaling; }

    Viewport ComputeViewport() const noexcept;
    Mat4 GetProjection() const noexcept;

    // ENG-P1-006: screen positions are framebuffer pixels, origin top-left
    // (as reported for the cursor). The mapping matches GetProjection() on the
    // ComputeViewport() rectangle at any zoom, integer or fractional scale,
    // and odd letterbox remainders. SetWindowSize takes framebuffer pixels.
    Vec2 ScreenToWorld(Vec2 screen) const noexcept;
    Vec2 WorldToScreen(Vec2 world) const noexcept;

  private:
    Vec2 m_Position{160.0f, 90.0f};
    float m_VirtualWidth = 320.0f;
    float m_VirtualHeight = 180.0f;
    float m_Zoom = 1.0f;
    int m_WindowWidth = 1280;
    int m_WindowHeight = 720;
    bool m_IntegerScaling = true;
};

} // namespace Engine::Render2D
