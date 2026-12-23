// P23 behaviour trees and traffic: composite/decorator semantics, pre-emption and
// halting, validation, shared-definition determinism; IDM traffic safety on a
// junction grid (no overlaps, exclusive junctions, no deadlock), determinism,
// LOD, obstacles and an N-car baseline (`--baseline` for the full table).
#include "Engine/AI/BehaviorTree.hpp"
#include "Engine/AI/Traffic.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <map>
using namespace Engine;
using namespace Engine::AI;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
void Composites() {
    BehaviorTree t;
    int aTicks = 0, aEnter = 0, bTicks = 0;
    const auto a = t.Action([&](ActionContext &c) {
        ++aTicks;
        aEnter += c.entering ? 1 : 0;
        return aTicks % 3 == 0 ? Status::Success : Status::Running;
    });
    const auto b = t.Action([&](ActionContext &) {
        ++bTicks;
        return Status::Success;
    });
    t.SetRoot(t.Sequence({a, b}, "seq"));
    BehaviorInstance i(t);
    Blackboard bb;
    CHECK(i.Tick(bb, .1f) == Status::Running && i.Tick(bb, .1f) == Status::Running);
    CHECK(bTicks == 0 && aEnter == 1);
    CHECK(i.Tick(bb, .1f) == Status::Success && bTicks == 1 && aTicks == 3);
    CHECK(i.Tick(bb, .1f) == Status::Running && aEnter == 2); // restarts from the first child
    // Selector: first success wins and later children are not ticked.
    BehaviorTree s;
    int third = 0;
    const auto no = s.Condition([](const Blackboard &bb2, void *) { return bb2.Get<bool>("x"); });
    const auto yes = s.Condition([](const Blackboard &, void *) { return true; });
    const auto never = s.Action([&](ActionContext &) {
        ++third;
        return Status::Success;
    });
    s.SetRoot(s.Selector({no, yes, never}));
    BehaviorInstance si(s);
    CHECK(si.Tick(bb, .1f) == Status::Success && third == 0 &&
          si.GetLastStatus(no) == Status::Failure);
    CHECK(si.WasTicked(yes) && !si.WasTicked(never));
}
void Preemption() {
    BehaviorTree t;
    int wanderHalts = 0, flee = 0, wander = 0;
    const auto threat =
        t.Condition([](const Blackboard &bb, void *) { return bb.Get<bool>("threat"); }, "threat?");
    const auto run = t.Action(
        [&](ActionContext &) {
            ++flee;
            return Status::Running;
        },
        {}, "flee");
    const auto roam = t.Action(
        [&](ActionContext &c) {
            ++wander;
            CHECK(c.elapsed >= 0);
            return Status::Running;
        },
        [&](ActionContext &) { ++wanderHalts; }, "wander");
    // Guarded branches use ReactiveSequence so the guard is re-checked each tick.
    t.SetRoot(t.ReactiveSelector({t.ReactiveSequence({threat, run}, "escape"), roam}, "root"));
    BehaviorInstance i(t);
    Blackboard bb;
    for (int k = 0; k < 3; ++k)
        CHECK(i.Tick(bb, .1f) == Status::Running);
    CHECK(wander == 3 && flee == 0 && wanderHalts == 0);
    CHECK((i.RunningPath() == std::vector<std::string>{"root", "wander"}));
    bb.Set("threat", true);
    CHECK(i.Tick(bb, .1f) == Status::Running);
    CHECK(flee == 1 && wanderHalts == 1 && wander == 3);
    CHECK((i.RunningPath() == std::vector<std::string>{"root", "escape", "flee"}));
    bb.Set("threat", false);
    CHECK(i.Tick(bb, .1f) == Status::Running && wander == 4);
    i.Reset(bb);
    CHECK(wanderHalts == 2 && i.RunningPath().empty());
}
void Decorators() {
    Blackboard bb;
    {
        BehaviorTree t;
        int n = 0;
        const auto ok = t.Action([&](ActionContext &) {
            ++n;
            return Status::Success;
        });
        t.SetRoot(t.Repeat(ok, 3));
        BehaviorInstance i(t);
        CHECK(i.Tick(bb, .1f) == Status::Running && i.Tick(bb, .1f) == Status::Running);
        CHECK(i.Tick(bb, .1f) == Status::Success && n == 3);
    }
    {
        BehaviorTree t;
        int n = 0;
        const auto fail = t.Action([&](ActionContext &) {
            ++n;
            return Status::Failure;
        });
        t.SetRoot(t.Retry(fail, 2));
        BehaviorInstance i(t);
        CHECK(i.Tick(bb, .1f) == Status::Running && i.Tick(bb, .1f) == Status::Failure && n == 2);
    }
    {
        BehaviorTree t;
        int n = 0;
        const auto ok = t.Action([&](ActionContext &) {
            ++n;
            return Status::Success;
        });
        t.SetRoot(t.Cooldown(ok, 1));
        BehaviorInstance i(t);
        CHECK(i.Tick(bb, .25f) == Status::Success);
        int blocked = 0;
        for (int k = 0; k < 3; ++k)
            blocked += i.Tick(bb, .25f) == Status::Failure ? 1 : 0;
        CHECK(blocked == 3 && n == 1);
        CHECK(i.Tick(bb, .25f) == Status::Success && n == 2);
    }
    {
        BehaviorTree t;
        int halted = 0;
        const auto forever = t.Action([](ActionContext &) { return Status::Running; },
                                      [&](ActionContext &) { ++halted; });
        t.SetRoot(t.Timeout(forever, .5f));
        BehaviorInstance i(t);
        int ticks = 0;
        Status r = Status::Running;
        while (r == Status::Running && ticks < 100) {
            r = i.Tick(bb, .1f);
            ++ticks;
        }
        CHECK(r == Status::Failure && ticks == 7 && halted == 1);
    }
    {
        BehaviorTree t;
        const auto yes = t.Condition([](const Blackboard &, void *) { return true; });
        const auto no = t.Condition([](const Blackboard &, void *) { return false; });
        const auto run = t.Action([](ActionContext &) { return Status::Running; });
        t.SetRoot(t.Parallel({t.Inverter(no), t.Succeeder(t.Inverter(yes)), run}, 2));
        BehaviorInstance i(t);
        CHECK(i.Tick(bb, .1f) == Status::Success);
    }
    {
        BehaviorTree t;
        const auto run = t.Action([](ActionContext &) { return Status::Running; });
        const auto fail = t.Condition([](const Blackboard &, void *) { return false; });
        const auto fail2 = t.Condition([](const Blackboard &, void *) { return false; });
        t.SetRoot(t.Parallel({run, fail, fail2}, 2));
        BehaviorInstance i(t);
        CHECK(i.Tick(bb, .1f) == Status::Failure);
    }
    {
        BehaviorTree t;
        t.SetRoot(t.Wait(1, "pause"));
        BehaviorInstance i(t);
        bb.Set("pause", .3f);
        int ticks = 1;
        while (i.Tick(bb, .1f) == Status::Running)
            ++ticks;
        CHECK(ticks == 4);
    }
}
void Validation() {
    BehaviorTree t;
    const auto c = t.Condition([](const Blackboard &, void *) { return true; });
    t.SetRoot(t.Sequence({c, c})); // shared child
    bool threw = false;
    try {
        BehaviorInstance i(t);
    } catch (const std::logic_error &) {
        threw = true;
    }
    CHECK(threw);
    BehaviorTree u;
    const auto a = u.Condition([](const Blackboard &, void *) { return true; });
    u.Condition([](const Blackboard &, void *) { return false; }, "orphan");
    u.SetRoot(a);
    threw = false;
    try {
        u.Validate();
    } catch (const std::logic_error &) {
        threw = true;
    }
    CHECK(threw);
    const auto rejects = [](auto f) {
        try {
            f();
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    BehaviorTree v;
    CHECK(rejects([&] { v.Sequence({}); }));
    CHECK(rejects([&] { v.Inverter(99); }));
    CHECK(rejects([&] { v.Action({}); }));
    CHECK(rejects([&] { v.Wait(-1); }));
    Blackboard bb;
    CHECK(rejects([&] { bb.Set("x", std::nanf("")); }));
    CHECK(rejects([&] { bb.Set("", true); }));
    bb.Set("v", Vec3{1, 2, 3});
    CHECK(bb.Get<Vec3>("v").y == 2 && bb.Get<float>("v", 7) == 7 && bb.Has("v"));
}
std::uint64_t SharedTree(std::size_t agents, int ticks) {
    BehaviorTree t;
    const auto low = t.Condition(
        [](const Blackboard &bb, void *) { return bb.Get<float>("energy") < 2; }, "tired?");
    const auto rest = t.Action(
        [](ActionContext &c) {
            c.blackboard.Set("energy", c.blackboard.Get<float>("energy") + c.delta * 3);
            return c.blackboard.Get<float>("energy") > 8 ? Status::Success : Status::Running;
        },
        {}, "rest");
    const auto walk = t.Action(
        [](ActionContext &c) {
            c.blackboard.Set("energy", c.blackboard.Get<float>("energy") - c.delta);
            c.blackboard.Set("distance", c.blackboard.Get<float>("distance") + c.delta * 1.4f);
            return Status::Running;
        },
        {}, "walk");
    t.SetRoot(t.ReactiveSelector({t.Sequence({low, rest}), walk}));
    std::vector<BehaviorInstance> instances(agents, BehaviorInstance(t));
    std::vector<Blackboard> boards(agents);
    for (std::size_t i = 0; i < agents; ++i)
        boards[i].Set("energy", float(i % 10));
    for (int k = 0; k < ticks; ++k)
        for (std::size_t i = 0; i < agents; ++i)
            instances[i].Tick(boards[i], 1.0f / 30);
    std::uint64_t h = 1469598103934665603ull;
    for (auto &b : boards) {
        const float d = b.Get<float>("distance");
        std::uint32_t bits;
        std::memcpy(&bits, &d, 4);
        h = (h ^ bits) * 1099511628211ull;
    }
    return h;
}
// Grid of junctions with two-way roads (drive on the right) and turn connectors.
TrafficNetwork Grid(int n, float spacing) {
    TrafficNetwork net;
    const float half = 8;
    std::map<std::pair<int, int>, std::uint32_t> roads; // (from, to) -> lane
    auto centre = [&](int i) { return Vec3{float(i % n) * spacing, 0, float(i / n) * spacing}; };
    auto neighbours = [&](int i) {
        std::vector<int> out;
        const int x = i % n, z = i / n;
        if (x > 0)
            out.push_back(i - 1);
        if (x + 1 < n)
            out.push_back(i + 1);
        if (z > 0)
            out.push_back(i - n);
        if (z + 1 < n)
            out.push_back(i + n);
        return out;
    };
    for (int i = 0; i < n * n; ++i)
        for (int j : neighbours(i)) {
            const auto a = centre(i), b = centre(j);
            const auto d = Normalize(b - a);
            const Vec3 right{-d.z, 0, d.x};
            TrafficLane lane;
            lane.points = decltype(lane.points){a + d * half + right * 2, b - d * half + right * 2};
            lane.speedLimit = 13.9f;
            roads[{i, j}] = static_cast<std::uint32_t>(net.lanes.size());
            net.lanes.push_back(lane);
        }
    for (int i = 0; i < n * n; ++i)
        for (int from : neighbours(i))
            for (int to : neighbours(i)) {
                if (from == to)
                    continue;
                const auto in = roads[{from, i}], out = roads[{i, to}];
                TrafficLane c;
                const auto p0 = net.lanes[in].points.back(), p1 = net.lanes[out].points.front();
                const auto mid = (p0 + p1) * .5f;
                const auto pull = (centre(i) - mid) * .35f;
                c.points = decltype(c.points){p0, mid + pull, p1};
                const auto din = Normalize(p0 - net.lanes[in].points.front()),
                           dout = Normalize(net.lanes[out].points.back() - p1);
                c.speedLimit = Dot(din, dout) > .9f ? 10.0f : 6.0f;
                c.next = decltype(c.next){out};
                c.intersection = i;
                net.lanes[in].next.push_back(static_cast<std::uint32_t>(net.lanes.size()));
                net.lanes.push_back(c);
            }
    return net;
}
struct TrafficRun {
    std::uint64_t hash = 0;
    double meanTravel = 0, minTravel = 1e30;
    float minimumGap = 1e30f;
    std::uint64_t entries = 0;
    double meanMs = 0, p99Ms = 0;
};
TrafficRun Drive(std::size_t cars, int grid, int ticks, Vec3 focus, std::uint32_t seed,
                 bool audit) {
    auto net = Grid(grid, 80);
    TrafficSystem traffic(net, {70, 220, 4}, seed);
    traffic.SetFocus(focus);
    std::uint32_t r = seed;
    std::size_t spawned = 0, attempts = 0;
    std::vector<std::uint32_t> roadLanes;
    for (std::uint32_t i = 0; i < net.lanes.size(); ++i)
        if (net.lanes[i].intersection < 0)
            roadLanes.push_back(i);
    while (spawned < cars && attempts++ < cars * 50) {
        r = r * 1664525u + 1013904223u;
        const auto lane = roadLanes[(r >> 8) % roadLanes.size()];
        DriverParams d;
        d.speedFactor = .85f + float((r >> 4) % 30) / 100;
        const float at = float((r >> 12) % 1000) / 1000 * (traffic.GetLaneLength(lane) - 1);
        if (traffic.Spawn(lane, at, d))
            ++spawned;
    }
    CHECK(spawned == cars);
    TrafficRun run;
    std::vector<double> times;
    for (int k = 0; k < ticks; ++k) {
        const auto s = traffic.Update(1.0f / 60);
        times.push_back(s.milliseconds);
        run.minimumGap = std::min(run.minimumGap, s.minimumGap);
        run.entries = s.intersectionEntries;
        if (!audit)
            continue;
        std::map<std::int32_t, int> inJunction;
        for (auto id : traffic.GetCars()) {
            const auto &c = traffic.Get(id);
            if (net.lanes[c.lane].intersection >= 0)
                ++inJunction[net.lanes[c.lane].intersection];
            // Cars brake towards slower connectors; they never exceed the road limit.
            if (!(c.speed <= 13.9f * c.params.speedFactor * 1.001f + .01f) ||
                !IsFinite(c.position)) {
                CHECK(false);
                return run;
            }
        }
        for (const auto &[junction, count] : inJunction) {
            (void)junction;
            if (count > 1) {
                CHECK(count <= 1);
                return run;
            }
        }
    }
    std::uint64_t h = 1469598103934665603ull;
    for (auto id : traffic.GetCars()) {
        const auto &c = traffic.Get(id);
        run.meanTravel += c.travelled;
        run.minTravel = std::min(run.minTravel, c.travelled);
        for (float v : {c.position.x, c.position.z, c.speed}) {
            std::uint32_t bits;
            std::memcpy(&bits, &v, 4);
            h = (h ^ bits) * 1099511628211ull;
        }
    }
    run.meanTravel /= double(std::max<std::size_t>(1, traffic.GetCount()));
    run.hash = h;
    for (double t : times)
        run.meanMs += t;
    run.meanMs /= double(times.size());
    std::sort(times.begin(), times.end());
    run.p99Ms = times[times.size() * 99 / 100];
    return run;
}
void TrafficSafety() {
    const auto near = Drive(30, 3, 60 * 600, {80, 0, 80}, 7, true);
    std::cout << "traffic 30 cars 10 min: min gap=" << near.minimumGap
              << " m mean travel=" << near.meanTravel << " m min travel=" << near.minTravel
              << " m junction entries=" << near.entries << '\n';
    CHECK(near.minimumGap > .2f);
    CHECK(near.minTravel > 800 && near.entries > 300);
    const auto again = Drive(30, 3, 60 * 600, {80, 0, 80}, 7, false);
    CHECK(again.hash == near.hash);
    const auto far = Drive(30, 3, 60 * 600, {5000, 0, 5000}, 7, false);
    std::cout << "traffic LOD far: min gap=" << far.minimumGap << " mean travel=" << far.meanTravel
              << '\n';
    CHECK(far.minimumGap > .2f && far.minTravel > 800);
    CHECK(std::abs(far.meanTravel - near.meanTravel) / near.meanTravel < .15);
}
void TrafficObstacles() {
    auto net = Grid(2, 80);
    TrafficSystem traffic(net, {}, 3);
    const auto lane = 0u;
    const auto id = traffic.Spawn(lane, 2);
    CHECK(id != 0 && traffic.Spawn(lane, 4) == 0);
    std::uint32_t connector = 0;
    while (net.lanes[connector].intersection < 0)
        ++connector;
    CHECK(traffic.Spawn(connector, 1) == 0);
    const auto block = traffic.Sample(lane, 40);
    const auto obstacle = traffic.AddObstacle(block, 1);
    CHECK(obstacle != 0 && traffic.GetObstacleCount() == 1);
    for (int k = 0; k < 60 * 20; ++k)
        traffic.Update(1.0f / 60);
    CHECK(traffic.GetObstacleCount() == 1);
    const auto &held = traffic.Get(id);
    std::cout << "traffic obstacle stop distance=" << held.distance << " speed=" << held.speed
              << '\n';
    CHECK(held.lane == lane && held.distance < 40 - 1 - held.params.length / 2 + .01f &&
          held.distance > 30 && held.speed < .05f);
    CHECK(traffic.RemoveObstacle(obstacle) && !traffic.RemoveObstacle(obstacle));
    CHECK(traffic.GetObstacleCount() == 0);
    for (int k = 0; k < 60 * 10; ++k)
        traffic.Update(1.0f / 60);
    CHECK(traffic.Get(id).travelled > 60);
    // A car already inside a junction ignores obstacles flagged as not stopping
    // junction traffic (so it cannot deadlock with a player waiting behind it),
    // but still stops for ordinary obstacles.
    for (bool stops : {true, false}) {
        TrafficSystem cross(net, {}, 5);
        const auto car = cross.Spawn(lane, cross.GetLaneLength(lane) - 3);
        while (net.lanes[cross.Get(car).lane].intersection < 0)
            cross.Update(1.0f / 60);
        const auto inside = cross.Get(car).lane;
        const auto blocker = cross.Sample(inside, cross.GetLaneLength(inside) * .8f);
        const auto junctionObstacle = cross.AddObstacle(blocker, 1, stops);
        CHECK(cross.GetObstacleCount() == 1);
        for (int k = 0; k < 60 * 6; ++k)
            cross.Update(1.0f / 60);
        CHECK(cross.GetObstacleCount() == 1);
        CHECK(cross.RemoveObstacle(junctionObstacle));
        const bool crossed = net.lanes[cross.Get(car).lane].intersection < 0;
        CHECK(crossed == !stops);
    }
    CHECK(traffic.Despawn(id) && !traffic.Despawn(id) && traffic.GetCount() == 0);
    // UpdateObstacle keeps the same lifetime and changes the blocking point.
    {
        TrafficSystem movable(net, {}, 9);
        const auto movingCar = movable.Spawn(lane, 2);
        const auto early = movable.Sample(lane, 12);
        const auto late = movable.Sample(lane, 24);
        const auto movingObstacle = movable.AddObstacle(early, 1);
        movable.UpdateObstacle(movingObstacle, late, 1);
        for (int k = 0; k < 60 * 10; ++k)
            movable.Update(1.0f / 60);
        const auto stoppedLate = movable.Get(movingCar);
        CHECK(stoppedLate.distance < 24 && stoppedLate.distance > 18 && stoppedLate.speed < .05f);
        movable.ClearObstacles();
        CHECK(movable.GetObstacleCount() == 0);
    }
    TrafficNetwork bad;
    bad.lanes.push_back({{{0, 0, 0}, {10, 0, 0}}, 10, {5}, -1});
    bool threw = false;
    try {
        TrafficSystem s(bad);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
void Baseline(bool full) {
    std::cout << "N-car baseline (6x6 junctions, 80 m blocks, 60 Hz)\n";
    const std::vector<std::size_t> counts =
        full ? std::vector<std::size_t>{100, 250, 500} : std::vector<std::size_t>{100};
    for (auto n : counts) {
        const auto r = Drive(n, 6, full ? 60 * 60 : 600, {200, 0, 200}, 11, false);
        std::cout << std::fixed << std::setprecision(4) << "cars=" << n << " mean_ms=" << r.meanMs
                  << " p99_ms=" << r.p99Ms << " min_gap=" << r.minimumGap << '\n'
                  << std::defaultfloat;
        CHECK(r.minimumGap > .2f);
    }
    const auto h1 = SharedTree(1000, full ? 600 : 60), h2 = SharedTree(1000, full ? 600 : 60);
    CHECK(h1 == h2);
}
} // namespace
int main(int argc, char **argv) {
    const bool full = argc == 2 && std::strcmp(argv[1], "--baseline") == 0;
    try {
        if (!full) {
            Composites();
            Preemption();
            Decorators();
            Validation();
            TrafficSafety();
            TrafficObstacles();
        }
        Baseline(full);
    } catch (const std::exception &e) {
        std::cerr << "AI exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "AI failures=" << failures << '\n';
    return failures ? 1 : 0;
}
