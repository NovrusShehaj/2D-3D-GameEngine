// Scene.cpp
// P09: entity lifetime, component removal, and ordered system execution.
#include "Engine/Scene/Scene.hpp"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <new>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace Engine::Scene {

namespace {

// Process-unique world ids; zero is never issued, so default handles never match.
std::uint32_t NextWorldId() noexcept {
    static std::atomic<std::uint32_t> counter{0};
    std::uint32_t id = counter.fetch_add(1, std::memory_order_relaxed) + 1u;
    if (id == 0) {
        id = counter.fetch_add(1, std::memory_order_relaxed) + 1u;
    }
    return id;
}

} // namespace

Scene::Scene() : m_World(NextWorldId()) {}

Entity Scene::CreateEntity() {
    std::uint32_t index = 0;
    if (!m_Free.empty()) {
        index = m_Free.back();
        m_Free.pop_back();
    } else {
        if (m_Entities.size() >= kMaxEntities) {
            throw std::length_error("scene entity limit reached");
        }
        // Reserve the free list first so DestroyEntity can never allocate, then
        // grow the records; either failure leaves the scene unchanged.
        if (m_Free.capacity() < m_Entities.size() + 1u) {
            m_Free.reserve(std::max<std::size_t>(16u, (m_Entities.size() + 1u) * 2u));
        }
        index = static_cast<std::uint32_t>(m_Entities.size());
        m_Entities.push_back({});
    }
    EntityRecord &record = m_Entities[index];
    record.alive = true;
    ++m_AliveCount;
    return {index + 1u, record.generation, m_World};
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
    m_Identities.Remove(entity);
    m_EntityRefs.Remove(entity);
    m_IdentityIndexDirty = 1;

    EntityRecord &record = m_Entities[index];
    record.alive = false;
    --m_AliveCount;
    if (record.generation == kMaxGeneration) {
        record.retired = true; // never reissue a generation an old handle may hold
        return true;
    }
    ++record.generation;
    m_Free.push_back(index); // capacity reserved by CreateEntity: cannot allocate
    return true;
}

bool Scene::IsAlive(Entity entity) const noexcept {
    if (!entity.IsValid() || entity.world != m_World || entity.index > m_Entities.size()) {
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
                {static_cast<std::uint32_t>(index + 1u), m_Entities[index].generation, m_World});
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
void Scene::RebuildIdentityIndex() const {
    m_IdentityIndex.clear();
    for (const Entity entity : m_Identities.Entities()) {
        const Identity *identity = Get<Identity>(entity);
        if (identity != nullptr && IsValidPersistentId(identity->id)) {
            m_IdentityIndex.emplace(identity->id, entity);
        }
    }
    m_IdentityIndexDirty = 0;
}

Entity Scene::FindByIdentity(std::string_view id) const noexcept {
    if (!IsValidPersistentId(id)) {
        return {};
    }
    // O(1) hash lookup. The index is rebuilt lazily so no mutation site has
    // to remember to refresh it. A failed rebuild leaves the dirty flag set
    // and the scan fallback below still answers, so this stays noexcept.
    try {
        if (m_IdentityIndexDirty != 0) {
            RebuildIdentityIndex();
        }
        const auto found = m_IdentityIndex.find(std::string(id));
        return found != m_IdentityIndex.end() ? found->second : Entity{};
    } catch (const std::bad_alloc &) {
        for (const Entity entity : m_Identities.Entities()) {
            const Identity *identity = Get<Identity>(entity);
            if (identity != nullptr && identity->id == id) {
                return entity;
            }
        }
        return {};
    }
}

Entity Scene::Resolve(const EntityRef &reference) const noexcept {
    return FindByIdentity(reference.id);
}

bool Scene::RemapIdentities(const IdentityMap &mapping, std::string &error) {
    error.clear();
    if (mapping.empty()) {
        return true;
    }
    std::map<std::string, Entity, std::less<>> entities;
    for (const Entity entity : m_Identities.Entities()) {
        const Identity *identity = Get<Identity>(entity);
        if (identity == nullptr || !IsValidPersistentId(identity->id)) {
            error = "invalid persistent identity";
            return false;
        }
        if (!entities.emplace(identity->id, entity).second) {
            error = "duplicate persistent identity: " + identity->id;
            return false;
        }
    }
    for (const auto &[from, to] : mapping) {
        if (!IsValidPersistentId(from) || !IsValidPersistentId(to)) {
            error = "invalid persistent identity in remap";
            return false;
        }
        if (entities.find(from) == entities.end()) {
            error = "unknown persistent identity in remap: " + from;
            return false;
        }
    }
    std::map<std::string, std::string, std::less<>> finalIds;
    for (const auto &[id, entity] : entities) {
        (void)entity;
        const auto mapped = mapping.find(id);
        const std::string &target = mapped == mapping.end() ? id : mapped->second;
        if (!finalIds.emplace(target, id).second) {
            error = "persistent identity collision: " + target;
            return false;
        }
    }
    // Rewriting identities and references invalidates the index; the next
    // lookup rebuilds it from the new state.
    m_IdentityIndexDirty = 1;
    for (const auto &[id, entity] : entities) {
        const auto mapped = mapping.find(id);
        if (mapped != mapping.end()) {
            Identity *identity = Get<Identity>(entity);
            identity->id = mapped->second;
        }
    }
    for (const Entity entity : m_EntityRefs.Entities()) {
        EntityRef *reference = Get<EntityRef>(entity);
        if (reference != nullptr) {
            const auto mapped = mapping.find(reference->id);
            if (mapped != mapping.end()) {
                reference->id = mapped->second;
            }
        }
    }
    return true;
}

void Scene::AddSystem(SystemPhase phase, System system) {
    if (!system) {
        throw std::invalid_argument("scene system must be callable");
    }
    if (m_Dispatching) {
        m_PendingSystems.emplace_back(phase, std::move(system));
        return;
    }
    if (phase == SystemPhase::FixedUpdate) {
        m_FixedSystems.push_back(std::move(system));
    } else {
        m_UpdateSystems.push_back(std::move(system));
    }
}

void Scene::ClearSystems() noexcept {
    // Additions queued earlier in this dispatch are cleared with the lists.
    m_PendingSystems.clear();
    if (m_Dispatching) {
        m_ClearSystemsPending = true;
        return;
    }
    m_FixedSystems.clear();
    m_UpdateSystems.clear();
}

void Scene::ApplyPendingSystems() {
    if (m_ClearSystemsPending) {
        m_FixedSystems.clear();
        m_UpdateSystems.clear();
        m_ClearSystemsPending = false;
    }
    if (m_PendingSystems.empty()) {
        return;
    }
    std::size_t fixed = 0;
    for (const auto &pending : m_PendingSystems) {
        fixed += pending.first == SystemPhase::FixedUpdate ? 1u : 0u;
    }
    // Reserve first: the moves below cannot fail, so no queued system is lost.
    m_FixedSystems.reserve(m_FixedSystems.size() + fixed);
    m_UpdateSystems.reserve(m_UpdateSystems.size() + (m_PendingSystems.size() - fixed));
    for (auto &pending : m_PendingSystems) {
        if (pending.first == SystemPhase::FixedUpdate) {
            m_FixedSystems.push_back(std::move(pending.second));
        } else {
            m_UpdateSystems.push_back(std::move(pending.second));
        }
    }
    m_PendingSystems.clear();
}

void Scene::Dispatch(std::vector<System> &systems, float deltaTime) {
    if (m_Dispatching) {
        throw std::logic_error("Scene::FixedUpdate/Update cannot be called from a scene system");
    }
    m_Dispatching = true;
    try {
        for (System &system : systems) {
            system(*this, deltaTime);
        }
    } catch (...) {
        m_Dispatching = false;
        ApplyPendingSystems();
        throw;
    }
    m_Dispatching = false;
    ApplyPendingSystems();
}

void Scene::FixedUpdate(float deltaTime) { Dispatch(m_FixedSystems, deltaTime); }

void Scene::Update(float deltaTime) { Dispatch(m_UpdateSystems, deltaTime); }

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
    m_Identities.Swap(staged.m_Identities);
    m_EntityRefs.Swap(staged.m_EntityRefs);
    // Both sides changed identity, so both indexes are stale.
    m_IdentityIndexDirty = 1;
    staged.m_IdentityIndexDirty = 1;
    // Handles stored in the pools carry the staged world id; adopting it keeps
    // them consistent and invalidates every handle into the previous contents.
    std::swap(m_World, staged.m_World);
}

void Scene::Clear() noexcept {
    m_Transforms3D.Clear();
    m_Hierarchies.Clear();
    m_Transforms.Clear();
    m_Sprites.Clear();
    m_Tilemaps.Clear();
    m_Cameras.Clear();
    m_Tags.Clear();
    m_Identities.Clear();
    m_EntityRefs.Clear();
    m_IdentityIndex.clear();
    m_IdentityIndexDirty = 1;
    m_Entities.clear();
    m_Free.clear();
    m_AliveCount = 0;
    m_World = NextWorldId(); // every earlier handle is now foreign
    ClearSystems();
    m_Events.Clear();
}

} // namespace Engine::Scene
