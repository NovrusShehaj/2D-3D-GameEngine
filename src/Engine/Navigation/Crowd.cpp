#include "Engine/Navigation/Crowd.hpp"
#include "NavMeshInternal.hpp"
#include <DetourCrowd.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <stdexcept>
namespace Engine::Navigation {
namespace {
float DistanceXZ(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}
} // namespace
struct Crowd::Impl {
    NavMesh *nav = nullptr;
    dtCrowd *crowd = nullptr;
    CrowdLodSettings lod;
    QueryFilter filter;
    std::size_t maxAgents = 0;
    float maxRadius = .6f;
    Vec3 focus;
    std::uint64_t next = 1, tick = 0;
    struct Agent {
        AgentParams params;
        Vec3 position, velocity, target;
        bool hasTarget = false;
        AgentLod lod = AgentLod::Far;
        AgentMotion motion = AgentMotion::Idle;
        int slot = -1;
        std::vector<Vec3> path;
        std::size_t pathIndex = 0;
        std::uint64_t pathGeneration = 0, requestGeneration = 0;
        bool pathPartial = false;
        float pending = 0;
    };
    std::map<AgentId, Agent> agents;
    CrowdStatistics stats;
    ~Impl() { dtFreeCrowd(crowd); }
    dtNavMesh *Mesh() const { return nav->m_Impl->mesh; }
    dtCrowdAgentParams Params(const AgentParams &p) const {
        dtCrowdAgentParams d{};
        d.radius = p.radius;
        d.height = p.height;
        d.maxAcceleration = p.maxAcceleration;
        d.maxSpeed = p.maxSpeed;
        d.collisionQueryRange = p.radius * 12;
        d.pathOptimizationRange = p.radius * 30;
        d.separationWeight = p.separationWeight;
        d.updateFlags = DT_CROWD_ANTICIPATE_TURNS | DT_CROWD_OBSTACLE_AVOIDANCE |
                        DT_CROWD_SEPARATION | DT_CROWD_OPTIMIZE_VIS | DT_CROWD_OPTIMIZE_TOPO;
        d.obstacleAvoidanceType = 3;
        d.queryFilterType = 0;
        return d;
    }
    bool Resident(Vec3 position) const { return nav->HasTile(nav->TileAt(position)); }
    void Repath(Agent &a) {
        ++stats.repaths;
        a.path.clear();
        a.pathIndex = 0;
        a.pathGeneration = nav->GetGeneration();
        if (!a.hasTarget)
            return;
        auto path = nav->FindPath(a.position, a.target, filter, {2, 4, 2});
        if (path.status == PathStatus::Complete || path.status == PathStatus::Partial) {
            a.path = std::move(path.points);
            a.pathPartial = path.status == PathStatus::Partial;
            a.motion = AgentMotion::Moving;
        } else
            a.motion = AgentMotion::Blocked;
    }
    void Request(Agent &a) {
        if (a.slot < 0 || !a.hasTarget)
            return;
        a.requestGeneration = nav->GetGeneration();
        auto nearest = nav->FindNearest(a.target, {2, 4, 2}, filter);
        Vec3 goal = a.target;
        if (!nearest.found) {
            auto path = nav->FindPath(a.position, a.target, filter, {2, 4, 2});
            if (path.points.empty()) {
                a.motion = AgentMotion::Blocked;
                crowd->resetMoveTarget(a.slot);
                return;
            }
            goal = path.points.back();
        } else
            goal = nearest.position;
        const float e[] = {2, 4, 2}, p[] = {goal.x, goal.y, goal.z};
        dtPolyRef ref = 0;
        float snapped[3]{};
        crowd->getNavMeshQuery()->findNearestPoly(p, e, crowd->getFilter(0), &ref, snapped);
        if (!ref || !crowd->requestMoveTarget(a.slot, ref, snapped)) {
            a.motion = AgentMotion::Blocked;
            return;
        }
        a.motion = AgentMotion::Moving;
    }
    void ToNear(AgentId, Agent &a) {
        const float p[] = {a.position.x, a.position.y, a.position.z};
        auto params = Params(a.params);
        const int slot = crowd->addAgent(p, &params);
        if (slot < 0) {
            a.lod = AgentLod::Far;
            return;
        }
        a.slot = slot;
        a.lod = AgentLod::Near;
        ++stats.promotions;
        if (a.hasTarget && a.motion != AgentMotion::Arrived)
            Request(a);
    }
    void FromNear(Agent &a, AgentLod to) {
        if (a.slot >= 0) {
            const auto *ag = crowd->getAgent(a.slot);
            if (ag && ag->state != DT_CROWDAGENT_STATE_INVALID)
                a.position = {ag->npos[0], ag->npos[1], ag->npos[2]};
            crowd->removeAgent(a.slot);
            a.slot = -1;
        }
        a.velocity = {};
        ++stats.demotions;
        a.lod = to;
        if (to == AgentLod::Far && a.hasTarget && a.motion != AgentMotion::Arrived)
            Repath(a);
    }
};
Crowd::Crowd(NavMesh &navigation, std::size_t maxAgents, CrowdLodSettings lod, float maxAgentRadius)
    : m_Impl(std::make_unique<Impl>()) {
    if (maxAgents == 0 || maxAgents > 100000 || lod.maxNear == 0 || lod.maxNear > 4096 ||
        !std::isfinite(lod.nearRadius) || !std::isfinite(lod.farRadius) || lod.nearRadius < 0 ||
        lod.farRadius < lod.nearRadius || lod.farUpdateInterval < 1 ||
        lod.farUpdateInterval > 120 || !std::isfinite(maxAgentRadius) || maxAgentRadius <= 0 ||
        !std::isfinite(lod.arrivalDistance) || lod.arrivalDistance <= 0)
        throw std::invalid_argument("invalid crowd configuration");
    auto &p = *m_Impl;
    p.nav = &navigation;
    p.lod = lod;
    p.maxAgents = maxAgents;
    p.maxRadius = maxAgentRadius;
    p.crowd = dtAllocCrowd();
    if (!p.crowd)
        throw std::bad_alloc();
    if (!p.crowd->init(static_cast<int>(std::min(lod.maxNear, maxAgents)), maxAgentRadius,
                       p.Mesh()))
        throw std::runtime_error("DetourCrowd initialization failed");
    SetFilter({});
}
Crowd::~Crowd() = default;
void Crowd::SetFilter(const QueryFilter &filter) {
    auto &p = *m_Impl;
    auto *f = p.crowd->getEditableFilter(0);
    for (int i = 0; i < 64; ++i) {
        const float cost = filter.areaCost[static_cast<std::size_t>(i)];
        if (!std::isfinite(cost) || cost < .01f || cost > 1e6f)
            throw std::invalid_argument("invalid navigation area cost");
        f->setAreaCost(i, cost);
    }
    if (filter.excludedAreas & ~std::uint64_t(0xfffe))
        throw std::invalid_argument("only areas 1..15 can be excluded");
    f->setIncludeFlags(1);
    f->setExcludeFlags(static_cast<unsigned short>(filter.excludedAreas & 0xfffe));
    p.filter = filter;
}
AgentId Crowd::Add(Vec3 position, AgentParams params) {
    auto &p = *m_Impl;
    const float values[] = {params.radius, params.height, params.maxSpeed, params.maxAcceleration,
                            params.separationWeight};
    for (float v : values)
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("invalid agent");
    if (params.radius <= 0 || params.radius > p.maxRadius || params.height <= 0 ||
        params.maxSpeed > 50 || !IsFinite(position))
        throw std::invalid_argument("invalid agent");
    if (p.agents.size() >= p.maxAgents)
        return 0;
    auto nearest = p.nav->FindNearest(position, {2, 4, 2}, p.filter);
    if (!nearest.found)
        return 0;
    Impl::Agent a;
    a.params = params;
    a.position = nearest.position;
    a.target = nearest.position;
    a.lod = AgentLod::Far;
    const auto id = p.next++;
    p.agents.emplace(id, a);
    return id;
}
bool Crowd::Remove(AgentId id) {
    auto &p = *m_Impl;
    auto it = p.agents.find(id);
    if (it == p.agents.end())
        return false;
    if (it->second.slot >= 0)
        p.crowd->removeAgent(it->second.slot);
    p.agents.erase(it);
    return true;
}
bool Crowd::SetTarget(AgentId id, Vec3 target) {
    auto &p = *m_Impl;
    auto it = p.agents.find(id);
    if (it == p.agents.end() || !IsFinite(target))
        return false;
    auto &a = it->second;
    a.target = target;
    a.hasTarget = true;
    a.motion = AgentMotion::Moving;
    if (a.lod == AgentLod::Near)
        p.Request(a);
    else if (a.lod == AgentLod::Far)
        p.Repath(a);
    return true;
}
bool Crowd::Stop(AgentId id) {
    auto &p = *m_Impl;
    auto it = p.agents.find(id);
    if (it == p.agents.end())
        return false;
    auto &a = it->second;
    a.hasTarget = false;
    a.motion = AgentMotion::Idle;
    a.path.clear();
    a.velocity = {};
    if (a.slot >= 0)
        p.crowd->resetMoveTarget(a.slot);
    return true;
}
void Crowd::SetFocus(Vec3 focus) {
    if (!IsFinite(focus))
        throw std::invalid_argument("invalid crowd focus");
    m_Impl->focus = focus;
}
CrowdStatistics Crowd::Update(float delta) {
    if (!std::isfinite(delta) || delta < 0 || delta > 1)
        throw std::invalid_argument("invalid crowd delta");
    const auto start = std::chrono::steady_clock::now();
    auto &p = *m_Impl;
    ++p.tick;
    // 1. LOD selection: nearest agents first, deterministic tie-break by ID.
    std::vector<std::pair<float, AgentId>> candidates;
    std::map<AgentId, AgentLod> desired;
    for (auto &[id, a] : p.agents) {
        auto position = a.position;
        if (a.slot >= 0) {
            const auto *ag = p.crowd->getAgent(a.slot);
            position = {ag->npos[0], ag->npos[1], ag->npos[2]};
        }
        const float d = DistanceXZ(position, p.focus);
        if (d > p.lod.farRadius || !p.Resident(position))
            desired[id] = AgentLod::Frozen;
        else if (d < p.lod.nearRadius * (a.lod == AgentLod::Near ? 1.15f : 1.0f))
            candidates.push_back({d, id});
        else
            desired[id] = AgentLod::Far;
    }
    std::sort(candidates.begin(), candidates.end());
    for (std::size_t i = 0; i < candidates.size(); ++i)
        desired[candidates[i].second] = i < p.lod.maxNear ? AgentLod::Near : AgentLod::Far;
    // 2. Demotions before promotions so crowd slots are reused deterministically.
    for (auto &[id, a] : p.agents) {
        const auto to = desired[id];
        if (a.lod == AgentLod::Near && to != AgentLod::Near) {
            p.FromNear(a, to);
            if (to == AgentLod::Frozen)
                ++p.stats.freezes;
        } else if (a.lod != to && to != AgentLod::Near) {
            if (to == AgentLod::Frozen)
                ++p.stats.freezes;
            else if (a.hasTarget && a.motion != AgentMotion::Arrived)
                p.Repath(a);
            a.lod = to;
            a.velocity = {};
        }
    }
    for (auto &[id, a] : p.agents)
        if (a.lod != AgentLod::Near && desired[id] == AgentLod::Near)
            p.ToNear(id, a);
    // 3. Detailed simulation.
    bool anyNear = false;
    for (auto &[id, a] : p.agents) {
        (void)id;
        if (a.slot >= 0) {
            anyNear = true;
            if (a.hasTarget && a.motion == AgentMotion::Blocked &&
                a.requestGeneration != p.nav->GetGeneration())
                p.Request(a);
        }
    }
    if (anyNear && delta > 0)
        p.crowd->update(delta, nullptr);
    for (auto &[id, a] : p.agents) {
        (void)id;
        if (a.slot < 0)
            continue;
        const auto *ag = p.crowd->getAgent(a.slot);
        if (ag->state == DT_CROWDAGENT_STATE_INVALID) {
            p.FromNear(a, AgentLod::Frozen);
            ++p.stats.freezes;
            continue;
        }
        a.position = {ag->npos[0], ag->npos[1], ag->npos[2]};
        a.velocity = {ag->vel[0], ag->vel[1], ag->vel[2]};
        if (a.hasTarget && a.motion == AgentMotion::Moving) {
            const Vec3 goal{ag->targetPos[0], ag->targetPos[1], ag->targetPos[2]};
            if (DistanceXZ(a.position, a.target) < p.lod.arrivalDistance) {
                a.motion = AgentMotion::Arrived;
                ++p.stats.arrivals;
                p.crowd->resetMoveTarget(a.slot);
            } else if (ag->targetState == DT_CROWDAGENT_TARGET_FAILED ||
                       (DistanceXZ(a.position, goal) < p.lod.arrivalDistance &&
                        Length(a.velocity) < .05f)) {
                a.motion = AgentMotion::Blocked; // waits for tiles to change
                p.crowd->resetMoveTarget(a.slot);
            }
        }
    }
    // 4. Far agents: coarse path following, staggered over the update interval.
    const auto interval = static_cast<std::uint64_t>(p.lod.farUpdateInterval);
    for (auto &[id, a] : p.agents) {
        if (a.lod != AgentLod::Far)
            continue;
        a.pending += delta;
        if ((p.tick + id) % interval != 0)
            continue;
        if (a.hasTarget && (a.motion == AgentMotion::Moving || a.motion == AgentMotion::Blocked) &&
            a.pathGeneration != p.nav->GetGeneration())
            p.Repath(a);
        float budget = a.params.maxSpeed * a.pending;
        const float spent = a.pending;
        a.pending = 0;
        a.velocity = {};
        if (a.motion != AgentMotion::Moving)
            continue;
        const auto before = a.position;
        while (budget > 0 && a.pathIndex + 1 < a.path.size()) {
            const auto next = a.path[a.pathIndex + 1];
            const float d = Length(next - a.position);
            if (d <= budget) {
                a.position = next;
                budget -= d;
                ++a.pathIndex;
            } else {
                a.position = a.position + (next - a.position) * (budget / d);
                budget = 0;
            }
        }
        if (spent > 0)
            a.velocity = (a.position - before) / spent;
        if (a.pathIndex + 1 >= a.path.size()) {
            if (!a.pathPartial && DistanceXZ(a.position, a.target) < p.lod.arrivalDistance + .5f) {
                a.motion = AgentMotion::Arrived;
                ++p.stats.arrivals;
            } else
                a.motion = AgentMotion::Blocked;
        }
    }
    p.stats.nearAgents = p.stats.farAgents = p.stats.frozenAgents = 0;
    for (const auto &[id, a] : p.agents) {
        (void)id;
        if (a.lod == AgentLod::Near)
            ++p.stats.nearAgents;
        else if (a.lod == AgentLod::Far)
            ++p.stats.farAgents;
        else
            ++p.stats.frozenAgents;
    }
    p.stats.milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return p.stats;
}
AgentState Crowd::Get(AgentId id) const {
    const auto &p = *m_Impl;
    auto it = p.agents.find(id);
    if (it == p.agents.end())
        throw std::invalid_argument("stale crowd agent");
    const auto &a = it->second;
    AgentState s;
    s.position = a.position;
    s.velocity = a.velocity;
    s.target = a.target;
    s.lod = a.lod;
    s.motion = a.motion;
    s.hasTarget = a.hasTarget;
    return s;
}
std::vector<AgentId> Crowd::GetAgents() const {
    std::vector<AgentId> out;
    for (const auto &[id, a] : m_Impl->agents) {
        (void)a;
        out.push_back(id);
    }
    return out;
}
std::size_t Crowd::GetCount() const noexcept { return m_Impl->agents.size(); }
const CrowdStatistics &Crowd::GetStatistics() const noexcept { return m_Impl->stats; }
} // namespace Engine::Navigation
