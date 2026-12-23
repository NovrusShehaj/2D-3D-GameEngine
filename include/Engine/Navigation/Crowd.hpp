#pragma once
#include "NavMesh.hpp"
#include <cstdint>
#include <memory>
#include <vector>
// P23: crowd simulation with level of detail. Near agents are simulated by
// DetourCrowd (corridors, local avoidance, separation) every update; far agents
// follow their straight path without avoidance at a reduced rate; agents whose
// position or path leaves the resident navigation tiles are frozen until the
// streamed tiles return. Owner-thread only; borrows the NavMesh, which must
// outlive the crowd. Deterministic for identical call sequences.
namespace Engine::Navigation {
using AgentId = std::uint64_t;
struct AgentParams {
    float radius = .35f, height = 1.8f, maxSpeed = 1.4f, maxAcceleration = 6,
          separationWeight = 1.5f;
};
enum class AgentLod { Near, Far, Frozen };
enum class AgentMotion { Idle, Moving, Arrived, Blocked };
struct AgentState {
    Vec3 position, velocity, target;
    AgentLod lod = AgentLod::Frozen;
    AgentMotion motion = AgentMotion::Idle;
    bool hasTarget = false;
};
struct CrowdLodSettings {
    float nearRadius = 40, farRadius = 160; // beyond farRadius agents freeze
    int farUpdateInterval = 4;              // far agents integrate every Nth update
    std::size_t maxNear = 128;
    float arrivalDistance = .6f;
};
struct CrowdStatistics {
    std::size_t nearAgents = 0, farAgents = 0, frozenAgents = 0;
    std::uint64_t promotions = 0, demotions = 0, freezes = 0, repaths = 0, arrivals = 0;
    double milliseconds = 0;
};
class Crowd {
  public:
    explicit Crowd(NavMesh &navigation, std::size_t maxAgents = 1024, CrowdLodSettings lod = {},
                   float maxAgentRadius = .6f);
    ~Crowd();
    Crowd(const Crowd &) = delete;
    Crowd &operator=(const Crowd &) = delete;
    // Snaps to the nearest resident polygon; returns 0 if none is within 2 m.
    AgentId Add(Vec3 position, AgentParams params = {});
    bool Remove(AgentId id);
    bool SetTarget(AgentId id, Vec3 target);
    bool Stop(AgentId id);
    void SetFilter(const QueryFilter &filter);
    void SetFocus(Vec3 focus);
    CrowdStatistics Update(float delta);
    AgentState Get(AgentId id) const;
    std::vector<AgentId> GetAgents() const;
    std::size_t GetCount() const noexcept;
    const CrowdStatistics &GetStatistics() const noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_Impl;
};
} // namespace Engine::Navigation
