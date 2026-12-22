#include "Engine/AI/Traffic.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <stdexcept>
namespace Engine::AI {
void TrafficNetwork::Validate() const {
    if (lanes.empty() || lanes.size() > 100000)
        throw std::invalid_argument("traffic network needs 1..100000 lanes");
    for (const auto &l : lanes) {
        if (l.points.size() < 2 || l.points.size() > 4096 || l.next.empty() || l.next.size() > 8 ||
            !std::isfinite(l.speedLimit) || l.speedLimit <= 0 || l.speedLimit > 100 ||
            l.intersection < -1 || l.intersection > 100000)
            throw std::invalid_argument("invalid traffic lane");
        float length = 0;
        for (std::size_t i = 0; i < l.points.size(); ++i) {
            if (!IsFinite(l.points[i]))
                throw std::invalid_argument("invalid traffic lane point");
            if (i)
                length += Length(l.points[i] - l.points[i - 1]);
        }
        if (length < .5f)
            throw std::invalid_argument("traffic lane too short");
        for (auto n : l.next) {
            if (n >= lanes.size())
                throw std::invalid_argument("traffic successor out of range");
            if (Length(lanes[n].points.front() - l.points.back()) > .5f)
                throw std::invalid_argument("traffic successor does not start at lane end");
            if (lanes[n].intersection >= 0 && l.intersection == lanes[n].intersection)
                throw std::invalid_argument("connector lanes cannot chain in one junction");
        }
        if (l.intersection >= 0 && (l.next.size() != 1 || lanes[l.next[0]].intersection >= 0))
            throw std::invalid_argument("a connector lane needs one non-connector exit");
    }
}
namespace {
float DistanceXZ(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }
} // namespace
struct TrafficSystem::Impl {
    TrafficNetwork network;
    TrafficLodSettings lod;
    std::vector<std::vector<float>> cumulative;
    std::vector<CarId> occupants;
    struct Car {
        TrafficCar car;
        float pending = 0, nextAcceleration = 0;
        bool reserved = false, update = false;
    };
    std::map<CarId, Car> cars;
    std::vector<std::vector<CarId>> laneCars;
    struct Obstacle {
        Vec3 position;
        float radius;
        bool junctions;
    };
    std::map<TrafficSystem::ObstacleId, Obstacle> obstacles;
    TrafficSystem::ObstacleId nextObstacleId = 1;
    Vec3 focus;
    std::uint32_t rng = 1;
    std::uint64_t next = 1, tick = 0;
    TrafficStatistics stats;
    std::uint32_t Random() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return rng;
    }
    float LaneLength(std::uint32_t lane) const { return cumulative[lane].back(); }
    std::uint32_t Choose(std::uint32_t lane) {
        const auto &n = network.lanes[lane].next;
        return n[Random() % n.size()];
    }
    Vec3 Sample(std::uint32_t lane, float d, Vec3 *forward) const {
        const auto &c = cumulative[lane];
        const auto &p = network.lanes[lane].points;
        d = std::clamp(d, 0.0f, c.back());
        auto it = std::upper_bound(c.begin(), c.end(), d);
        std::size_t i = it == c.end() ? c.size() - 1 : static_cast<std::size_t>(it - c.begin());
        i = std::clamp<std::size_t>(i, 1, c.size() - 1);
        const float span = c[i] - c[i - 1];
        const float t = span > 0 ? (d - c[i - 1]) / span : 0;
        if (forward)
            *forward = span > 0 ? (p[i] - p[i - 1]) / span : Vec3{0, 0, 1};
        return p[i - 1] + (p[i] - p[i - 1]) * t;
    }
    // Along-lane distance of a point near the lane, or -1 when off the lane.
    float Project(std::uint32_t lane, Vec3 point, float halfWidth) const {
        const auto &p = network.lanes[lane].points;
        const auto &c = cumulative[lane];
        float best = -1, bestLateral = 1e30f;
        for (std::size_t i = 1; i < p.size(); ++i) {
            const Vec3 a = p[i - 1], b = p[i];
            const float dx = b.x - a.x, dz = b.z - a.z, len2 = dx * dx + dz * dz;
            if (len2 <= 0)
                continue;
            const float t =
                std::clamp(((point.x - a.x) * dx + (point.z - a.z) * dz) / len2, 0.0f, 1.0f);
            const float lx = a.x + dx * t - point.x, lz = a.z + dz * t - point.z;
            const float lateral = std::sqrt(lx * lx + lz * lz);
            if (lateral < bestLateral) {
                bestLateral = lateral;
                best = c[i - 1] + (c[i] - c[i - 1]) * t;
            }
        }
        return bestLateral <= halfWidth ? best : -1;
    }
    bool ExitRoom(std::uint32_t connector, const Car &self) const {
        const auto exit = network.lanes[connector].next[0];
        const float need = self.car.params.length + self.car.params.minGap + 1;
        // The exit's queue must leave room after the connector itself.
        if (!laneCars[exit].empty()) {
            const auto &other = cars.at(laneCars[exit].front()).car;
            return other.distance - other.params.length > need;
        }
        return true;
    }
    struct Leader {
        float gap = 1e30f, speed = 0;
        bool stopLine = false;
    };
    Leader FindLeader(Car &self) {
        auto &car = self.car;
        Leader leader;
        const auto &list = laneCars[car.lane];
        const auto here = std::find(list.begin(), list.end(), car.id);
        if (here != list.end() && here + 1 != list.end()) {
            const auto &other = cars.at(*(here + 1)).car;
            leader.gap = other.distance - car.distance - other.params.length;
            leader.speed = other.speed;
        } else {
            const float remaining = LaneLength(car.lane) - car.distance;
            const auto &nextLane = network.lanes[car.nextLane];
            bool blocked = false;
            if (nextLane.intersection >= 0 && !self.reserved) {
                auto &occupant = occupants[static_cast<std::size_t>(nextLane.intersection)];
                const float approach = std::max(
                    25.0f, car.speed * car.speed / (2 * car.params.comfortableBraking) + 10);
                if (remaining < approach && occupant == 0 && ExitRoom(car.nextLane, self)) {
                    occupant = car.id;
                    self.reserved = true;
                } else
                    blocked = true;
            }
            if (blocked) {
                leader.gap = remaining - .5f;
                leader.speed = 0;
                leader.stopLine = true;
            } else {
                float base = remaining;
                auto lane = car.nextLane;
                for (int depth = 0; depth < 2 && leader.gap > 1e29f; ++depth) {
                    if (!laneCars[lane].empty()) {
                        const auto &other = cars.at(laneCars[lane].front()).car;
                        leader.gap = base + other.distance - other.params.length;
                        leader.speed = other.speed;
                    } else {
                        base += LaneLength(lane);
                        lane = network.lanes[lane].next[0];
                    }
                }
            }
        }
        const bool inJunction = network.lanes[car.lane].intersection >= 0;
        for (const auto &[obstacleId, obstacle] : obstacles) {
            const auto &[position, radius, junctions] = obstacle;
            (void)obstacleId;
            if (inJunction && !junctions)
                continue;
            const float halfWidth = radius + 1.2f;
            float along = Project(car.lane, position, halfWidth);
            float offset = 0;
            if (along < 0 || along < car.distance) {
                along = Project(car.nextLane, position, halfWidth);
                offset = LaneLength(car.lane);
            }
            if (along >= 0 && along + offset > car.distance) {
                const float gap = along + offset - car.distance - radius - car.params.length / 2;
                if (gap < leader.gap) {
                    leader.gap = gap;
                    leader.speed = 0;
                }
            }
        }
        return leader;
    }
};
TrafficSystem::TrafficSystem(TrafficNetwork network, TrafficLodSettings lod, std::uint32_t seed)
    : m_Impl(std::make_unique<Impl>()) {
    network.Validate();
    if (!std::isfinite(lod.nearRadius) || !std::isfinite(lod.midRadius) || lod.nearRadius < 0 ||
        lod.midRadius < lod.nearRadius || lod.farUpdateInterval < 1 || lod.farUpdateInterval > 60)
        throw std::invalid_argument("invalid traffic LOD settings");
    auto &p = *m_Impl;
    p.network = std::move(network);
    p.lod = lod;
    p.rng = seed ? seed : 1;
    std::int32_t junctions = 0;
    for (const auto &l : p.network.lanes) {
        std::vector<float> c{0};
        for (std::size_t i = 1; i < l.points.size(); ++i)
            c.push_back(c.back() + Length(l.points[i] - l.points[i - 1]));
        p.cumulative.push_back(std::move(c));
        junctions = std::max(junctions, l.intersection + 1);
    }
    p.occupants.assign(static_cast<std::size_t>(junctions), 0);
    p.laneCars.resize(p.network.lanes.size());
}
TrafficSystem::~TrafficSystem() = default;
CarId TrafficSystem::Spawn(std::uint32_t lane, float distance, DriverParams d) {
    auto &p = *m_Impl;
    const float values[] = {distance, d.length,      d.maxAcceleration, d.comfortableBraking,
                            d.minGap, d.timeHeadway, d.speedFactor};
    for (float v : values)
        if (!std::isfinite(v) || v < 0)
            throw std::invalid_argument("invalid traffic spawn");
    if (lane >= p.network.lanes.size() || d.length < 1 || d.maxAcceleration <= 0 ||
        d.comfortableBraking <= 0 || d.speedFactor <= 0 || d.speedFactor > 2 ||
        distance > p.LaneLength(lane))
        throw std::invalid_argument("invalid traffic spawn");
    if (p.network.lanes[lane].intersection >= 0)
        return 0;
    for (const auto &[id, c] : p.cars) {
        (void)id;
        if (c.car.lane == lane && std::abs(c.car.distance - distance) <
                                      std::max(c.car.params.length, d.length) + d.minGap)
            return 0;
    }
    Impl::Car c;
    c.car.id = p.next++;
    c.car.lane = lane;
    c.car.distance = distance;
    c.car.params = d;
    c.car.nextLane = p.Choose(lane);
    c.car.position = p.Sample(lane, distance, &c.car.forward);
    p.cars.emplace(c.car.id, c);
    auto &list = p.laneCars[lane];
    list.push_back(c.car.id);
    std::sort(list.begin(), list.end(), [&](CarId a, CarId b) {
        return p.cars.at(a).car.distance < p.cars.at(b).car.distance;
    });
    return c.car.id;
}
bool TrafficSystem::Despawn(CarId id) {
    auto &p = *m_Impl;
    auto it = p.cars.find(id);
    if (it == p.cars.end())
        return false;
    for (auto &o : p.occupants)
        if (o == id)
            o = 0;
    auto &list = p.laneCars[it->second.car.lane];
    list.erase(std::remove(list.begin(), list.end(), id), list.end());
    p.cars.erase(it);
    return true;
}
void TrafficSystem::SetFocus(Vec3 focus) {
    if (!IsFinite(focus))
        throw std::invalid_argument("invalid traffic focus");
    m_Impl->focus = focus;
}
TrafficSystem::ObstacleId TrafficSystem::AddObstacle(Vec3 position, float radius,
                                                     bool stopsCarsInJunctions) {
    if (!IsFinite(position) || !std::isfinite(radius) || radius <= 0 || radius > 50 ||
        m_Impl->obstacles.size() >= 64)
        throw std::invalid_argument("invalid traffic obstacle");
    TrafficSystem::ObstacleId id = m_Impl->nextObstacleId++;
    if (id == 0)
        id = m_Impl->nextObstacleId++; // ids are one-based so zero remains invalid
    m_Impl->obstacles.emplace(id,
                              Impl::Obstacle{position, radius, stopsCarsInJunctions});
    return id;
}
void TrafficSystem::UpdateObstacle(TrafficSystem::ObstacleId id, Vec3 position, float radius,
                                   bool stopsCarsInJunctions) {
    auto it = m_Impl->obstacles.find(id);
    if (!IsFinite(position) || !std::isfinite(radius) || radius <= 0 || radius > 50 ||
        it == m_Impl->obstacles.end())
        throw std::invalid_argument("invalid traffic obstacle");
    it->second = Impl::Obstacle{position, radius, stopsCarsInJunctions};
}
bool TrafficSystem::RemoveObstacle(TrafficSystem::ObstacleId id) {
    return m_Impl->obstacles.erase(id) != 0;
}
void TrafficSystem::ClearObstacles() noexcept { m_Impl->obstacles.clear(); }
std::size_t TrafficSystem::GetObstacleCount() const noexcept { return m_Impl->obstacles.size(); }
TrafficStatistics TrafficSystem::Update(float delta) {
    if (!std::isfinite(delta) || delta < 0 || delta > 1)
        throw std::invalid_argument("invalid traffic delta");
    const auto start = std::chrono::steady_clock::now();
    auto &p = *m_Impl;
    ++p.tick;
    p.stats.nearCars = p.stats.midCars = p.stats.farCars = 0;
    p.stats.minimumGap = 1e30f;
    for (auto &list : p.laneCars)
        std::sort(list.begin(), list.end(), [&](CarId a, CarId b) {
            return p.cars.at(a).car.distance < p.cars.at(b).car.distance;
        });
    const auto interval = static_cast<std::uint64_t>(p.lod.farUpdateInterval);
    // Phase 1: LOD and accelerations from a consistent snapshot (ID order).
    for (auto &[id, c] : p.cars) {
        auto &car = c.car;
        const float d = DistanceXZ(car.position, p.focus);
        car.lod = d < p.lod.nearRadius ? TrafficLod::Near
                                       : (d < p.lod.midRadius ? TrafficLod::Mid : TrafficLod::Far);
        (car.lod == TrafficLod::Near
             ? p.stats.nearCars
             : (car.lod == TrafficLod::Mid ? p.stats.midCars : p.stats.farCars))++;
        c.pending += delta;
        c.update = car.lod != TrafficLod::Far || (p.tick + id) % interval == 0;
        if (!c.update)
            continue;
        const auto leader = p.FindLeader(c);
        car.waiting = leader.stopLine;
        if (leader.stopLine)
            ++p.stats.waitingTicks;
        const auto &lane = p.network.lanes[car.lane];
        const float remaining = p.LaneLength(car.lane) - car.distance;
        const float nextLimit = p.network.lanes[car.nextLane].speedLimit;
        const float b = car.params.comfortableBraking, a = car.params.maxAcceleration;
        const float v0 =
            std::max(.1f, std::min(lane.speedLimit, std::sqrt(nextLimit * nextLimit +
                                                              2 * b * std::max(remaining, 0.0f))) *
                              car.params.speedFactor);
        const float v = car.speed;
        const float gap = std::max(leader.gap, .01f);
        const float desired =
            car.params.minGap + std::max(0.0f, v * car.params.timeHeadway +
                                                   v * (v - leader.speed) / (2 * std::sqrt(a * b)));
        const float ratio = v / v0;
        float acc = a * (1 - ratio * ratio * ratio * ratio) -
                    a * (desired / gap) * (desired / gap) * (leader.gap < 1e29f ? 1.0f : 0.0f);
        c.nextAcceleration = std::clamp(acc, -9.0f, a);
    }
    // Phase 2: integrate, never past the leader, and move across lanes.
    for (auto &[id, c] : p.cars) {
        (void)id;
        if (!c.update)
            continue;
        auto &car = c.car;
        const float dt = c.pending;
        c.pending = 0;
        const auto leader = p.FindLeader(c);
        car.acceleration = c.nextAcceleration;
        float speed = std::max(0.0f, car.speed + car.acceleration * dt);
        float step = (car.speed + speed) * .5f * dt;
        const float limit = std::max(0.0f, leader.gap - .25f);
        if (step > limit) {
            step = limit;
            speed = dt > 0 ? std::min(speed, step / dt) : 0;
        }
        car.speed = speed;
        car.distance += step;
        car.travelled += step;
        while (car.distance >= p.LaneLength(car.lane)) {
            car.distance -= p.LaneLength(car.lane);
            const auto &old = p.network.lanes[car.lane];
            if (old.intersection >= 0) {
                auto &o = p.occupants[static_cast<std::size_t>(old.intersection)];
                if (o == car.id)
                    o = 0;
                c.reserved = false;
            }
            auto &from = p.laneCars[car.lane];
            from.erase(std::remove(from.begin(), from.end(), car.id), from.end());
            car.lane = car.nextLane;
            if (p.network.lanes[car.lane].intersection >= 0)
                ++p.stats.intersectionEntries;
            car.nextLane = p.Choose(car.lane);
            auto &to = p.laneCars[car.lane];
            to.insert(to.begin(), car.id);
            ++p.stats.laneTransitions;
        }
        car.position = p.Sample(car.lane, car.distance, &car.forward);
    }
    // Gap audit (bumper to bumper, including across lane boundaries).
    for (auto &list : p.laneCars)
        std::sort(list.begin(), list.end(), [&](CarId a, CarId b) {
            return p.cars.at(a).car.distance < p.cars.at(b).car.distance;
        });
    for (std::size_t lane = 0; lane < p.laneCars.size(); ++lane) {
        const auto &list = p.laneCars[lane];
        for (std::size_t i = 0; i + 1 < list.size(); ++i) {
            const auto &a = p.cars.at(list[i]).car, &b = p.cars.at(list[i + 1]).car;
            p.stats.minimumGap =
                std::min(p.stats.minimumGap, b.distance - a.distance - b.params.length);
        }
        if (!list.empty()) {
            const auto &last = p.cars.at(list.back()).car;
            const auto &nextList = p.laneCars[last.nextLane];
            if (!nextList.empty()) {
                const auto &b = p.cars.at(nextList.front()).car;
                p.stats.minimumGap =
                    std::min(p.stats.minimumGap, p.LaneLength(static_cast<std::uint32_t>(lane)) -
                                                     last.distance + b.distance - b.params.length);
            }
        }
    }
    p.stats.milliseconds =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return p.stats;
}
const TrafficCar &TrafficSystem::Get(CarId id) const {
    auto it = m_Impl->cars.find(id);
    if (it == m_Impl->cars.end())
        throw std::invalid_argument("stale traffic car");
    return it->second.car;
}
std::vector<CarId> TrafficSystem::GetCars() const {
    std::vector<CarId> out;
    for (const auto &[id, c] : m_Impl->cars) {
        (void)c;
        out.push_back(id);
    }
    return out;
}
std::size_t TrafficSystem::GetCount() const noexcept { return m_Impl->cars.size(); }
const TrafficNetwork &TrafficSystem::GetNetwork() const noexcept { return m_Impl->network; }
float TrafficSystem::GetLaneLength(std::uint32_t lane) const {
    if (lane >= m_Impl->network.lanes.size())
        throw std::invalid_argument("invalid traffic lane");
    return m_Impl->LaneLength(lane);
}
Vec3 TrafficSystem::Sample(std::uint32_t lane, float distance, Vec3 *forward) const {
    if (lane >= m_Impl->network.lanes.size() || !std::isfinite(distance))
        throw std::invalid_argument("invalid traffic sample");
    return m_Impl->Sample(lane, distance, forward);
}
std::vector<CarId> TrafficSystem::GetIntersectionOccupants() const { return m_Impl->occupants; }
} // namespace Engine::AI
