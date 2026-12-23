#include "Engine/Gameplay/CharacterController.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace Engine::Gameplay {
CharacterController::CharacterController(Physics2D::BodyId body, CharacterTuning tuning)
    : m_Body(body), m_Tuning(tuning) {
    const float values[] = {
        tuning.speed,      tuning.gravity,    tuning.jumpSpeed,        tuning.maxFallSpeed,
        tuning.coyoteTime, tuning.jumpBuffer, tuning.jumpReleaseFactor};
    for (float v : values)
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("invalid character tuning");
    if (tuning.jumpReleaseFactor > 1)
        throw std::invalid_argument("invalid release factor");
}
void CharacterController::Step(Physics2D::World &world, CharacterInput input, float dt) {
    if (!std::isfinite(dt) || dt <= 0 || dt > 0.1f || !std::isfinite(input.horizontal))
        throw std::invalid_argument("invalid character step");
    if (!world.Get(m_Body))
        throw std::invalid_argument("stale character body");
    // Carry with the support and remember its velocity: a rider that leaves a
    // moving platform takes that velocity with it, so the jump is measured
    // against the surface it launched from, not against the world.
    Vec2 supportVelocity;
    if (m_Support && world.Get(m_Support)) {
        const Vec2 displacement = world.GetStepDisplacement(m_Support);
        supportVelocity = {displacement.x / dt, displacement.y / dt};
        world.Move(m_Body, displacement, false, m_Support);
    }
    m_Coyote = m_Grounded ? m_Tuning.coyoteTime : std::max(0.0f, m_Coyote - dt);
    m_Buffer = input.jumpPressed ? m_Tuning.jumpBuffer : std::max(0.0f, m_Buffer - dt);
    m_Drop = input.dropThrough ? 0.2f : std::max(0.0f, m_Drop - dt);
    m_Velocity.x = std::clamp(input.horizontal, -1.0f, 1.0f) * m_Tuning.speed;
    bool launched = false;
    if ((input.jumpPressed || m_Buffer > 0) && (m_Grounded || m_Coyote > 0) && m_Drop == 0) {
        // Anchor the jump to the surface it leaves: inheriting the support's
        // vertical velocity keeps the height above that surface the same
        // whether the platform is still, rising, or falling.
        m_Velocity.y = supportVelocity.y - m_Tuning.jumpSpeed;
        m_Buffer = 0;
        m_Coyote = 0;
        launched = true;
    }
    // ENG-P1-009 (F11): a jump that starts with the button already up (a
    // same-tick tap, or a buffered press released before landing) is cut like
    // a release, so a tap never reaches the height of a held jump.
    if (((m_JumpHeld && !input.jumpHeld) || (launched && !input.jumpHeld)) && m_Velocity.y < 0)
        m_Velocity.y *= m_Tuning.jumpReleaseFactor;
    m_JumpHeld = input.jumpHeld;
    m_Velocity.y = std::min(m_Tuning.maxFallSpeed, m_Velocity.y + m_Tuning.gravity * dt);
    auto move = world.Move(m_Body, m_Velocity * dt, m_Drop > 0);
    m_Grounded = false;
    m_Support = 0;
    for (const auto &hit : move.contacts) {
        if (hit.normal.x != 0)
            m_Velocity.x = 0;
        if (hit.normal.y != 0)
            m_Velocity.y = 0;
        if (hit.normal.y < 0) {
            m_Grounded = true;
            m_Support = hit.body;
        }
    }
}
void CharacterController::Launch(float upwardSpeed) {
    if (!std::isfinite(upwardSpeed) || upwardSpeed < 0)
        throw std::invalid_argument("invalid launch speed");
    m_Velocity.y = -upwardSpeed;
    m_Grounded = false;
    m_Support = 0;
    m_Coyote = 0;
    m_Buffer = 0;
    m_JumpHeld = false;
}
} // namespace Engine::Gameplay
