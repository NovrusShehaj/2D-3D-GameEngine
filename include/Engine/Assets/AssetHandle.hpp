// AssetHandle.hpp
//
// P07: typed generational handle. The generation protects against a handle
// accidentally referring to a slot reused for a different asset.
//
// ENG-P2-001 (F06b): a handle also records the AssetManager that issued it, so
// it is rejected by every other manager, and generations survive Shutdown, so
// a handle issued before Shutdown never resolves to an asset loaded after it.
#pragma once

#include <cstdint>

namespace Engine::Assets {

template <typename T> class AssetHandle {
  public:
    constexpr AssetHandle() noexcept = default;

    constexpr bool IsValid() const noexcept { return m_Index != 0; }
    constexpr std::uint32_t GetIndex() const noexcept { return m_Index; }
    constexpr std::uint32_t GetGeneration() const noexcept { return m_Generation; }
    constexpr std::uint32_t GetOwner() const noexcept { return m_Owner; }

    friend constexpr bool operator==(AssetHandle left, AssetHandle right) noexcept {
        return left.m_Index == right.m_Index && left.m_Generation == right.m_Generation &&
               left.m_Owner == right.m_Owner;
    }
    friend constexpr bool operator!=(AssetHandle left, AssetHandle right) noexcept {
        return !(left == right);
    }

  private:
    friend class AssetManager;
    friend class AsyncAssetLoader;
    constexpr AssetHandle(std::uint32_t index, std::uint32_t generation,
                          std::uint32_t owner) noexcept
        : m_Index(index), m_Generation(generation), m_Owner(owner) {}

    std::uint32_t m_Index = 0;
    std::uint32_t m_Generation = 0;
    std::uint32_t m_Owner = 0;
};

} // namespace Engine::Assets
