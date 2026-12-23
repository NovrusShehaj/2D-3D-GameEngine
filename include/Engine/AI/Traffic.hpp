#pragma once
#include "Engine/Math/Vec3.hpp"
#include <cstdint>
#include <memory>
#include <vector>
// P23 traffic: cars follow a directed lane graph with the Intelligent Driver
// Model (car following, speed limits, stationary obstacles). Each intersection
// admits one car at a time and only when its exit lane has room, so cars never
// overlap and cannot block an intersection. Level of detail only changes the
// update rate (far cars integrate every Nth update); games map Near to physics
// proxies and Mid to render-only cars. Owner-thread, deterministic.
namespace Engine::AI {
struct TrafficLane {
    std::vector<Vec3> points; // centreline, at least two distinct points
    float speedLimit = 13.9f;
    std::vector<std::uint32_t> next; // successor lanes starting at this lane's end
    std::int32_t intersection = -1;  // connector lanes of one junction share an id
};
struct TrafficNetwork {
    std::vector<TrafficLane> lanes;
    void Validate() const;
};
struct DriverParams {
    float length = 4.4f, maxAcceleration = 1.8f, comfortableBraking = 3, minGap = 2.5f,
          timeHeadway = 1.3f, speedFactor = 1;
};
enum class TrafficLod { Near, Mid, Far };
using CarId = std::uint64_t;
struct TrafficCar {
    CarId id = 0;
    std::uint32_t lane = 0, nextLane = 0;
    float distance = 0, speed = 0, acceleration = 0;
    DriverParams params;
    TrafficLod lod = TrafficLod::Near;
    Vec3 position, forward{0, 0, 1};
    double travelled = 0;
    bool waiting = false; // held at an intersection stop line
};
struct TrafficLodSettings {
    float nearRadius = 70, midRadius = 220;
    int farUpdateInterval = 4;
};
struct TrafficStatistics {
    std::size_t nearCars = 0, midCars = 0, farCars = 0;
    std::uint64_t intersectionEntries = 0, laneTransitions = 0, waitingTicks = 0;
    float minimumGap = 1e30f; // smallest bumper gap between a car and its leader this update
    double milliseconds = 0;
};
class TrafficSystem {
  public:
    explicit TrafficSystem(TrafficNetwork network, TrafficLodSettings lod = {},
                           std::uint32_t seed = 1);
    ~TrafficSystem();
    TrafficSystem(const TrafficSystem &) = delete;
    TrafficSystem &operator=(const TrafficSystem &) = delete;
    // Returns 0 when the spot is occupied (closer than length + minGap to a car)
    // or the lane is an intersection connector.
    CarId Spawn(std::uint32_t lane, float distance, DriverParams params = {});
    bool Despawn(CarId id);
    void SetFocus(Vec3 focus);
    // Persistent obstacles (e.g. parked vehicles, pedestrians, the player's
    // vehicle). Added obstacles survive every Update until explicitly removed.
    // AddObstacle returns a stable id; UpdateObstacle moves an existing one
    // (player/actor positions); RemoveObstacle and ClearObstacles control
    // lifetime. With stopsCarsInJunctions = false, cars already inside a
    // junction finish crossing instead of stopping (avoids a mutual wait with
    // a player who is itself blocked by that car).
    using ObstacleId = std::uint64_t;
    ObstacleId AddObstacle(Vec3 position, float radius, bool stopsCarsInJunctions = true);
    void UpdateObstacle(ObstacleId id, Vec3 position, float radius,
                        bool stopsCarsInJunctions = true);
    bool RemoveObstacle(ObstacleId id);
    void ClearObstacles() noexcept;
    std::size_t GetObstacleCount() const noexcept;
    TrafficStatistics Update(float delta);
    const TrafficCar &Get(CarId id) const;
    std::vector<CarId> GetCars() const;
    std::size_t GetCount() const noexcept;
    const TrafficNetwork &GetNetwork() const noexcept;
    float GetLaneLength(std::uint32_t lane) const;
    Vec3 Sample(std::uint32_t lane, float distance, Vec3 *forward = nullptr) const;
    // Car currently admitted to each intersection (0 = free).
    std::vector<CarId> GetIntersectionOccupants() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::AI
