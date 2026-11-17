// AssetHandle.hpp
//
// P07: typed generational handle. The generation protects against a handle
// accidentally referring to a slot reused for a different asset.
#pragma once

#include <cstdint>

namespace Engine::Assets {

template <typename T> class AssetHandle {
  public:
    constexpr AssetHandle() noexcept = default;

    constexpr bool IsValid() const noexcept { return m_Index != 0; }
    constexpr std::uint32_t GetIndex() const noexcept { return m_Index; }
    constexpr std::uint32_t GetGeneration() const noexcept { return m_Generation; }

    friend constexpr bool operator==(AssetHandle left, AssetHandle right) noexcept {
        return left.m_Index == right.m_Index && left.m_Generation == right.m_Generation;
    }
    friend constexpr bool operator!=(AssetHandle left, AssetHandle right) noexcept {
        return !(left == right);
    }

  private:
    friend class AssetManager;
    friend class AsyncAssetLoader;
    constexpr AssetHandle(std::uint32_t index, std::uint32_t generation) noexcept
        : m_Index(index), m_Generation(generation) {}

    std::uint32_t m_Index = 0;
    std::uint32_t m_Generation = 0;
};

} // namespace Engine::Assets
