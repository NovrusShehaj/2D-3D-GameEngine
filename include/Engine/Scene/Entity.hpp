// Entity.hpp
//
// P09: stable generational entity handle. Index zero is invalid.
//
// ENG-P1-001 (F02): a handle also names the world it came from. Every Scene
// instance draws a fresh, process-unique world id at construction and again on
// every Clear(), so a handle from a cleared scene, from another scene, or from
// a destroyed-and-reused slot can never compare equal to a live entity or
// resolve its components. Handles are runtime values: they are never
// serialized (scenes store components, not slots).
#pragma once

#include <cstdint>

namespace Engine::Scene {

struct Entity {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;
    std::uint32_t world = 0;

    constexpr Entity() noexcept = default;
    constexpr Entity(std::uint32_t entityIndex, std::uint32_t entityGeneration,
                     std::uint32_t entityWorld = 0) noexcept
        : index(entityIndex), generation(entityGeneration), world(entityWorld) {}

    constexpr bool IsValid() const noexcept { return index != 0; }
    constexpr std::uint32_t GetIndex() const noexcept { return index; }
    constexpr std::uint32_t GetGeneration() const noexcept { return generation; }
    constexpr std::uint32_t GetWorld() const noexcept { return world; }

    friend constexpr bool operator==(Entity left, Entity right) noexcept {
        return left.index == right.index && left.generation == right.generation &&
               left.world == right.world;
    }
    friend constexpr bool operator!=(Entity left, Entity right) noexcept {
        return !(left == right);
    }
};

} // namespace Engine::Scene
