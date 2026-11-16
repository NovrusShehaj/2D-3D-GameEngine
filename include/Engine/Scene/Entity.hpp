// Entity.hpp
//
// P09: stable generational entity handle. Index zero is invalid.
#pragma once

#include <cstdint>

namespace Engine::Scene {

struct Entity {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    constexpr Entity() noexcept = default;
    constexpr Entity(std::uint32_t entityIndex, std::uint32_t entityGeneration) noexcept
        : index(entityIndex), generation(entityGeneration) {}

    constexpr bool IsValid() const noexcept { return index != 0; }
    constexpr std::uint32_t GetIndex() const noexcept { return index; }
    constexpr std::uint32_t GetGeneration() const noexcept { return generation; }

    friend constexpr bool operator==(Entity left, Entity right) noexcept {
        return left.index == right.index && left.generation == right.generation;
    }
    friend constexpr bool operator!=(Entity left, Entity right) noexcept {
        return !(left == right);
    }
};

} // namespace Engine::Scene
