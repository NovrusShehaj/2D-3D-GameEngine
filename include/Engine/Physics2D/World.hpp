#pragma once
#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include <cstdint>
#include <map>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Engine::Render2D {
class DebugDraw;
class SpriteBatch;
struct Tilemap;
} // namespace Engine::Render2D
namespace Engine::Physics2D {
using BodyId = std::uint64_t;
struct Filter {
    std::uint32_t layer = 1, mask = ~0u;
};
struct Collider {
    Rect bounds;
    Filter filter{};
    bool trigger = false;
    bool oneWay = false;
};
struct Hit {
    BodyId body = 0;
    float fraction = 1;
    Vec2 normal;
};
struct MoveResult {
    Vec2 displacement;
    std::vector<Hit> contacts;
};
struct TriggerEvent {
    BodyId first, second;
    bool entered;
};
// Main-thread only. Y points down. Stable, never reused IDs, sorted query results.
// BeginStep -> move platforms -> controllers/bodies -> EndStep, once per fixed tick.
class World {
  public:
    explicit World(float cellSize = 64);
    BodyId Add(Collider collider);
    bool Remove(BodyId id);
    const Collider *Get(BodyId id) const;
    Vec2 GetStepDisplacement(BodyId id) const;
    std::size_t GetBodyCount() const noexcept { return m_Bodies.size(); }
    std::vector<BodyId> AddTileGrid(const Render2D::Tilemap &map, Vec2 origin = {},
                                    Filter filter = {});
    void BeginStep();
    void EndStep();
    const std::vector<TriggerEvent> &GetTriggerEvents() const { return m_Events; }
    // Initial penetration is rejected. Sweeps slide along solids; triggers never block.
    // Limits: +/- 1,000,000 coordinates; <= 10,000 units of movement per tick.
    MoveResult Move(BodyId id, Vec2 displacement, bool ignoreOneWay = false, BodyId ignoreBody = 0);
    std::vector<BodyId> Overlap(Rect box, Filter filter = {}, BodyId ignore = 0) const;
    Hit BoxCast(Rect box, Vec2 displacement, Filter filter = {}, BodyId ignore = 0,
                bool ignoreOneWay = false, BodyId ignoreBody = 0) const;
    Hit RayCast(Vec2 origin, Vec2 displacement, Filter filter = {}, BodyId ignore = 0) const;
    void Draw(Render2D::DebugDraw &draw, Render2D::SpriteBatch &batch) const;

  private:
    using Cell = std::pair<int, int>;
    std::vector<Cell> Cells(Rect box) const;
    std::vector<BodyId> Candidates(Rect box) const;
    void Index(BodyId id, Rect box, bool add);
    float m_CellSize;
    BodyId m_Next = 1;
    std::map<BodyId, Collider> m_Bodies;
    struct CellHash {
        std::size_t operator()(Cell c) const noexcept {
            const auto x = static_cast<std::uint32_t>(c.first);
            const auto y = static_cast<std::uint32_t>(c.second);
            return std::hash<std::uint64_t>{}((static_cast<std::uint64_t>(x) << 32) | y);
        }
    };
    std::unordered_map<Cell, std::set<BodyId>, CellHash> m_Grid;
    std::map<BodyId, Vec2> m_Displacements;
    std::set<std::pair<BodyId, BodyId>> m_Pairs, m_Crossings;
    std::vector<TriggerEvent> m_Events;
};
} // namespace Engine::Physics2D
