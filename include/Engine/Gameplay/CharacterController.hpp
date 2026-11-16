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
