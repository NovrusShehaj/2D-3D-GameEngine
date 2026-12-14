// CameraTest.cpp
// ENG-P1-006 (F07): display-free check that Camera2D's screen/world mapping
// matches what the GPU does with GetProjection() and the computed viewport.
#include "Engine/Render2D/Camera2D.hpp"
#include "TestFramework.hpp"

#include <cmath>
#include <limits>

namespace {
using Engine::Vec2;
using Engine::Render2D::Camera2D;

// The fixed-function path: clip = P * (x, y, 0, 1); window = viewport
// transform of NDC (GL origin bottom-left); screen = top-left origin.
Vec2 Projected(const Camera2D &camera, int windowHeight, Vec2 world) {
    const Engine::Mat4 projection = camera.GetProjection();
    const float *m = projection.Data();
    const float ndcX = m[0] * world.x + m[4] * world.y + m[12];
    const float ndcY = m[1] * world.x + m[5] * world.y + m[13];
    const auto viewport = camera.ComputeViewport();
    const float windowX =
        static_cast<float>(viewport.x) + (ndcX + 1.0f) * 0.5f * static_cast<float>(viewport.width);
    const float windowY =
        static_cast<float>(viewport.y) + (ndcY + 1.0f) * 0.5f * static_cast<float>(viewport.height);
    return {windowX, static_cast<float>(windowHeight) - windowY};
}

} // namespace

ENGINE_TEST(camera2d, zoomed_mapping_matches_the_projection) {
    // The audit probe: at 2x zoom the camera centre is the viewport centre.
    Camera2D probe;
    probe.SetZoom(2.0f);
    const Vec2 centre = probe.WorldToScreen(probe.GetPosition());
    CHECK(centre.x == 640.0f && centre.y == 360.0f);

    struct Size {
        int width;
        int height;
    };
    // 1280x720 integer fit, odd letterbox remainders, and fractional DPI
    // framebuffers (1.25x/1.5x/1.75x of common logical sizes).
    const Size sizes[] = {{1280, 720},  {1281, 723}, {1000, 700},  {1600, 900},
                          {2240, 1260}, {1366, 768}, {1919, 1081}, {333, 187}};
    int checked = 0;
    for (const Size size : sizes) {
        for (const bool integer : {true, false}) {
            for (const float zoom : {0.5f, 1.0f, 1.5f, 2.0f}) {
                Camera2D camera;
                camera.SetVirtualResolution(320.0f, 180.0f);
                camera.SetWindowSize(size.width, size.height);
                camera.SetIntegerScaling(integer);
                camera.SetZoom(zoom);
                camera.SetPosition({123.25f, -47.5f});
                const float halfW = 160.0f / zoom;
                const float halfH = 90.0f / zoom;
                const Vec2 c = camera.GetPosition();
                const Vec2 points[] = {c,
                                       {c.x - halfW, c.y - halfH},
                                       {c.x + halfW, c.y - halfH},
                                       {c.x - halfW, c.y + halfH},
                                       {c.x + halfW, c.y + halfH},
                                       {c.x + halfW * 0.37f, c.y - halfH * 0.81f}};
                for (const Vec2 world : points) {
                    const Vec2 expected = Projected(camera, size.height, world);
                    const Vec2 screen = camera.WorldToScreen(world);
                    CHECK(std::fabs(screen.x - expected.x) <= 0.5f);
                    CHECK(std::fabs(screen.y - expected.y) <= 0.5f);
                    const Vec2 back = camera.ScreenToWorld(screen);
                    CHECK(std::fabs(back.x - world.x) <= 0.01f);
                    CHECK(std::fabs(back.y - world.y) <= 0.01f);
                    ++checked;
                }
            }
        }
    }
    CHECK(checked == 8 * 2 * 4 * 6);
}

ENGINE_TEST(camera2d, invalid_sizes_and_zoom_are_ignored) {
    Camera2D camera;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    camera.SetVirtualResolution(nan, 180.0f);
    camera.SetVirtualResolution(320.0f, inf);
    camera.SetVirtualResolution(-1.0f, 180.0f);
    CHECK(camera.GetVirtualWidth() == 320.0f && camera.GetVirtualHeight() == 180.0f);
    camera.SetZoom(nan);
    camera.SetZoom(0.0f);
    camera.SetZoom(-2.0f);
    CHECK(camera.GetZoom() == 1.0f);
    camera.SetWindowSize(0, 0);
    CHECK(camera.ComputeViewport().width == 0);
    CHECK(camera.ScreenToWorld({10.0f, 10.0f}).x == camera.GetPosition().x);
}
