#include "Engine/Gameplay/CharacterController.hpp"
#include "Engine/Render2D/Tilemap.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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
// ENG-P1-003 (F05): a contact snapped at a fractional coordinate must never
// leave the box inside the solid, so the next Move cannot report initial
// penetration and repeated slides do not drift.
void ConservativeContacts() {
    {
        // The audit probe: a 10-unit box landing on y = 0.1.
        World w;
        const auto a = w.Add({{0, -20, 10, 10}});
        w.Add({{0, 0.1f, 100, 10}});
        w.Move(a, {0, 20});
        CHECK(w.Get(a)->bounds.Bottom() <= 0.1f);
        bool threw = false;
        try {
            w.Move(a, {1, 0});
        } catch (const std::exception &) {
            threw = true;
        }
        CHECK(!threw);
        CHECK(w.Get(a)->bounds.x == 1);
    }
    std::uint32_t seed = 20261214u;
    const auto uniform = [&seed](float lo, float hi) {
        seed = seed * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>(seed >> 8) / 16777216.0f;
    };
    int landings = 0;
    for (int i = 0; i < 10000; ++i) {
        // Every fourth case sits near the +/-1,000,000 limit, where floats are
        // 1/16 apart; the rest use ordinary fractional coordinates.
        const float range = i % 4 == 0 ? 900000.0f : 1000.0f;
        const bool vertical = i % 2 == 0;
        const float sign = (i / 2) % 2 == 0 ? 1.0f : -1.0f; // +1 approaches from -x/-y
        const float bw = uniform(0.5f, 16.0f);
        const float bh = uniform(0.5f, 16.0f);
        const float gap = uniform(1.0f, 20.0f);
        Rect solid;
        Rect start;
        Vec2 push;
        Vec2 slide;
        if (vertical) {
            solid = {uniform(-range, range), uniform(-range, range), uniform(100, 400),
                     uniform(1, 64)};
            const float x = uniform(solid.x + 20, solid.Right() - bw - 20);
            start = sign > 0 ? Rect{x, solid.y - bh - gap, bw, bh}
                             : Rect{x, solid.Bottom() + gap, bw, bh};
            push = {uniform(-3, 3), sign * (gap + solid.height * 0.5f)};
            slide = {uniform(-1, 1), sign};
        } else {
            solid = {uniform(-range, range), uniform(-range, range), uniform(1, 64),
                     uniform(100, 400)};
            const float y = uniform(solid.y + 20, solid.Bottom() - bh - 20);
            start = sign > 0 ? Rect{solid.x - bw - gap, y, bw, bh}
                             : Rect{solid.Right() + gap, y, bw, bh};
            push = {sign * (gap + solid.width * 0.5f), uniform(-3, 3)};
            slide = {sign, uniform(-1, 1)};
        }
        World w;
        w.Add({solid});
        const auto box = w.Add({start});
        try {
            const auto result = w.Move(box, push);
            CHECK(result.contacts.size() == 1);
            CHECK(w.Overlap(w.Get(box)->bounds, {}, box).empty());
            const Rect landed = w.Get(box)->bounds;
            for (int k = 0; k < 3; ++k) {
                w.Move(box, slide); // pressing into the surface while sliding along it
                CHECK(w.Overlap(w.Get(box)->bounds, {}, box).empty());
            }
            // No drift along the contact normal.
            CHECK(vertical ? w.Get(box)->bounds.y == landed.y : w.Get(box)->bounds.x == landed.x);
            ++landings;
        } catch (const std::exception &error) {
            std::cerr << "case " << i << ": " << error.what() << '\n';
            ++failures;
        }
    }
    CHECK(landings == 10000);
    // A body that really starts inside a solid is still rejected.
    World overlap;
    overlap.Add({{0, 0, 10, 10}});
    const auto inside = overlap.Add({{5, 5, 10, 10}});
    bool rejected = false;
    try {
        overlap.Move(inside, {1, 0});
    } catch (const std::logic_error &) {
        rejected = true;
    }
    CHECK(rejected);
}

// ENG-P1-004 (F05): one-way colliders block only a top-face entry.
void OneWayRules() {
    {
        // The audit probe: a downward diagonal reaching the side first passes.
        World w;
        const auto m = w.Add({{0, 0, 10, 10}});
        Collider side{{20, 20, 10, 10}};
        side.oneWay = true;
        w.Add(side);
        const auto result = w.Move(m, {20, 30});
        CHECK(result.contacts.empty());
        CHECK(result.displacement.x == 20 && result.displacement.y == 30);
    }
    {
        // A vertical fall lands flush on the top face.
        World w;
        Collider top{{0, 100, 50, 10}};
        top.oneWay = true;
        const auto platform = w.Add(top);
        const auto b = w.Add({{10, 60, 10, 10}});
        const auto result = w.Move(b, {0, 100});
        CHECK(result.contacts.size() == 1 && result.contacts[0].body == platform);
        CHECK(w.Get(b)->bounds.Bottom() == 100);
        // An explicit drop passes through.
        w.Move(b, {0, 30}, true);
        CHECK(w.Get(b)->bounds.y == 120);
        // Moving up from below passes through.
        w.Move(b, {0, -80});
        CHECK(w.Get(b)->bounds.y == 40);
    }
    {
        // A diagonal that reaches the top face first lands and keeps sliding.
        World w;
        Collider top{{20, 100, 60, 10}};
        top.oneWay = true;
        w.Add(top);
        const auto b = w.Add({{15, 80, 10, 10}});
        const auto result = w.Move(b, {30, 30});
        CHECK(result.contacts.size() == 1 && result.contacts[0].normal.y < 0);
        CHECK(w.Get(b)->bounds.Bottom() == 100 && w.Get(b)->bounds.x == 45);
    }
    {
        // An exact corner (top and side reached together) counts as a landing.
        World w;
        Collider corner{{20, 20, 10, 10}};
        corner.oneWay = true;
        w.Add(corner);
        const auto b = w.Add({{0, 0, 10, 10}});
        const auto result = w.Move(b, {20, 20});
        CHECK(result.contacts.size() == 1 && result.contacts[0].normal.y < 0);
        CHECK(w.Get(b)->bounds.x == 20 && w.Get(b)->bounds.y == 10);
    }
    {
        // Entering from the side below the top passes; solids still block sides.
        World w;
        Collider top{{0, 100, 50, 10}};
        top.oneWay = true;
        w.Add(top);
        const auto b = w.Add({{-20, 98, 10, 10}});
        CHECK(w.Move(b, {40, 1}).contacts.empty());
        World solid;
        solid.Add({{20, 20, 10, 10}});
        const auto s = solid.Add({{0, 0, 10, 10}});
        CHECK(solid.Move(s, {20, 30}).contacts.size() >= 1);
    }
}
// ENG-P1-009 (F11): a tapped jump peaks below a held one, also when the tap
// was buffered in the air and released before landing (it used to launch at
// full height because the release happened while falling).
float ApexHeight(int pressTick, int releaseTick, float startY) {
    World w;
    w.Add({{-100, 100, 1000, 10}});
    const auto body = w.Add({{0, startY, 8, 10}});
    Gameplay::CharacterController c(body);
    float lowest = startY;
    bool launched = false;
    for (int tick = 0; tick < 240; ++tick) {
        Gameplay::CharacterInput input;
        input.jumpPressed = tick == pressTick;
        input.jumpHeld = tick >= pressTick && tick < releaseTick;
        w.BeginStep();
        c.Step(w, input, 1.0f / 60);
        w.EndStep();
        launched = launched || c.GetVelocity().y < 0;
        if (launched) {
            lowest = std::min(lowest, w.Get(body)->bounds.y);
        }
    }
    return launched ? 90.0f - lowest : 0.0f; // rest height is y = 90
}

void TapAndHoldJumps() {
    const float hold = ApexHeight(5, 1000, 90);
    const float tap = ApexHeight(5, 6, 90);
    const float sameTick = ApexHeight(5, 5, 90); // pressed and released within one tick
    CHECK(hold > 0 && tap > 0 && sameTick > 0);
    CHECK(tap < hold * 0.6f);
    CHECK(sameTick <= tap);
    // Buffered: falling from y = 60 (lands around tick 13); jump pressed at
    // tick 8 within the 0.12 s buffer, released at tick 9, before landing.
    const float bufferedTap = ApexHeight(8, 9, 60);
    const float bufferedHold = ApexHeight(8, 1000, 60);
    CHECK(bufferedTap > 0 && bufferedHold > 0);
    CHECK(bufferedTap < bufferedHold * 0.6f);
    CHECK(std::abs(bufferedHold - hold) < 1.0f);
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
    // ENG-P1-004: a running jump that meets a one-way platform's side first
    // passes it and lands on its top, identically at every presentation rate.
    World diagonal;
    diagonal.Add({{-100, 100, 1000, 10}});
    const auto ledge = diagonal.Add({{40, 70, 80, 6}, {}, false, true});
    auto jumper = diagonal.Add({{0, 82, 8, 18}});
    Gameplay::CharacterController dc(jumper);
    bool landedOnLedge = false;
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
            diagonal.BeginStep();
            dc.Step(diagonal, {tick < 60 ? 1.0f : 0.0f, tick == 2, tick >= 2 && tick < 30},
                    1.0f / 60);
            diagonal.EndStep();
            landedOnLedge = landedOnLedge || (dc.IsGrounded() && dc.GetSupport() == ledge);
            if (tick == 9999)
                CHECK(landedOnLedge);
            const std::array<std::pair<World *, BodyId>, 5> samples{{{&resting, rest},
                                                                     {&platforms, rider},
                                                                     {&fast, bullet},
                                                                     {&oneway, ob},
                                                                     {&diagonal, jumper}}};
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

// ENG-P1-010: a jump is anchored to the surface it launches from. Carrying the
// support's velocity into the launch keeps the apex above that surface the same
// whether the platform is still, rising, or falling; without it a rising lift
// steals the jump height (the rider's ascent is measured against a moving
// origin) and a falling one hands out free height.
float ApexAboveSurface(float platformVy) {
    World w;
    const auto platform = w.Add({{0, 100, 400, 10}, {}, false, true});
    const auto rider = w.Add({{20, 60, 8, 10}}); // starts above it and falls onto it
    Gameplay::CharacterController c(rider);
    const float dt = 1.0f / 60;
    bool launched = false;
    float base = 0, lowest = 0;
    for (int tick = 0; tick < 400; ++tick) {
        w.BeginStep();
        w.Move(platform, {0, platformVy * dt}, false, rider);
        Gameplay::CharacterInput input;
        input.jumpPressed = c.IsGrounded() && tick >= 12;
        input.jumpHeld = true;
        c.Step(w, input, dt);
        w.EndStep();
        const float rel = w.Get(rider)->bounds.y - w.Get(platform)->bounds.y;
        if (!launched && c.GetVelocity().y < 0) {
            launched = true;
            base = lowest = rel;
        }
        if (launched) {
            if (rel < lowest)
                lowest = rel;
            if (c.IsGrounded())
                break;
        }
    }
    CHECK(launched);
    return base - lowest;
}

void JumpAnchoredToLaunchSurface() {
    const float still = ApexAboveSurface(0);
    CHECK(still > 0);
    for (float vy : {-240.0f, -120.0f, -60.0f, 60.0f, 120.0f, 240.0f}) {
        const float apex = ApexAboveSurface(vy);
        CHECK(apex > 0);
        CHECK(std::abs(apex - still) < 0.01f);
    }
    // A rider on a still platform is unaffected by the change.
    World w;
    w.Add({{0, 100, 1000, 10}});
    const auto body = w.Add({{0, 90, 8, 10}});
    Gameplay::CharacterController c(body);
    for (int i = 0; i < 3; ++i) {
        w.BeginStep();
        c.Step(w, {}, 1.0f / 60);
        w.EndStep();
    }
    CHECK(c.IsGrounded());
    CHECK(c.GetSupport() != 0);
}
int main() {
    try {
        CollisionTests();
        PlatformsAndTriggers();
        JumpTests();
        SliceRegressions();
        RemovedBodyPublishesNoStaleEnter();
        ConservativeContacts();
        OneWayRules();
        TapAndHoldJumps();
        JumpAnchoredToLaunchSurface();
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
