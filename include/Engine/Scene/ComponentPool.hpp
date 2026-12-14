// ComponentPool.hpp
//
// P09: small in-house sparse-set component store. Dense component data plus a
// sparse entity-index map keeps iteration compact and lookup O(1).
#pragma once

#include "Entity.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace Engine::Scene {

template <typename T> class ComponentPool {
  public:
    static constexpr std::uint32_t kInvalid = std::numeric_limits<std::uint32_t>::max();

    // ENG-P1-001: capacity is reserved and the component stored before the
    // sparse index is published, so a failed allocation leaves the pool exactly
    // as it was (no index pointing at a missing component).
    T &Add(Entity entity, T component) {
        if (!entity.IsValid()) {
            throw std::invalid_argument("component add requires a valid entity");
        }
        EnsureSparse(entity.index);
        const std::uint32_t existing = m_Sparse[entity.index];
        if (existing != kInvalid) {
            // Same slot: replace the component (and a stale owner, if any).
            m_Dense[existing] = std::move(component);
            m_Entities[existing] = entity;
            return m_Dense[existing];
        }
        if (m_Dense.size() >= static_cast<std::size_t>(kInvalid)) {
            throw std::length_error("component pool is full");
        }
        Grow(m_Dense);
        Grow(m_Entities);
        const std::uint32_t denseIndex = static_cast<std::uint32_t>(m_Dense.size());
        m_Dense.push_back(std::move(component)); // capacity reserved: no reallocation
        m_Entities.push_back(entity);            // capacity reserved: cannot throw
        m_Sparse[entity.index] = denseIndex;
        return m_Dense.back();
    }

    T *Get(Entity entity) noexcept {
        if (!entity.IsValid() || entity.index >= m_Sparse.size()) {
            return nullptr;
        }
        const std::uint32_t denseIndex = m_Sparse[entity.index];
        if (denseIndex == kInvalid || denseIndex >= m_Dense.size() ||
            m_Entities[denseIndex] != entity) {
            return nullptr;
        }
        return &m_Dense[denseIndex];
    }

    const T *Get(Entity entity) const noexcept {
        if (!entity.IsValid() || entity.index >= m_Sparse.size()) {
            return nullptr;
        }
        const std::uint32_t denseIndex = m_Sparse[entity.index];
        if (denseIndex == kInvalid || denseIndex >= m_Dense.size() ||
            m_Entities[denseIndex] != entity) {
            return nullptr;
        }
        return &m_Dense[denseIndex];
    }

    bool Has(Entity entity) const noexcept { return Get(entity) != nullptr; }

    bool Remove(Entity entity) noexcept {
        if (!entity.IsValid() || entity.index >= m_Sparse.size()) {
            return false;
        }
        const std::uint32_t denseIndex = m_Sparse[entity.index];
        if (denseIndex == kInvalid || denseIndex >= m_Dense.size() ||
            m_Entities[denseIndex] != entity) {
            return false;
        }

        const std::uint32_t last = static_cast<std::uint32_t>(m_Dense.size() - 1);
        if (denseIndex != last) {
            m_Dense[denseIndex] = std::move(m_Dense[last]);
            m_Entities[denseIndex] = m_Entities[last];
            m_Sparse[m_Entities[denseIndex].index] = denseIndex;
        }
        m_Dense.pop_back();
        m_Entities.pop_back();
        m_Sparse[entity.index] = kInvalid;
        return true;
    }

    std::vector<Entity> Entities() const {
        std::vector<Entity> result;
        result.reserve(m_Entities.size());
        for (const Entity entity : m_Entities) {
            result.push_back(entity);
        }
        return result;
    }

    template <typename Fn> void ForEach(Fn &&fn) {
        for (std::size_t i = 0; i < m_Dense.size(); ++i) {
            fn(m_Entities[i], m_Dense[i]);
        }
    }

    template <typename Fn> void ForEach(Fn &&fn) const {
        for (std::size_t i = 0; i < m_Dense.size(); ++i) {
            fn(m_Entities[i], m_Dense[i]);
        }
    }

    std::size_t Size() const noexcept { return m_Dense.size(); }
    void Swap(ComponentPool &other) noexcept {
        m_Dense.swap(other.m_Dense);
        m_Entities.swap(other.m_Entities);
        m_Sparse.swap(other.m_Sparse);
    }
    void Clear() noexcept {
        m_Dense.clear();
        m_Entities.clear();
        m_Sparse.clear();
    }

  private:
    template <typename Vector> static void Grow(Vector &vector) {
        if (vector.size() == vector.capacity()) {
            vector.reserve(vector.capacity() < 8 ? 8 : vector.capacity() * 2);
        }
    }

    void EnsureSparse(std::uint32_t entityIndex) {
        if (m_Sparse.size() <= entityIndex) {
            m_Sparse.resize(static_cast<std::size_t>(entityIndex) + 1u, kInvalid);
        }
    }

    std::vector<T> m_Dense;
    std::vector<Entity> m_Entities;
    std::vector<std::uint32_t> m_Sparse;
};

} // namespace Engine::Scene
