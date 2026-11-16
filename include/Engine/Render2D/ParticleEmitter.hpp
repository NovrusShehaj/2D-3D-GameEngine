// ParticleEmitter.hpp
//
// P12: simple CPU particle emitter drawn through SpriteBatch.
//
// Contract:
//  * Capacity is fixed at construction; Update/Burst never allocate. Spawns
//    beyond capacity are dropped and counted (GetDroppedCount()).
//  * Randomness comes from a seeded xorshift32 generator, so the same seed,
//    settings, and call sequence produce identical particles on every run.
//  * Continuous emission accumulates emissionRate * dt; Burst() spawns at once.
//    Particles move with their velocity plus gravity * t and blend linearly
//    from the start to the end colour and size over their lifetime.
//  * Update(dt) with dt <= 0 or non-finite is a no-op. Main-thread only.
//  * Draw() submits one sprite per live particle, centred on its position,
//    using `source` from the given texture (a white texel gives flat colour).
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/RenderTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Engine::Render {
class Texture2D;
}

namespace Engine::Render2D {

class SpriteBatch;

struct ParticleSettings {
    std::size_t capacity = 256;
    float emissionRate = 0.0f; // particles per second while emitting
    float lifetimeMin = 0.4f;
    float lifetimeMax = 0.8f;
    Vec2 velocityMin{-40.0f, -80.0f};
    Vec2 velocityMax{40.0f, -20.0f};
    Vec2 gravity{0.0f, 200.0f};
    float spawnRadius = 0.0f;
    float sizeStart = 4.0f;
    float sizeEnd = 1.0f;
    Render::Color colorStart{1.0f, 1.0f, 1.0f, 1.0f};
    Render::Color colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
    Rect source{0.0f, 0.0f, 1.0f, 1.0f};
    int layer = 500;
    Render::BlendMode blend = Render::BlendMode::Alpha;
};

struct Particle {
    Vec2 position;
    Vec2 velocity;
    float age = 0.0f;
    float lifetime = 1.0f;
};

class ParticleEmitter {
  public:
    // Throws std::invalid_argument for zero capacity or invalid ranges.
    explicit ParticleEmitter(ParticleSettings settings = {}, std::uint32_t seed = 1);

    void SetPosition(Vec2 position) noexcept { m_Position = position; }
    Vec2 GetPosition() const noexcept { return m_Position; }
    void SetEmitting(bool emitting) noexcept { m_Emitting = emitting; }
    bool IsEmitting() const noexcept { return m_Emitting; }

    void Burst(std::size_t count) noexcept;
    void Update(float deltaTime) noexcept;
    void Clear() noexcept;

    std::size_t GetLiveCount() const noexcept { return m_Particles.size(); }
    std::size_t GetCapacity() const noexcept { return m_Settings.capacity; }
    std::uint64_t GetSpawnedCount() const noexcept { return m_Spawned; }
    std::uint64_t GetDroppedCount() const noexcept { return m_Dropped; }
    const std::vector<Particle> &GetParticles() const noexcept { return m_Particles; }
    const ParticleSettings &GetSettings() const noexcept { return m_Settings; }

    void Draw(SpriteBatch &batch, const Render::Texture2D &texture) const;

  private:
    float Random01() noexcept;
    float Range(float a, float b) noexcept;
    void Spawn() noexcept;

    ParticleSettings m_Settings;
    std::vector<Particle> m_Particles;
    Vec2 m_Position;
    std::uint32_t m_State;
    float m_EmissionCarry = 0.0f;
    std::uint64_t m_Spawned = 0;
    std::uint64_t m_Dropped = 0;
    bool m_Emitting = false;
};

} // namespace Engine::Render2D
