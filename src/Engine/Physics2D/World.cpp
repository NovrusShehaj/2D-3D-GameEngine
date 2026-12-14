#include "Engine/Physics2D/World.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
namespace Engine::Physics2D {
namespace {
bool Valid(Rect b) {
    return std::isfinite(b.x) && std::isfinite(b.y) && std::isfinite(b.width) &&
           std::isfinite(b.height) && b.width >= 0 && b.height >= 0 && std::abs(b.x) <= 1000000 &&
           std::abs(b.y) <= 1000000 && std::abs(b.Right()) <= 1000000 &&
           std::abs(b.Bottom()) <= 1000000;
}
bool Intersects(Rect a, Rect b) {
    return a.x < b.Right() && a.Right() > b.x && a.y < b.Bottom() && a.Bottom() > b.y;
}
bool Matches(Filter a, Filter b) { return (a.layer & b.mask) && (b.layer & a.mask); }
Rect Union(Rect b, Vec2 d) {
    return {std::min(b.x, b.x + d.x), std::min(b.y, b.y + d.y), b.width + std::abs(d.x),
            b.height + std::abs(d.y)};
}
// ENG-P1-004: `preferVertical` resolves an exact corner (both axes entering at
// the same instant) as a vertical contact; one-way colliders use it so that a
// diagonal landing on a platform's corner counts as a landing.
Hit Sweep(Rect a, Vec2 d, Rect b, bool preferVertical = false) {
    float entry = -std::numeric_limits<float>::infinity();
    float leave = std::numeric_limits<float>::infinity();
    Vec2 normal;
    for (int axis = 0; axis < 2; ++axis) {
        const float lo = axis == 0 ? a.x : a.y;
        const float hi = axis == 0 ? a.Right() : a.Bottom();
        const float blo = axis == 0 ? b.x : b.y;
        const float bhi = axis == 0 ? b.Right() : b.Bottom();
        const float delta = axis == 0 ? d.x : d.y;
        if (delta == 0) {
            // P13 fix: a zero-extent axis (a ray) uses half-open [blo, bhi), like
            // Rect::Contains, so a ray on the seam between two tiles hits one.
            const bool outside = lo == hi ? (lo < blo || lo >= bhi) : (hi <= blo || lo >= bhi);
            if (outside)
                return {};
            continue;
        }
        float near = (blo - hi) / delta, far = (bhi - lo) / delta;
        if (near > far)
            std::swap(near, far);
        if (near > entry || (preferVertical && axis == 1 && near == entry)) {
            entry = near;
            normal =
                axis == 0 ? Vec2{delta > 0 ? -1.0f : 1.0f, 0} : Vec2{0, delta > 0 ? -1.0f : 1.0f};
        }
        leave = std::min(leave, far);
    }
    if (entry < 0 || entry > 1 || entry >= leave)
        return {};
    return {1, entry, normal};
}
} // namespace
World::World(float cellSize) : m_CellSize(cellSize) {
    if (!std::isfinite(cellSize) || cellSize < 1)
        throw std::invalid_argument("invalid cell size");
}
std::vector<World::Cell> World::Cells(Rect b) const {
    if (!Valid(b))
        throw std::invalid_argument("invalid collision bounds");
    const int x0 = static_cast<int>(std::floor(b.x / m_CellSize));
    const int y0 = static_cast<int>(std::floor(b.y / m_CellSize));
    const int x1 = static_cast<int>(std::floor(b.Right() / m_CellSize));
    const int y1 = static_cast<int>(std::floor(b.Bottom() / m_CellSize));
    if (static_cast<double>(x1 - x0 + 1) * (y1 - y0 + 1) > 1000000)
        throw std::length_error("query too large");
    std::vector<Cell> cells;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            cells.emplace_back(x, y);
    return cells;
}
void World::Index(BodyId id, Rect box, bool add) {
    for (auto cell : Cells(box)) {
        if (add)
            m_Grid[cell].insert(id);
        else {
            auto it = m_Grid.find(cell);
            if (it != m_Grid.end()) {
                it->second.erase(id);
                if (it->second.empty())
                    m_Grid.erase(it);
            }
        }
    }
}
std::vector<BodyId> World::Candidates(Rect box) const {
    std::set<BodyId> ids;
    for (auto cell : Cells(box)) {
        auto it = m_Grid.find(cell);
        if (it != m_Grid.end())
            ids.insert(it->second.begin(), it->second.end());
    }
    return {ids.begin(), ids.end()};
}
BodyId World::Add(Collider c) {
    if (!Valid(c.bounds) || c.bounds.width <= 0 || c.bounds.height <= 0 ||
        c.bounds.Right() <= c.bounds.x || c.bounds.Bottom() <= c.bounds.y)
        throw std::invalid_argument("invalid collider");
    const auto cells = Cells(c.bounds);
    (void)cells;
    const BodyId id = m_Next++;
    m_Bodies.emplace(id, c);
    Index(id, c.bounds, true);
    return id;
}
bool World::Remove(BodyId id) {
    auto it = m_Bodies.find(id);
    if (it == m_Bodies.end())
        return false;
    Index(id, it->second.bounds, false);
    m_Bodies.erase(it);
    m_Displacements.erase(id);
    // Drop the dead id from pending crossings. A body removed between Move() and
    // EndStep() would otherwise still publish an enter event naming a body that no
    // longer exists, because EndStep() unions m_Crossings into the event set.
    // m_Pairs is deliberately left alone: EndStep() rebuilds it from live bodies
    // every tick, and any previously published pair missing from that rebuild
    // (including one whose body was just removed) emits one final exit so a
    // survivor can clean up. Clearing it here would suppress that exit.
    for (auto crossing = m_Crossings.begin(); crossing != m_Crossings.end();) {
        if (crossing->first == id || crossing->second == id) {
            crossing = m_Crossings.erase(crossing);
        } else {
            ++crossing;
        }
    }
    return true;
}
const Collider *World::Get(BodyId id) const {
    auto it = m_Bodies.find(id);
    return it == m_Bodies.end() ? nullptr : &it->second;
}
Vec2 World::GetStepDisplacement(BodyId id) const {
    auto it = m_Displacements.find(id);
    return it == m_Displacements.end() ? Vec2{} : it->second;
}
std::vector<BodyId> World::AddTileGrid(const Render2D::Tilemap &map, Vec2 origin, Filter filter) {
    if (!map.IsValid())
        throw std::invalid_argument("invalid tile grid");
    std::vector<BodyId> ids;
    try {
        for (int y = 0; y < map.height; ++y)
            for (int x = 0; x < map.width; ++x)
                if (map.GetTile(x, y) != 0)
                    ids.push_back(Add(
                        {{origin.x + static_cast<float>(x) * static_cast<float>(map.tileWidth),
                          origin.y + static_cast<float>(y) * static_cast<float>(map.tileHeight),
                          static_cast<float>(map.tileWidth), static_cast<float>(map.tileHeight)},
                         filter,
                         false,
                         false}));
    } catch (...) {
        for (auto id : ids)
            Remove(id);
        throw;
    }
    return ids;
}
std::vector<BodyId> World::Overlap(Rect box, Filter filter, BodyId ignore) const {
    std::vector<BodyId> ids;
    for (auto id : Candidates(box)) {
        const auto &c = m_Bodies.at(id);
        if (id != ignore && Matches(filter, c.filter) && Intersects(box, c.bounds))
            ids.push_back(id);
    }
    return ids;
}
Hit World::BoxCast(Rect box, Vec2 d, Filter filter, BodyId ignore, bool ignoreOneWay,
                   BodyId ignoreBody) const {
    if (!Valid(box))
        throw std::invalid_argument("invalid cast bounds");
    if (!std::isfinite(d.x) || !std::isfinite(d.y) || std::abs(d.x) > 10000 ||
        std::abs(d.y) > 10000)
        throw std::invalid_argument("movement exceeds limit");
    Hit best;
    for (auto id : Candidates(Union(box, d))) {
        const auto &c = m_Bodies.at(id);
        if (id == ignore || id == ignoreBody || c.trigger || !Matches(filter, c.filter))
            continue;
        if (c.oneWay && (ignoreOneWay || d.y <= 0 || box.Bottom() > c.bounds.y))
            continue;
        auto hit = Sweep(box, d, c.bounds, c.oneWay);
        // ENG-P1-004 (F05): a one-way collider blocks only an entry through its
        // top face. A sweep that first reaches a side passes through it.
        if (c.oneWay && hit.body && hit.normal.y >= 0)
            continue;
        if (hit.body && (!best.body || hit.fraction < best.fraction)) {
            best = hit;
            best.body = id;
        }
    }
    return best;
}
Hit World::RayCast(Vec2 origin, Vec2 d, Filter filter, BodyId ignore) const {
    const Hit swept = BoxCast({origin.x, origin.y, 0, 0}, d, filter, ignore);
    for (auto id : Candidates({origin.x, origin.y, 0, 0})) {
        const auto &c = m_Bodies.at(id);
        if (id != ignore && !c.trigger && Matches(filter, c.filter) &&
            c.bounds.Contains(origin.x, origin.y))
            return {id, 0, {}};
    }
    return swept;
}
MoveResult World::Move(BodyId id, Vec2 d, bool ignoreOneWay, BodyId ignoreBody) {
    auto it = m_Bodies.find(id);
    if (it == m_Bodies.end())
        throw std::invalid_argument("stale body");
    Collider &c = it->second;
    (void)BoxCast(c.bounds, d, c.filter, id, ignoreOneWay, ignoreBody); // validate before mutation
    for (auto other : Overlap(c.bounds, c.filter, id)) {
        const auto &o = m_Bodies.at(other);
        if (other != ignoreBody && !c.trigger && !o.trigger && !o.oneWay)
            throw std::logic_error("initial penetration");
    }
    MoveResult result;
    Rect box = c.bounds;
    for (int iteration = 0; iteration < 3 && (d.x != 0 || d.y != 0); ++iteration) {
        Hit hit = c.trigger ? Hit{} : BoxCast(box, d, c.filter, id, ignoreOneWay, ignoreBody);
        Vec2 travel = d * (hit.body ? hit.fraction : 1.0f);
        for (auto other : Candidates(Union(box, travel))) {
            const auto &o = m_Bodies.at(other);
            // P13 fix: a sweep that only reaches the trigger's edge at the end of the
            // motion (fraction == 1) is a zero-area touch, not a crossing.
            if (other != id && (c.trigger || o.trigger) && Matches(c.filter, o.filter)) {
                const Hit crossing = Sweep(box, travel, o.bounds);
                if (Intersects(box, o.bounds) || (crossing.body && crossing.fraction < 1))
                    m_Crossings.insert(std::minmax(id, other));
            }
        }
        box.x += travel.x;
        box.y += travel.y;
        result.displacement += travel;
        if (!hit.body)
            break;
        // Snap the collision coordinate exactly, avoiding accumulated round-off
        // penetration. ENG-P1-003 (F05): `target.y - box.height` is rounded, so
        // the reconstructed edge `box.y + box.height` can land just inside the
        // solid (e.g. a 10-unit box on y = 0.1). Step the snapped coordinate
        // outward one float at a time until the edge is flush or clear; the
        // far edges (x = Right(), y = Bottom()) are assigned exactly already.
        const Rect target = m_Bodies.at(hit.body).bounds;
        if (hit.normal.x < 0) {
            box.x = target.x - box.width;
            for (int step = 0; step < 64 && box.x + box.width > target.x; ++step)
                box.x = std::nextafter(box.x, -std::numeric_limits<float>::infinity());
        }
        if (hit.normal.x > 0)
            box.x = target.Right();
        if (hit.normal.y < 0) {
            box.y = target.y - box.height;
            for (int step = 0; step < 64 && box.y + box.height > target.y; ++step)
                box.y = std::nextafter(box.y, -std::numeric_limits<float>::infinity());
        }
        if (hit.normal.y > 0)
            box.y = target.Bottom();
        result.contacts.push_back(hit);
        d = d * (1 - hit.fraction);
        if (hit.normal.x != 0)
            d.x = 0;
        if (hit.normal.y != 0)
            d.y = 0;
    }
    result.displacement = {box.x - c.bounds.x, box.y - c.bounds.y};
    Index(id, c.bounds, false);
    c.bounds = box;
    Index(id, box, true);
    m_Displacements[id] += result.displacement;
    return result;
}
void World::BeginStep() {
    m_Displacements.clear();
    m_Events.clear();
    m_Crossings.clear();
}
void World::EndStep() {
    std::set<std::pair<BodyId, BodyId>> current;
    for (const auto &[id, c] : m_Bodies)
        if (c.trigger)
            for (auto other : Overlap(c.bounds, c.filter, id))
                current.insert(std::minmax(id, other));
    auto touched = current;
    touched.insert(m_Crossings.begin(), m_Crossings.end());
    for (auto pair : touched)
        if (!m_Pairs.count(pair))
            m_Events.push_back({pair.first, pair.second, true});
    auto previous = m_Pairs;
    previous.insert(touched.begin(), touched.end());
    for (auto pair : previous)
        if (!current.count(pair))
            m_Events.push_back({pair.first, pair.second, false});
    m_Pairs = std::move(current);
}
void World::Draw(Render2D::DebugDraw &draw, Render2D::SpriteBatch &batch) const {
    for (const auto &[id, c] : m_Bodies) {
        (void)id;
        draw.Rectangle(batch, c.bounds,
                       c.trigger ? Render::Color(1, 1, 0, 1) : Render::Color(0, 1, 0, 1));
    }
}
} // namespace Engine::Physics2D
