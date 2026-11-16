// ParticleEmitter.cpp
// P12: deterministic fixed-capacity CPU particles.
#include "Engine/Render2D/ParticleEmitter.hpp"

#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace Engine::Render2D {
namespace {

bool Finite(float value) noexcept { return std::isfinite(value); }
bool Finite(Vec2 value) noexcept { return Finite(value.x) && Finite(value.y); }

float Lerp(float a, float b, float t) noexcept { return a + (b - a) * t; }

} // namespace

ParticleEmitter::ParticleEmitter(ParticleSettings settings, std::uint32_t seed)
    : m_Settings(settings), m_State(seed == 0 ? 0x9E3779B9u : seed) {
    if (settings.capacity == 0 || settings.capacity > 65536) {
        throw std::invalid_argument("particle capacity must be in [1, 65536]");
    }
    if (!Finite(settings.emissionRate) || settings.emissionRate < 0.0f ||
        !Finite(settings.lifetimeMin) || !Finite(settings.lifetimeMax) ||
        settings.lifetimeMin <= 0.0f || settings.lifetimeMax < settings.lifetimeMin ||
        !Finite(settings.velocityMin) || !Finite(settings.velocityMax) ||
        !Finite(settings.gravity) || !Finite(settings.spawnRadius) || settings.spawnRadius < 0.0f ||
        !Finite(settings.sizeStart) || !Finite(settings.sizeEnd) || settings.sizeStart < 0.0f ||
        settings.sizeEnd < 0.0f) {
        throw std::invalid_argument("invalid particle settings");
    }
    m_Particles.reserve(settings.capacity);
}

float ParticleEmitter::Random01() noexcept {
    std::uint32_t x = m_State;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    m_State = x;
    return static_cast<float>(x >> 8) * (1.0f / 16777216.0f);
}

float ParticleEmitter::Range(float a, float b) noexcept { return Lerp(a, b, Random01()); }

void ParticleEmitter::Spawn() noexcept {
    if (m_Particles.size() >= m_Settings.capacity) {
        ++m_Dropped;
        return;
    }
    Particle particle;
    const float angle = Random01() * 6.28318530718f;
    const float radius = m_Settings.spawnRadius * std::sqrt(Random01());
    particle.position = {m_Position.x + std::cos(angle) * radius,
                         m_Position.y + std::sin(angle) * radius};
    particle.velocity = {Range(m_Settings.velocityMin.x, m_Settings.velocityMax.x),
                         Range(m_Settings.velocityMin.y, m_Settings.velocityMax.y)};
    particle.lifetime = Range(m_Settings.lifetimeMin, m_Settings.lifetimeMax);
    particle.age = 0.0f;
    m_Particles.push_back(particle); // capacity reserved: never reallocates
    ++m_Spawned;
}

void ParticleEmitter::Burst(std::size_t count) noexcept {
    for (std::size_t i = 0; i < count; ++i) {
        Spawn();
    }
}

void ParticleEmitter::Update(float deltaTime) noexcept {
    if (!Finite(deltaTime) || deltaTime <= 0.0f) {
        return;
    }
    for (std::size_t i = 0; i < m_Particles.size();) {
        Particle &particle = m_Particles[i];
        particle.age += deltaTime;
        if (particle.age >= particle.lifetime) {
            particle = m_Particles.back();
            m_Particles.pop_back();
            continue;
        }
        particle.velocity += m_Settings.gravity * deltaTime;
        particle.position += particle.velocity * deltaTime;
        ++i;
    }
    if (m_Emitting && m_Settings.emissionRate > 0.0f) {
        m_EmissionCarry += m_Settings.emissionRate * deltaTime;
        const float whole = std::floor(m_EmissionCarry);
        m_EmissionCarry -= whole;
        const std::size_t count =
            static_cast<std::size_t>(std::min(whole, static_cast<float>(m_Settings.capacity)));
        Burst(count);
    }
}

void ParticleEmitter::Clear() noexcept {
    m_Particles.clear();
    m_EmissionCarry = 0.0f;
}

void ParticleEmitter::Draw(SpriteBatch &batch, const Render::Texture2D &texture) const {
    for (const Particle &particle : m_Particles) {
        const float t = std::clamp(particle.age / particle.lifetime, 0.0f, 1.0f);
        const float size = Lerp(m_Settings.sizeStart, m_Settings.sizeEnd, t);
        if (size <= 0.0f) {
            continue;
        }
        const Render::Color color{Lerp(m_Settings.colorStart.r, m_Settings.colorEnd.r, t),
                                  Lerp(m_Settings.colorStart.g, m_Settings.colorEnd.g, t),
                                  Lerp(m_Settings.colorStart.b, m_Settings.colorEnd.b, t),
                                  Lerp(m_Settings.colorStart.a, m_Settings.colorEnd.a, t)};
        const Rect destination{particle.position.x - size * 0.5f, particle.position.y - size * 0.5f,
                               size, size};
        batch.Draw(texture, m_Settings.source, destination, color, 0.0f, {}, false, false,
                   m_Settings.layer, 0, m_Settings.blend);
    }
}

} // namespace Engine::Render2D
