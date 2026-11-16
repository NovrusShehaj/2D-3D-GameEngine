// CameraFollow.cpp
// P12: dead-zone follow, exponential smoothing, bounds, and transitions.
#include "Engine/Gameplay/CameraFollow.hpp"

#include "Engine/Render2D/Camera2D.hpp"

#include <algorithm>
#include <cmath>

namespace Engine::Gameplay {
namespace {

bool Finite(Vec2 value) noexcept { return std::isfinite(value.x) && std::isfinite(value.y); }

float ClampAxis(float centre, float viewSize, float minimum, float size) noexcept {
    if (size <= viewSize) {
        return minimum + size * 0.5f;
    }
    const float half = viewSize * 0.5f;
    return std::clamp(centre, minimum + half, minimum + size - half);
}

float FollowAxis(float desired, float target, float halfZone) noexcept {
    if (target > desired + halfZone) {
        return target - halfZone;
    }
    if (target < desired - halfZone) {
        return target + halfZone;
    }
    return desired;
}

} // namespace

float ApplyEasing(Easing easing, float t) noexcept {
    t = std::clamp(std::isfinite(t) ? t : 1.0f, 0.0f, 1.0f);
    switch (easing) {
    case Easing::Linear:
        return t;
    case Easing::SmoothStep:
        return t * t * (3.0f - 2.0f * t);
    case Easing::EaseOutCubic: {
        const float inverse = 1.0f - t;
        return 1.0f - inverse * inverse * inverse;
    }
    }
    return t;
}

CameraFollow::CameraFollow(CameraFollowSettings settings) noexcept { SetSettings(settings); }

void CameraFollow::SetSettings(const CameraFollowSettings &settings) noexcept {
    m_Settings = settings;
    m_Settings.deadZone.x =
        std::isfinite(settings.deadZone.x) ? std::max(0.0f, settings.deadZone.x) : 0.0f;
    m_Settings.deadZone.y =
        std::isfinite(settings.deadZone.y) ? std::max(0.0f, settings.deadZone.y) : 0.0f;
    m_Settings.smoothing =
        std::isfinite(settings.smoothing) ? std::max(0.0f, settings.smoothing) : 0.0f;
    if (!Finite(settings.offset)) {
        m_Settings.offset = {};
    }
}

void CameraFollow::SetBounds(Rect bounds, bool clamp) noexcept {
    m_Settings.bounds = bounds;
    m_Settings.clampToBounds = clamp;
}

Vec2 CameraFollow::Clamp(Vec2 centre, Vec2 viewSize) const noexcept {
    if (!m_Settings.clampToBounds || !(m_Settings.bounds.width > 0.0f) ||
        !(m_Settings.bounds.height > 0.0f)) {
        return centre;
    }
    return {ClampAxis(centre.x, viewSize.x, m_Settings.bounds.x, m_Settings.bounds.width),
            ClampAxis(centre.y, viewSize.y, m_Settings.bounds.y, m_Settings.bounds.height)};
}

void CameraFollow::Snap(Vec2 target, Vec2 viewSize) noexcept {
    if (!Finite(target) || !Finite(viewSize)) {
        return;
    }
    m_TransitionDuration = 0.0f;
    m_TransitionTime = 0.0f;
    m_Desired = Clamp(target + m_Settings.offset, viewSize);
    m_Centre = m_Desired;
}

void CameraFollow::TransitionTo(Vec2 centre, float duration, Easing easing) noexcept {
    if (!Finite(centre)) {
        return;
    }
    if (!std::isfinite(duration) || duration <= 0.0f) {
        m_TransitionDuration = 0.0f;
        m_Centre = centre;
        m_Desired = centre;
        return;
    }
    m_TransitionFrom = m_Centre;
    m_TransitionTo = centre;
    m_TransitionTime = 0.0f;
    m_TransitionDuration = duration;
    m_TransitionEasing = easing;
}

void CameraFollow::Update(Vec2 target, Vec2 viewSize, float deltaTime) noexcept {
    if (!Finite(target) || !Finite(viewSize) || !std::isfinite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    if (m_TransitionDuration > 0.0f) {
        m_TransitionTime = std::min(m_TransitionDuration, m_TransitionTime + deltaTime);
        const float t = ApplyEasing(m_TransitionEasing, m_TransitionTime / m_TransitionDuration);
        m_Centre = m_TransitionFrom + (m_TransitionTo - m_TransitionFrom) * t;
        if (m_TransitionTime >= m_TransitionDuration) {
            m_TransitionDuration = 0.0f;
            m_Centre = m_TransitionTo;
            m_Desired = m_TransitionTo;
        }
        return;
    }

    const Vec2 focus = target + m_Settings.offset;
    m_Desired = {FollowAxis(m_Desired.x, focus.x, m_Settings.deadZone.x * 0.5f),
                 FollowAxis(m_Desired.y, focus.y, m_Settings.deadZone.y * 0.5f)};
    m_Desired = Clamp(m_Desired, viewSize);
    if (m_Settings.smoothing <= 0.0f) {
        m_Centre = m_Desired;
    } else {
        const float blend = 1.0f - std::exp(-m_Settings.smoothing * deltaTime);
        m_Centre = m_Centre + (m_Desired - m_Centre) * blend;
    }
    m_Centre = Clamp(m_Centre, viewSize);
}

void CameraFollow::Apply(Render2D::Camera2D &camera) const noexcept {
    camera.SetPosition(m_Centre);
}

} // namespace Engine::Gameplay
