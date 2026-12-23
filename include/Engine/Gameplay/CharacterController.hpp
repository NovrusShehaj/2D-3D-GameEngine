// CharacterController.hpp
//
// P10: kinematic platformer controller over a Physics2D::World body.
//
// Contract:
//  * Main-thread, fixed-step, Y-down. The caller owns the world and the body;
//    the controller only stores the body id. Step() throws for a stale body,
//    a non-finite input, or dt outside (0, 0.1].
//  * Per Step: carried by the supporting platform's displacement, horizontal
//    velocity = clamp(horizontal, -1, 1) * speed, jumps when pressed (or
//    buffered for jumpBuffer seconds) while grounded or within coyoteTime of
//    leaving the ground, gravity capped at maxFallSpeed, and releasing jump
//    while rising multiplies the upward speed by jumpReleaseFactor. A jump that
//    starts while jump is not held (a same-tick tap, or a buffered press that
//    was released before landing) is cut the same way (ENG-P1-009), so the
//    tap/hold height difference survives buffering.
//  * dropThrough ignores one-way platforms for 0.2 s.
//  * Tuning values must be finite and >= 0 (jumpReleaseFactor <= 1); the
//    constructor throws std::invalid_argument otherwise.
#pragma once
#include "Engine/Physics2D/World.hpp"
namespace Engine::Gameplay {
struct CharacterTuning {
    float speed = 180, gravity = 1200, jumpSpeed = 380, maxFallSpeed = 600;
    float coyoteTime = 0.1f, jumpBuffer = 0.12f, jumpReleaseFactor = 0.45f;
};
struct CharacterInput {
    float horizontal = 0;
    bool jumpPressed = false, jumpHeld = false, dropThrough = false;
};
// Main-thread, fixed-step, Y-down, axis-aligned controller; caller owns world/body.
class CharacterController {
  public:
    explicit CharacterController(Physics2D::BodyId body, CharacterTuning tuning = {});
    void Step(Physics2D::World &world, CharacterInput input, float dt);
    // P13: impose an upward launch (stomp bounce, spring). Leaves the ground,
    // clears coyote/buffer state, and is not shortened by releasing jump unless
    // jump is pressed again during the launch. Throws for negative/non-finite speed.
    void Launch(float upwardSpeed);
    bool IsGrounded() const noexcept { return m_Grounded; }
    Vec2 GetVelocity() const noexcept { return m_Velocity; }
    Physics2D::BodyId GetSupport() const noexcept { return m_Support; }

  private:
    Physics2D::BodyId m_Body, m_Support = 0;
    CharacterTuning m_Tuning;
    Vec2 m_Velocity;
    float m_Coyote = 0, m_Buffer = 0, m_Drop = 0;
    bool m_Grounded = false, m_JumpHeld = false;
};
} // namespace Engine::Gameplay
