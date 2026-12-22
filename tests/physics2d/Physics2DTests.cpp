#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace Engine;
using namespace Engine::Physics2D;
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
            ++failures;                                                                            \
        }                                                                                          \
    } while (false)
bool Near(float a, float b) { return std::abs(a - b) < 0.001f; }
void CollisionTests() {
    World w;
    const auto wall = w.Add({{100, -100, 0.01f, 300}});
    const auto b = w.Add({{0, 0, 1, 1}});
    CHECK(w.RayCast({0, 0}, {1000, 0}).body == b); // origin on boundary, moving into box
    auto cast = w.BoxCast({0, 10, 1, 1}, {10000, 0});
    CHECK(cast.body == wall);
    auto move = w.Move(b, {10000, 0});
    CHECK(move.contacts.size() == 1);
    CHECK(Near(w.Get(b)->bounds.Right(), 100));
    w.Move(b, {0, 10});
    CHECK(Near(w.Get(b)->bounds.y, 10));
    CHECK(w.Overlap({90, 0, 20, 20}).size() == 2);
    CHECK(w.Overlap({90, 0, 20, 20}, {2, 2}).empty());
    CHECK(w.Remove(b));
    CHECK(!w.Get(b));
    CHECK(!w.Remove(b));
    CHECK(w.Add({{0, 0, 1, 1}}) != b);
    bool threw = false;
    try {
        w.Move(wall, {10001, 0});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    World seam;
    Render2D::Tilemap map;
    map.width = 10;
    map.height = 1;
    map.tileWidth = 16;
    map.tileHeight = 16;
    map.tilesetColumns = 1;
    map.tilesetRows = 1;
    map.tiles.assign(10, 1);
    auto tiles = seam.AddTileGrid(map, {0, 100});
    CHECK(tiles.size() == 10);
    auto player = seam.Add({{0, 90, 8, 10}});
    Gameplay::CharacterController c(player);
    for (int i = 0; i < 10000; ++i) {
        seam.BeginStep();
        c.Step(seam, {}, 1.0f / 60);
        seam.EndStep();
        CHECK(seam.Get(player)->bounds.y == 90);
        CHECK(c.IsGrounded());
    }
    for (int i = 0; i < 40; ++i) {
        seam.BeginStep();
        c.Step(seam, {1}, 1.0f / 60);
        seam.EndStep();
        CHECK(seam.Get(player)->bounds.y == 90);
    }
    World corner;
    corner.Add({{10, 0, 1, 20}});
    corner.Add({{0, 10, 20, 1}});
    auto cb = corner.Add({{0, 0, 1, 1}});
    corner.Move(cb, {20, 20});
    CHECK(corner.Get(cb)->bounds.x == 9 && corner.Get(cb)->bounds.y == 9);
}
void PlatformsAndTriggers() {
    World w;
    auto platform = w.Add({{0, 100, 200, 10}, {}, false, true});
    auto b = w.Add({{20, 120, 10, 10}});
    w.Move(b, {0, -50});
    CHECK(w.Get(b)->bounds.y == 70);
    auto land = w.Move(b, {0, 100});
    CHECK(land.contacts.size() == 1);
    CHECK(w.Get(b)->bounds.y == 90);
    w.Move(b, {0, 30}, true);
    CHECK(w.Get(b)->bounds.y == 120);
    w.Move(b, {0, -30}, true);
    Gameplay::CharacterController c(b);
    w.BeginStep();
    c.Step(w, {}, 1.0f / 60);
    w.EndStep();
    CHECK(c.GetSupport() == platform);
    for (int i = 0; i < 100; ++i) {
        w.BeginStep();
        w.Move(platform, {1, 0});
        c.Step(w, {}, 1.0f / 60);
        w.EndStep();
        CHECK(w.Get(b)->bounds.x == 21 + static_cast<float>(i));
    }
    World triggers;
    auto t = triggers.Add({{50, 0, 1, 10}, {}, true});
    auto actor = triggers.Add({{0, 0, 1, 1}});
    triggers.BeginStep();
    triggers.Move(actor, {100, 0});
    triggers.EndStep();
    CHECK(triggers.GetTriggerEvents().size() == 2);
    triggers.BeginStep();
    triggers.Move(actor, {-50, 0});
    triggers.EndStep();
    CHECK(triggers.GetTriggerEvents().size() == 1);
    CHECK(triggers.GetTriggerEvents()[0].entered);
    triggers.BeginStep();
    triggers.EndStep();
    CHECK(triggers.GetTriggerEvents().empty());
    triggers.Remove(t);
    triggers.BeginStep();
    triggers.EndStep();
    CHECK(triggers.GetTriggerEvents().size() == 1);
    CHECK(!triggers.GetTriggerEvents()[0].entered);
}
std::vector<Vec2> Replay(int rate) {
    World w;
    w.Add({{-100, 100, 1000, 10}});
    auto b = w.Add({{0, 90, 8, 10}});
    Gameplay::CharacterController c(b);
    World resting, platforms, fast, oneway;
    Render2D::Tilemap map;
    map.width = 100;
    map.height = 1;
    map.tileWidth = 16;
    map.tileHeight = 16;
    map.tilesetColumns = 1;
    map.tilesetRows = 1;
    map.tiles.assign(100, 1);
    resting.AddTileGrid(map, {0, 100});
    auto rest = resting.Add({{0, 90, 8, 10}});
    Gameplay::CharacterController rc(rest);
    auto platform = platforms.Add({{0, 100, 200, 10}, {}, false, true});
    auto rider = platforms.Add({{20, 90, 10, 10}});
    Gameplay::CharacterController pc(rider);
    fast.Add({{100, -10, 0.01f, 30}});
    auto bullet = fast.Add({{0, 0, 1, 1}});
    oneway.Add({{0, 100, 200, 10}, {}, false, true});
    auto ob = oneway.Add({{0, 120, 8, 10}});
    std::vector<Vec2> trace;
    double accumulator = 0;
    int tick = 0;
    while (tick < 10000) {
        accumulator += 1.0 / rate;
        while (accumulator + 1e-12 >= 1.0 / 60 && tick < 10000) {
            w.BeginStep();
            c.Step(w, {tick < 100 ? 1.0f : 0.0f, tick == 30, tick >= 30 && tick < 40}, 1.0f / 60);
            w.EndStep();
            const auto r = w.Get(b)->bounds;
            trace.push_back({r.x, r.y});
            resting.BeginStep();
            rc.Step(resting, {tick < 100 ? 1.0f : 0.0f}, 1.0f / 60);
            resting.EndStep();
            CHECK(resting.Get(rest)->bounds.y == 90);
            platforms.BeginStep();
            if (tick > 0)
                platforms.Move(platform,
                               {tick % 120 < 60 ? 0.5f : -0.5f, tick % 120 < 60 ? 0.25f : -0.25f},
                               false, rider);
            pc.Step(platforms, {}, 1.0f / 60);
            platforms.EndStep();
            CHECK(pc.IsGrounded());
            CHECK(platforms.Get(rider)->bounds.Bottom() == platforms.Get(platform)->bounds.y);
            if (tick == 0)
                fast.Move(bullet, {10000, 0});
            CHECK(fast.Get(bullet)->bounds.Right() == 100);
            if (tick == 0)
                oneway.Move(ob, {0, -50});
            if (tick == 1)
                oneway.Move(ob, {0, 100});
            if (tick >= 1)
                CHECK(oneway.Get(ob)->bounds.y == 90);
            const std::array<std::pair<World *, BodyId>, 4> samples{
                {{&resting, rest}, {&platforms, rider}, {&fast, bullet}, {&oneway, ob}}};
            for (auto pair : samples) {
                const auto bounds = pair.first->Get(pair.second)->bounds;
                trace.push_back({bounds.x, bounds.y});
            }
            ++tick;
            accumulator -= 1.0 / 60;
        }
    }
    return trace;
}
void JumpTests() {
    // Coyote jump after stepping off a ledge, and buffered jump on landing.
    World w;
    w.Add({{0, 100, 20, 10}});
    auto b = w.Add({{10, 90, 8, 10}});
    Gameplay::CharacterController c(b);
    w.BeginStep();
    c.Step(w, {}, 1.0f / 60);
    w.EndStep();
    for (int i = 0; i < 4; ++i) {
        w.BeginStep();
        c.Step(w, {1}, 1.0f / 60);
        w.EndStep();
    }
    w.BeginStep();
    c.Step(w, {1, true, true}, 1.0f / 60);
    w.EndStep();
    CHECK(c.GetVelocity().y < 0);
    const auto before = c.GetVelocity().y;
    w.BeginStep();
    c.Step(w, {}, 1.0f / 60);
    w.EndStep();
    CHECK(c.GetVelocity().y > before * 0.5f);
    World buffered;
    buffered.Add({{0, 100, 200, 10}});
    auto p = buffered.Add({{0, 70, 8, 10}});
    Gameplay::CharacterController bc(p);
    bool landed = false, jumped = false;
    for (int i = 0; i < 60; ++i) {
        buffered.BeginStep();
        bc.Step(buffered, {0, i == 9, true}, 1.0f / 60);
        buffered.EndStep();
        landed = landed || bc.IsGrounded();
        jumped = jumped || (landed && bc.GetVelocity().y < 0);
    }
    CHECK(jumped);
    Gameplay::CharacterTuning noGrace;
    noGrace.coyoteTime = 0;
    noGrace.jumpBuffer = 0;
    World zero;
    zero.Add({{0, 100, 200, 10}});
    auto z = zero.Add({{0, 90, 8, 10}});
    Gameplay::CharacterController zc(z, noGrace);
    zero.BeginStep();
    zc.Step(zero, {}, 1.0f / 60);
    zero.EndStep();
    zero.BeginStep();
    zc.Step(zero, {0, true, true}, 1.0f / 60);
    zero.EndStep();
    CHECK(zc.GetVelocity().y < 0);
}
// P13 regressions found by the vertical slice: an edge touch is not a trigger
// crossing, a real overlap or pass-through still is, and Launch() bounces.
void SliceRegressions() {
    World w;
    const auto trigger = w.Add({{100, 0, 16, 16}, {}, true});
    const auto mover = w.Add({{80, 0, 10, 14}});
    w.BeginStep();
    w.Move(mover, {10, -2}); // ends exactly touching x = 100
    w.EndStep();
    CHECK(w.GetTriggerEvents().empty());
    w.BeginStep();
    w.Move(mover, {1, 0}); // one unit of real overlap
    w.EndStep();
    CHECK(w.GetTriggerEvents().size() == 1 && w.GetTriggerEvents()[0].entered);
    w.BeginStep();
    w.Move(mover, {200, 0}); // leaves in one step
    w.EndStep();
    CHECK(w.GetTriggerEvents().size() == 1 && !w.GetTriggerEvents()[0].entered);
    w.BeginStep();
    w.Move(mover, {-300, 0}); // fast pass-through still registers both edges
    w.EndStep();
    CHECK(w.GetTriggerEvents().size() == 2);
    (void)trigger;

    World ground;
    Render2D::Tilemap map;
    map.width = 4;
    map.height = 1;
    map.tileWidth = 16;
    map.tileHeight = 16;
    map.tilesetColumns = 1;
    map.tilesetRows = 1;
    map.tiles.assign(4, 1);
    ground.AddTileGrid(map, {0, 100});
    const auto body = ground.Add({{10, 86, 10, 14}});
    Gameplay::CharacterController c(body);
    ground.BeginStep();
    c.Step(ground, {}, 1.0f / 60);
    ground.EndStep();
    CHECK(c.IsGrounded());
    c.Launch(240);
    CHECK(!c.IsGrounded() && Near(c.GetVelocity().y, -240));
    ground.BeginStep();
    c.Step(ground, {}, 1.0f / 60); // jump not held: the launch is not cut short
    ground.EndStep();
    CHECK(c.GetVelocity().y < -200 && ground.Get(body)->bounds.y < 86);
    // A vertical ray exactly on the seam between two ground tiles hits one.
    const auto seam = ground.RayCast({32, 90}, {0, 40}); // seam of tiles 1 and 2
    CHECK(seam.body != 0 && Near(seam.fraction, 0.25f));
    CHECK(ground.RayCast({64, 90}, {0, 40}).body == 0); // right edge of the last tile: open
    CHECK(ground.RayCast({0, 90}, {0, 40}).body != 0);  // left edge of the first tile: closed
    bool threw = false;
    try {
        c.Launch(-1);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}
// Regression: a crossing recorded by Move() but never published must not name a
// body that was removed before EndStep() ran. Remove() purges the dead id from
// m_Crossings, so no enter event is emitted for a body that never completed a
// tick. The established exit contract is deliberately left intact: removing a
// body while an overlap is still published emits one final exit, so the survivor
// can clean up (asserted by the PlatformsAndTriggers test above).
void RemovedBodyPublishesNoStaleEnter() {
    // A crossing is pending, then the trigger is destroyed before EndStep().
    World w;
    const auto trigger = w.Add({{50, 0, 16, 16}, {}, true});
    const auto mover = w.Add({{40, 0, 10, 10}});
    w.BeginStep();
    w.Move(mover, {5, 0});
    w.Remove(trigger);
    w.EndStep();
    for (const auto &event : w.GetTriggerEvents()) {
        CHECK(event.first != trigger);
        CHECK(event.second != trigger);
    }
    CHECK(w.GetTriggerEvents().empty());

    // Removing a trigger that never overlapped publishes nothing.
    World w2;
    const auto idle = w2.Add({{200, 0, 16, 16}, {}, true});
    w2.Add({{0, 0, 10, 10}});
    w2.BeginStep();
    w2.Remove(idle);
    w2.EndStep();
    CHECK(w2.GetTriggerEvents().empty());

    // The published-overlap contract still holds: removing an overlapped trigger
    // emits exactly one exit naming the survivor, and nothing after that.
    World w3;
    const auto live = w3.Add({{50, 0, 16, 16}, {}, true});
    const auto rider = w3.Add({{40, 0, 10, 10}});
    w3.BeginStep();
    w3.Move(rider, {5, 0});
    w3.EndStep();
    CHECK(w3.GetTriggerEvents().size() == 1);
    CHECK(w3.GetTriggerEvents()[0].entered);
    w3.Remove(live);
    w3.BeginStep();
    w3.EndStep();
    CHECK(w3.GetTriggerEvents().size() == 1);
    CHECK(!w3.GetTriggerEvents()[0].entered);
    CHECK(w3.GetTriggerEvents()[0].first == rider || w3.GetTriggerEvents()[0].second == rider);
    w3.BeginStep();
    w3.EndStep();
    CHECK(w3.GetTriggerEvents().empty());
}

int main() {
    try {
        CollisionTests();
        PlatformsAndTriggers();
        JumpTests();
        SliceRegressions();
        RemovedBodyPublishesNoStaleEnter();
        const auto baseline = Replay(60);
        for (int rate : {30, 60, 144, 1000}) {
            const auto trace = Replay(rate);
            CHECK(trace.size() == baseline.size());
            CHECK(std::memcmp(trace.data(), baseline.data(), trace.size() * sizeof(Vec2)) == 0);
        }
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        ++failures;
    }
    std::cout << "physics failures=" << failures << '\n';
    return failures ? 1 : 0;
}
