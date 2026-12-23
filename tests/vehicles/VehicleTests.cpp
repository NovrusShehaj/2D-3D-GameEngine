// P23 vehicle regression scenes: settling, stability at speed, braking, steering,
// ramp jumps, slopes (climb and hold), wall impacts, rebasing, determinism and
// lifecycle. Each scene asserts finite state and an upright chassis.
#include "Engine/Physics3D/World.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
using namespace Engine;
using namespace Engine::Physics3D;
namespace {
int failures = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            ++failures;                                                                            \
            std::cerr << __LINE__ << ": " #x "\n";                                                 \
        }                                                                                          \
    } while (false)
constexpr float kStep = 1.0f / 60;
VehicleDesc Car(Vec3 position, Quaternion rotation = {}) {
    VehicleDesc d;
    d.pose = {position, rotation};
    VehicleAxle front, rear;
    front.forward = 1.35f;
    front.maxSteerRadians = .55f;
    rear.forward = -1.35f;
    rear.engineTorqueShare = 1;
    rear.maxHandBrakeTorque = 5000;
    d.axles = {front, rear};
    return d;
}
BodyDesc Box(Vec3 position, Vec3 half, Quaternion rotation = {}) {
    BodyDesc b;
    b.pose = {position, rotation};
    b.shape.halfExtents = half;
    b.friction = 1;
    return b;
}
float Up(const VehicleState &s) { return Rotate(s.chassis.rotation, Vec3{0, 1, 0}).y; }
bool Finite(const VehicleState &s) {
    if (!IsFinite(s.chassis.position) || !IsFinite(s.velocity) || !std::isfinite(s.engineRpm))
        return false;
    for (const auto &w : s.wheels)
        if (!IsFinite(w.pose.position) || !std::isfinite(w.suspensionLength))
            return false;
    return true;
}
int Contacts(const VehicleState &s) {
    int n = 0;
    for (const auto &w : s.wheels)
        n += w.contact ? 1 : 0;
    return n;
}
std::uint64_t Hash(const VehicleState &s) {
    std::uint64_t h = 1469598103934665603ull;
    const float values[] = {s.chassis.position.x, s.chassis.position.y, s.chassis.position.z,
                            s.chassis.rotation.x, s.chassis.rotation.y, s.chassis.rotation.z,
                            s.chassis.rotation.w, s.velocity.x,         s.velocity.y,
                            s.velocity.z};
    for (float v : values) {
        std::uint32_t bits;
        std::memcpy(&bits, &v, 4);
        h = (h ^ bits) * 1099511628211ull;
    }
    return h;
}
void Settle() {
    World world;
    world.AddBody(Box({0, -.5f, 0}, {20, .5f, 20}));
    auto car = world.AddVehicle(Car({0, 1.2f, 0}));
    CHECK(world.IsVehicle(car) && world.GetVehicleCount() == 1 && world.GetBodyCount() == 2);
    for (int i = 0; i < 180; ++i)
        world.Step();
    const auto s = world.GetVehicleState(car);
    std::cout << "settle y=" << s.chassis.position.y << " contacts=" << Contacts(s)
              << " speed=" << Length(s.velocity) << '\n';
    CHECK(Finite(s) && Contacts(s) == 4 && s.wheels.size() == 4);
    CHECK(Up(s) > .999f && Length(s.velocity) < .05f);
    CHECK(s.chassis.position.y > .4f && s.chassis.position.y < 1.0f);
    // Left wheels (+X) precede right wheels (-X) on every axle.
    CHECK(s.wheels[0].pose.position.x > 0 && s.wheels[1].pose.position.x < 0);
    CHECK(s.wheels[0].pose.position.z > s.wheels[2].pose.position.z);
}
std::uint64_t Speed(bool report) {
    World world;
    world.AddBody(Box({0, -.5f, 900}, {30, .5f, 1000}));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    float minUp = 1, maxLateral = 0, topSpeed = 0;
    int time = 0;
    for (; time < 60 * 25; ++time) {
        world.SetVehicleInput(car, {1, 0, 0, 0});
        world.Step();
        const auto s = world.GetVehicleState(car);
        minUp = std::min(minUp, Up(s));
        maxLateral = std::max(maxLateral, std::abs(s.chassis.position.x));
        topSpeed = std::max(topSpeed, s.forwardSpeed);
        if (!Finite(s)) {
            CHECK(Finite(s));
            return 0;
        }
    }
    auto s = world.GetVehicleState(car);
    const float brakeStart = s.chassis.position.z, brakeSpeed = s.forwardSpeed;
    int brakeSteps = 0;
    while (world.GetVehicleState(car).forwardSpeed > .1f && brakeSteps < 60 * 20) {
        world.SetVehicleInput(car, {0, 0, 1, 0});
        world.Step();
        minUp = std::min(minUp, Up(world.GetVehicleState(car)));
        ++brakeSteps;
    }
    s = world.GetVehicleState(car);
    const float brakeDistance = s.chassis.position.z - brakeStart;
    if (report)
        std::cout << "speed top=" << topSpeed << " m/s lateral=" << maxLateral << " minUp=" << minUp
                  << " gear=" << s.gear << " brake from " << brakeSpeed << " m/s in "
                  << brakeDistance << " m/" << float(brakeSteps) * kStep << " s\n";
    CHECK(topSpeed > 25);        // at least 90 km/h on the straight
    CHECK(maxLateral < .75f);    // no drift with zero steering
    CHECK(minUp > .97f);         // no pitch/roll instability at speed or under braking
    CHECK(brakeSteps < 60 * 12); // stops
    CHECK(brakeDistance < 120);  // from >25 m/s
    CHECK(Contacts(s) == 4 && Finite(s));
    return Hash(s);
}
void Steering() {
    World world;
    world.AddBody(Box({0, -.5f, 0}, {200, .5f, 200}));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    for (int i = 0; i < 240; ++i) {
        world.SetVehicleInput(car, {.6f, 0, 0, 0});
        world.Step();
    }
    const auto before = world.GetVehicleState(car);
    for (int i = 0; i < 120; ++i) {
        world.SetVehicleInput(car, {.3f, 1, 0, 0});
        world.Step();
    }
    const auto after = world.GetVehicleState(car);
    const auto heading = Rotate(after.chassis.rotation, Vec3{0, 0, 1});
    std::cout << "steering heading=(" << heading.x << ',' << heading.z
              << ") x=" << after.chassis.position.x << " minUp=" << Up(after) << '\n';
    CHECK(before.forwardSpeed > 5);
    CHECK(heading.x < -.3f); // positive steer turns right (towards -X)
    CHECK(after.chassis.position.x < before.chassis.position.x - 1);
    CHECK(Up(after) > .95f && Contacts(after) >= 3 && Finite(after));
}
void Jump() {
    World world;
    world.AddBody(Box({0, -.5f, 300}, {20, .5f, 400}));
    // A 12 degree ramp whose top edge is 1.6 m above the road.
    const float angle = 12 * 3.14159265f / 180;
    world.AddBody(
        Box({0, .8f - 4 * std::cos(angle), 120}, {4, 4, 8}, AxisAngle({1, 0, 0}, -angle)));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    int airborne = 0, longestAir = 0, step = 0;
    float peak = 0, minUp = 1;
    for (; step < 60 * 20; ++step) {
        world.SetVehicleInput(car,
                              {world.GetVehicleState(car).forwardSpeed < 20 ? 1.0f : 0, 0, 0, 0});
        world.Step();
        const auto s = world.GetVehicleState(car);
        CHECK(Finite(s));
        peak = std::max(peak, s.chassis.position.y);
        minUp = std::min(minUp, Up(s));
        airborne = Contacts(s) == 0 ? airborne + 1 : 0;
        longestAir = std::max(longestAir, airborne);
        if (s.chassis.position.z > 200)
            break;
    }
    for (int i = 0; i < 120; ++i) {
        world.SetVehicleInput(car, {0, 0, .3f, 0});
        world.Step();
    }
    const auto s = world.GetVehicleState(car);
    std::cout << "jump air=" << float(longestAir) * kStep << " s peak=" << peak
              << " minUp=" << minUp << " landed contacts=" << Contacts(s)
              << " z=" << s.chassis.position.z << '\n';
    CHECK(longestAir >= 18); // at least 0.3 s with no wheel contact
    CHECK(peak > 2.2f);
    CHECK(minUp > .8f); // pitch limited by anti-flip cone and suspension
    CHECK(Up(s) > .99f && Contacts(s) == 4 && s.chassis.position.z > 150);
}
void Slope() {
    World world;
    const float angle = 15 * 3.14159265f / 180;
    const auto tilt = AxisAngle({1, 0, 0}, -angle);
    world.AddBody(Box(Rotate(tilt, Vec3{0, -.5f, 100}), {10, .5f, 150}, tilt));
    const auto start = Rotate(tilt, Vec3{0, .9f, 0});
    auto car = world.AddVehicle(Car(start, tilt));
    for (int i = 0; i < 90; ++i) {
        world.SetVehicleInput(car, {0, 0, 1, 1});
        world.Step();
    }
    const auto parked = world.GetVehicleState(car).chassis.position;
    for (int i = 0; i < 300; ++i) {
        world.SetVehicleInput(car, {0, 0, 1, 1});
        world.Step();
    }
    const auto held = world.GetVehicleState(car);
    const float drift = Length(held.chassis.position - parked);
    for (int i = 0; i < 600; ++i) {
        world.SetVehicleInput(car, {1, 0, 0, 0});
        world.Step();
    }
    const auto climbed = world.GetVehicleState(car);
    const float distance = Length(climbed.chassis.position - parked);
    std::cout << "slope 15deg hold drift=" << drift << " m climb=" << distance
              << " m rise=" << climbed.chassis.position.y - parked.y << " minUp(local)="
              << Dot(Rotate(climbed.chassis.rotation, {0, 1, 0}), Rotate(tilt, {0, 1, 0})) << '\n';
    CHECK(drift < .2f && Contacts(held) == 4);
    CHECK(distance > 30 && climbed.chassis.position.y > parked.y + 7);
    CHECK(Dot(Rotate(climbed.chassis.rotation, {0, 1, 0}), Rotate(tilt, {0, 1, 0})) > .97f);
    CHECK(Finite(climbed) && Contacts(climbed) == 4);
}
void Wall() {
    World world;
    world.AddBody(Box({0, -.5f, 0}, {30, .5f, 120}));
    world.AddBody(Box({0, 2, 60}, {10, 2, .5f}));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    float impact = 0, maxFront = 0;
    for (int i = 0; i < 60 * 10; ++i) {
        const auto s = world.GetVehicleState(car);
        if (s.chassis.position.z < 50)
            impact = std::max(impact, s.forwardSpeed);
        world.SetVehicleInput(
            car, {s.forwardSpeed < 15 && s.chassis.position.z < 50 ? 1.0f : 0, 0, 0, 0});
        world.Step();
        const auto front = Rotate(s.chassis.rotation, Vec3{0, 0, 2.1f}) + s.chassis.position;
        maxFront = std::max(maxFront, front.z);
        CHECK(Finite(world.GetVehicleState(car)));
    }
    const auto hit = world.GetVehicleState(car);
    for (int i = 0; i < 240; ++i) {
        world.SetVehicleInput(car, {-1, 0, 0, 0});
        world.Step();
    }
    const auto away = world.GetVehicleState(car);
    std::cout << "wall impact=" << impact << " m/s front max z=" << maxFront
              << " rest speed=" << Length(hit.velocity) << " up=" << Up(hit)
              << " reversed to z=" << away.chassis.position.z << '\n';
    CHECK(impact > 12);
    // The wall spans z=59.5..60.5. Transient contact penetration during the
    // 15 m/s impact stays below 25 cm; the chassis never tunnels or rests inside.
    CHECK(maxFront < 59.75f && hit.chassis.position.z + 2.1f < 59.55f);
    CHECK(Length(hit.velocity) < 3 && Up(hit) > .9f);
    CHECK(away.chassis.position.z < hit.chassis.position.z - 3 && Finite(away));
}
void Rebase() {
    World world;
    world.AddBody(Box({0, -.5f, 0}, {50, .5f, 200}));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    for (int i = 0; i < 120; ++i) {
        world.SetVehicleInput(car, {1, 0, 0, 0});
        world.Step();
    }
    const auto before = world.GetVehicleState(car);
    world.Rebase({0, 0, 32});
    const auto after = world.GetVehicleState(car);
    CHECK(std::abs(after.chassis.position.z - (before.chassis.position.z - 32)) < 1e-4f);
    CHECK(std::abs(after.wheels[0].pose.position.z - (before.wheels[0].pose.position.z - 32)) <
          1e-3f);
    CHECK(Length(after.velocity - before.velocity) < 1e-5f);
    for (int i = 0; i < 60; ++i) {
        world.SetVehicleInput(car, {1, 0, 0, 0});
        world.Step();
    }
    const auto later = world.GetVehicleState(car);
    CHECK(later.forwardSpeed > before.forwardSpeed && Contacts(later) == 4 && Up(later) > .98f);
}
void Lifecycle() {
    World world({1.0f / 60, {0, -9.81f, 0}, 256, 2});
    world.AddBody(Box({0, -.5f, 0}, {100, .5f, 100}));
    for (int round = 0; round < 50; ++round) {
        std::vector<VehicleId> cars;
        for (int i = 0; i < 4; ++i)
            cars.push_back(world.AddVehicle(Car({float(i) * 4 - 6, 1, float(round % 5)})));
        for (int i = 0; i < 5; ++i)
            world.Step();
        CHECK(world.GetVehicleCount() == 4 && world.GetBodyCount() == 5);
        CHECK(world.RemoveVehicle(cars[0]) && !world.RemoveVehicle(cars[0]));
        CHECK(world.RemoveBody(cars[1]) && !world.IsVehicle(cars[1]));
        CHECK(world.RemoveVehicle(cars[2]) && world.RemoveVehicle(cars[3]));
    }
    CHECK(world.GetVehicleCount() == 0 && world.GetBodyCount() == 1);
    bool threw = false;
    try {
        (void)world.GetVehicleState(1u << 20);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
    const auto rejects = [&](VehicleDesc d) {
        try {
            world.AddVehicle(d);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    auto d = Car({0, 1, 0});
    d.axles.clear();
    CHECK(rejects(d));
    d = Car({0, 1, 0});
    d.axles[1].engineTorqueShare = 0;
    CHECK(rejects(d));
    d = Car({0, 1, 0});
    d.axles[0].wheelRadius = std::nanf("");
    CHECK(rejects(d));
    d = Car({0, 1, 0});
    d.mass = -1;
    CHECK(rejects(d));
    d = Car({0, 1, 0});
    d.axles[0].suspensionMax = d.axles[0].suspensionMin;
    CHECK(rejects(d));
    auto car = world.AddVehicle(Car({0, 1, 0}));
    const auto badInput = [&](VehicleInput in) {
        try {
            world.SetVehicleInput(car, in);
        } catch (const std::invalid_argument &) {
            return true;
        }
        return false;
    };
    CHECK(badInput({2, 0, 0, 0}) && badInput({0, 0, -1, 0}) && badInput({std::nanf(""), 0, 0, 0}));
    world.Shutdown();
    CHECK(world.GetVehicleCount() == 0);
}
} // namespace
int main() {
    try {
        Settle();
        const auto a = Speed(true), b = Speed(false);
        std::cout << "determinism hash=" << std::hex << a << std::dec << '\n';
        CHECK(a == b && a != 0);
        Steering();
        Jump();
        Slope();
        Wall();
        Rebase();
        Lifecycle();
    } catch (const std::exception &e) {
        std::cerr << "vehicle exception: " << e.what() << '\n';
        ++failures;
    }
    std::cout << "vehicle failures=" << failures << '\n';
    return failures ? 1 : 0;
}
