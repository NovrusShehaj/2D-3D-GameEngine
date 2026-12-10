// CameraFollow.hpp
//
// P12: 2D follow camera with a dead zone, frame-rate independent smoothing,
// level bounds, and timed transitions. It computes a camera centre; Apply()
// writes it to a Render2D::Camera2D (whose position is the view centre).
//
// Contract (Y-down world units):
//  * Dead zone: a rectangle of size `deadZone` centred on the desired centre.
//    While (target + offset) stays inside it the desired centre does not move;
//    when it leaves, the desired centre moves just enough to bring it back to
//    the zone edge.
//  * Smoothing: the centre approaches the desired centre by
//    1 - exp(-smoothing * dt) per update, so convergence toward a fixed
//    desired centre does not depend on how dt is split. 0 = snap.
//  * Bounds: with clampToBounds, the visible rectangle (viewSize) stays inside
//    `bounds`; on an axis where the bounds are smaller than the view, the
//    centre is the bounds' centre on that axis.
//  * Transitions: TransitionTo() moves the centre from where it is to a fixed
//    point over `duration` seconds with the chosen easing, ignoring the target.
//    Following resumes from the end point (no jump) when it completes.
//  * Update() with dt <= 0 or non-finite input is a no-op. Deterministic.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"

namespace Engine::Render2D {
class Camera2D;
}

namespace Engine::Gameplay {

enum class Easing { Linear, SmoothStep, EaseOutCubic };

float ApplyEasing(Easing easing, float t) noexcept;

struct CameraFollowSettings {
    Vec2 deadZone{48.0f, 32.0f};
    Vec2 offset{0.0f, 0.0f}; // added to the target (e.g. look slightly ahead/up)
    float smoothing = 10.0f; // 1/s
    Rect bounds;
    bool clampToBounds = false;
};

class CameraFollow {
  public:
    explicit CameraFollow(CameraFollowSettings settings = {}) noexcept;

    void SetSettings(const CameraFollowSettings &settings) noexcept;
    const CameraFollowSettings &GetSettings() const noexcept { return m_Settings; }
    void SetBounds(Rect bounds, bool clamp = true) noexcept;

    // Places the camera on the target immediately (cancels transitions).
    void Snap(Vec2 target, Vec2 viewSize) noexcept;
    void Update(Vec2 target, Vec2 viewSize, float deltaTime) noexcept;

    void TransitionTo(Vec2 centre, float duration, Easing easing = Easing::SmoothStep) noexcept;
    bool IsTransitioning() const noexcept { return m_TransitionDuration > 0.0f; }

    Vec2 GetCentre() const noexcept { return m_Centre; }
    void Apply(Render2D::Camera2D &camera) const noexcept;

  private:
    Vec2 Clamp(Vec2 centre, Vec2 viewSize) const noexcept;

    CameraFollowSettings m_Settings;
    Vec2 m_Centre;
    Vec2 m_Desired;
    Vec2 m_TransitionFrom;
    Vec2 m_TransitionTo;
    float m_TransitionTime = 0.0f;
    float m_TransitionDuration = 0.0f;
    Easing m_TransitionEasing = Easing::SmoothStep;
};

} // namespace Engine::Gameplay
