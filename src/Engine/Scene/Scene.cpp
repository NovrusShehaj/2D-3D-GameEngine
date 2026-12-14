// Scene.cpp
// P09: entity lifetime, component removal, and ordered system execution.
#include "Engine/Scene/Scene.hpp"

#include <utility>

namespace Engine::Scene {

Entity Scene::CreateEntity() {
    std::uint32_t index = 0;
    if (!m_Free.empty()) {
        index = m_Free.back();
        m_Free.pop_back();
    } else {
        index = static_cast<std::uint32_t>(m_Entities.size());
        m_Entities.push_back({});
    }
    EntityRecord &record = m_Entities[index];
    record.alive = true;
    ++m_AliveCount;
    return {index + 1u, record.generation};
}

bool Scene::DestroyEntity(Entity entity) noexcept {
    if (!IsAlive(entity)) {
        return false;
    }
    const std::uint32_t index = entity.index - 1u;
    for (auto child : m_Hierarchies.Entities()) {
        auto *h = Get<Hierarchy>(child);
        if (h && h->parent == entity)
            h->parent = {};
    }
    m_Hierarchies.Remove(entity);
    m_Transforms3D.Remove(entity);
    m_Transforms.Remove(entity);
    m_Sprites.Remove(entity);
    m_Tilemaps.Remove(entity);
    m_Cameras.Remove(entity);
    m_Tags.Remove(entity);

    EntityRecord &record = m_Entities[index];
    record.alive = false;
    ++record.generation;
    if (record.generation == 0) {
        record.generation = 1;
    }
    m_Free.push_back(index);
    --m_AliveCount;
    return true;
}

bool Scene::IsAlive(Entity entity) const noexcept {
    if (!entity.IsValid() || entity.index > m_Entities.size()) {
        return false;
    }
    const EntityRecord &record = m_Entities[entity.index - 1u];
    return record.alive && record.generation == entity.generation;
}

std::vector<Entity> Scene::GetEntities() const {
    std::vector<Entity> entities;
    entities.reserve(m_AliveCount);
    for (std::size_t index = 0; index < m_Entities.size(); ++index) {
        if (m_Entities[index].alive) {
            entities.push_back(
                {static_cast<std::uint32_t>(index + 1u), m_Entities[index].generation});
        }
    }
    return entities;
}

bool Scene::SetParent(Entity child, Entity parent) {
    if (!IsAlive(child) || (parent.IsValid() && !IsAlive(parent)))
        return false;
    std::size_t steps = 0;
    for (auto p = parent; p.IsValid();) {
        if (p == child || ++steps > m_AliveCount)
            return false;
        auto *h = Get<Hierarchy>(p);
        p = h ? h->parent : Entity{};
    }
    if (auto *h = Get<Hierarchy>(child))
        h->parent = parent;
    else
        Add(child, Hierarchy{parent});
    return true;
}
Mat4 Scene::GetWorldTransform(Entity entity) const {
    if (!IsAlive(entity))
        throw std::invalid_argument("stale transform entity");
    Mat4 world;
    std::size_t steps = 0;
    for (auto p = entity; p.IsValid();) {
        if (!IsAlive(p) || ++steps > m_AliveCount)
            throw std::logic_error("invalid hierarchy");
        if (auto *t = Get<Transform3D>(p))
            world = t->LocalMatrix() * world;
        auto *h = Get<Hierarchy>(p);
        p = h ? h->parent : Entity{};
    }
    return world;
}
void Scene::AddSystem(SystemPhase phase, System system) {
    if (phase == SystemPhase::FixedUpdate) {
        m_FixedSystems.push_back(std::move(system));
    } else {
        m_UpdateSystems.push_back(std::move(system));
    }
}

void Scene::ClearSystems() noexcept {
    m_FixedSystems.clear();
    m_UpdateSystems.clear();
}

void Scene::FixedUpdate(float deltaTime) {
    for (System &system : m_FixedSystems) {
        system(*this, deltaTime);
    }
}

void Scene::Update(float deltaTime) {
    for (System &system : m_UpdateSystems) {
        system(*this, deltaTime);
    }
}

void Scene::TakeContents(Scene &staged) noexcept {
    m_Entities.swap(staged.m_Entities);
    m_Free.swap(staged.m_Free);
    std::swap(m_AliveCount, staged.m_AliveCount);
    m_Transforms3D.Swap(staged.m_Transforms3D);
    m_Hierarchies.Swap(staged.m_Hierarchies);
    m_Transforms.Swap(staged.m_Transforms);
    m_Sprites.Swap(staged.m_Sprites);
    m_Tilemaps.Swap(staged.m_Tilemaps);
    m_Cameras.Swap(staged.m_Cameras);
    m_Tags.Swap(staged.m_Tags);
}

void Scene::Clear() noexcept {
    m_Transforms3D.Clear();
    m_Hierarchies.Clear();
    m_Transforms.Clear();
    m_Sprites.Clear();
    m_Tilemaps.Clear();
    m_Cameras.Clear();
    m_Tags.Clear();
    m_Entities.clear();
    m_Free.clear();
    m_AliveCount = 0;
    ClearSystems();
    m_Events.Clear();
}

} // namespace Engine::Scene
