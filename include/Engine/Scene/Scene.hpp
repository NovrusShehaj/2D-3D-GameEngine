// Scene.hpp
//
// P09: in-house sparse-set entity/component scene with ordered fixed/update
// systems and a gameplay event bus.
#pragma once

#include "ComponentPool.hpp"
#include "Components.hpp"
#include "Entity.hpp"
#include "EventBus.hpp"
#include "Identity.hpp"

#include <cstddef>
#include <functional>
#include <stdexcept>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Engine::Scene {

class SceneSerializer;

// ENG-P1-001 (F02) lifetime domains: each Scene has a world id that is unique
// in the process and replaced by Clear(); see Entity.hpp. A destroyed slot is
// reused with the next generation, and a slot whose generation would wrap is
// retired for good instead of reusing a generation an old handle may hold.
// Creating entities and adding components reserve storage before publishing,
// so an allocation failure leaves the scene and every existing handle intact,
// and DestroyEntity never allocates.
class Scene {
  public:
    using System = std::function<void(Scene &, float)>;
    enum class SystemPhase { FixedUpdate, Update };

    // The largest generation a slot reaches before it is retired.
    static constexpr std::uint32_t kMaxGeneration = 0xFFFFFFFFu;
    // Slots per scene (handle indices are 1-based 32-bit values).
    static constexpr std::size_t kMaxEntities = 0xFFFFFFFEu;

    Scene();
    ~Scene() = default;

    Scene(const Scene &) = delete;
    Scene &operator=(const Scene &) = delete;

    Entity CreateEntity();
    bool DestroyEntity(Entity entity) noexcept;
    bool IsAlive(Entity entity) const noexcept;
    std::size_t GetEntityCount() const noexcept { return m_AliveCount; }
    // The current world id (changes on Clear()); handles carry it.
    std::uint32_t GetWorldId() const noexcept { return m_World; }
    std::vector<Entity> GetEntities() const;

    template <typename T> T &Add(Entity entity, T component) {
        // ENG-P2-003: identity lookup is O(1). The index is rebuilt lazily on
        // the next FindByIdentity after any identity change, so this path keeps
        // its existing no-allocation guarantee (DestroyEntity never allocates,
        // and Add must not introduce a throw path).
        if (!IsAlive(entity)) {
            throw std::invalid_argument("component add requires a live entity");
        }
        if constexpr (std::is_same_v<T, Identity>) {
            // Adding over an existing Identity replaces the stored id, so the
            // lookup index is stale afterwards. Dirty it here rather than in
            // ComponentPool::Add, which is generic and must keep its
            // no-allocation guarantee.
            m_IdentityIndexDirty = 1;
        }
        return Pool<T>().Add(entity, std::move(component));
    }

    template <typename T> T *Get(Entity entity) noexcept {
        return IsAlive(entity) ? Pool<T>().Get(entity) : nullptr;
    }

    template <typename T> const T *Get(Entity entity) const noexcept {
        return IsAlive(entity) ? Pool<T>().Get(entity) : nullptr;
    }

    template <typename T> bool Has(Entity entity) const noexcept {
        return Get<T>(entity) != nullptr;
    }

    template <typename T> bool Remove(Entity entity) noexcept {
        if (!IsAlive(entity)) {
            return false;
        }
        if constexpr (std::is_same_v<T, Identity>) {
            // Direct identity removal (not via DestroyEntity) still
            // invalidates the O(1) lookup index.
            const bool removed = Pool<T>().Remove(entity);
            if (removed) {
                m_IdentityIndexDirty = 1;
            }
            return removed;
        } else {
            return Pool<T>().Remove(entity);
        }
    }

    // Returns a copy so callers may destroy entities while iterating it.
    template <typename T> std::vector<Entity> View() const { return Pool<T>().Entities(); }

    // Reject stale parents/cycles. Removing a parent detaches its children.
    bool SetParent(Entity child, Entity parent);
    Mat4 GetWorldTransform(Entity entity) const;

    // ENG-P2-003: resolve persistent identifiers and EntityRef targets.
    // Lookup is O(1): identities are held in a hash index rebuilt lazily
    // whenever the identity set changes, so it is correct after any Add,
    // Remove, DestroyEntity, Remap, scene swap or Clear without any caller
    // having to invalidate it.
    Entity FindByIdentity(std::string_view id) const noexcept;
    Entity Resolve(const EntityRef &reference) const noexcept;
    // Atomically remaps Identity components and EntityRef targets. Unknown
    // sources, invalid IDs, duplicate mapped destinations and collisions with
    // unmapped IDs fail with `error` set and leave the scene unchanged.
    bool RemapIdentities(const IdentityMap &mapping, std::string &error);
    // ENG-P1-002 (F04): systems run in insertion order. A system may add
    // systems, clear them, or clear the scene while a phase is dispatching: the
    // system lists are never modified mid-dispatch. Those edits are queued and
    // applied when the dispatch returns (normally or by exception), so an
    // added system first runs on the next dispatch and a cleared list stops
    // running on the next dispatch. Calling FixedUpdate/Update from inside a
    // system throws std::logic_error. AddSystem rejects an empty callable.
    void AddSystem(SystemPhase phase, System system);
    void ClearSystems() noexcept;
    void FixedUpdate(float deltaTime);
    void Update(float deltaTime);
    std::size_t GetSystemCount(SystemPhase phase) const noexcept {
        return phase == SystemPhase::FixedUpdate ? m_FixedSystems.size() : m_UpdateSystems.size();
    }

    EventBus &GetEvents() noexcept { return m_Events; }
    const EventBus &GetEvents() const noexcept { return m_Events; }

    // Clears entities, components, systems, and event subscriptions.
    void Clear() noexcept;

  private:
    friend class SceneSerializer;
    friend struct SceneTestAccess; // test-only seam (generation wrap)

    // ENG-P0-004: commit point for a fully validated staged scene. Exchanges
    // entities and components with `staged`; systems and event subscriptions
    // stay with their scene. Cannot fail.
    void TakeContents(Scene &staged) noexcept;

    struct EntityRecord {
        std::uint32_t generation = 1;
        bool alive = false;
        bool retired = false; // generation exhausted; the slot is never reused
    };

    template <typename T> ComponentPool<T> &Pool() {
        static_assert(std::is_same_v<T, Transform2D> || std::is_same_v<T, Sprite> ||
                          std::is_same_v<T, TilemapRef> || std::is_same_v<T, Camera> ||
                          std::is_same_v<T, Tag> || std::is_same_v<T, Transform3D> ||
                          std::is_same_v<T, Hierarchy> || std::is_same_v<T, Identity> ||
                          std::is_same_v<T, EntityRef>,
                      "unsupported scene component");
        if constexpr (std::is_same_v<T, Transform2D>) {
            return m_Transforms;
        } else if constexpr (std::is_same_v<T, Sprite>) {
            return m_Sprites;
        } else if constexpr (std::is_same_v<T, TilemapRef>) {
            return m_Tilemaps;
        } else if constexpr (std::is_same_v<T, Camera>) {
            return m_Cameras;
        } else if constexpr (std::is_same_v<T, Transform3D>) {
            return m_Transforms3D;
        } else if constexpr (std::is_same_v<T, Hierarchy>) {
            return m_Hierarchies;
        } else if constexpr (std::is_same_v<T, Identity>) {
            return m_Identities;
        } else if constexpr (std::is_same_v<T, EntityRef>) {
            return m_EntityRefs;
        } else {
            return m_Tags;
        }
    }

    template <typename T> const ComponentPool<T> &Pool() const {
        return const_cast<Scene *>(this)->Pool<T>();
    }

    std::vector<EntityRecord> m_Entities;
    std::vector<std::uint32_t> m_Free;
    std::size_t m_AliveCount = 0;
    std::uint32_t m_World = 0;

    ComponentPool<Transform3D> m_Transforms3D;
    ComponentPool<Hierarchy> m_Hierarchies;
    ComponentPool<Transform2D> m_Transforms;
    ComponentPool<Sprite> m_Sprites;
    ComponentPool<TilemapRef> m_Tilemaps;
    ComponentPool<Camera> m_Cameras;
    ComponentPool<Tag> m_Tags;
    ComponentPool<Identity> m_Identities;
    ComponentPool<EntityRef> m_EntityRefs;
    // id -> entity, for O(1) FindByIdentity. m_IdentityIndexDirty is set by
    // every mutation that can change it; the map is rebuilt on next lookup.
    // Lazy so nothing on a hot path (or in a noexcept function such as
    // DestroyEntity) has to allocate or handle a bad_alloc.
    mutable std::unordered_map<std::string, Entity> m_IdentityIndex;
    mutable std::size_t m_IdentityIndexDirty = 1;
    void RebuildIdentityIndex() const;

    void Dispatch(std::vector<System> &systems, float deltaTime);
    void ApplyPendingSystems();

    std::vector<System> m_FixedSystems;
    std::vector<System> m_UpdateSystems;
    std::vector<std::pair<SystemPhase, System>> m_PendingSystems;
    bool m_Dispatching = false;
    bool m_ClearSystemsPending = false;
    EventBus m_Events;
};

} // namespace Engine::Scene
