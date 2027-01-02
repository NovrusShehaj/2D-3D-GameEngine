// Fixed-tick interaction admission. This is not a physics query or a mutation
// engine: trusted simulation callers resolve IDs, derive current observations,
// and apply the accepted command once, synchronously at the same tick.
#pragma once

#include "Engine/Scene/Identity.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace Engine::Gameplay {

enum class InteractionKind { Use, Trigger, Grab, Release, TimerElapsed };

enum class InteractionResult {
    Accepted,
    Invalid,
    Stale,
    Duplicate,
    Unavailable,
    Distant,
    Occluded,
    NotReady,
    OwnershipMismatch
};

struct InteractionCommand {
    std::string actor;
    std::string target;
    InteractionKind kind = InteractionKind::Use;
    std::uint64_t tick = 0;
    std::uint64_t sequence = 0; // monotonic per actor, within the session
};

// Derive these from authoritative simulation state, never from the request.
struct InteractionObservation {
    std::string_view resolvedTarget;
    bool available = false;
    bool withinReach = false;
    bool unoccluded = false;
    std::string_view heldBy;
    bool timerReady = false;
};

class InteractionAdmission {
  public:
    InteractionResult Admit(const InteractionCommand &command, std::uint64_t currentTick,
                            const InteractionObservation &observation) {
        using Result = InteractionResult;
        if (!Scene::IsValidPersistentId(command.actor) ||
            !Scene::IsValidPersistentId(command.target) || command.sequence == 0) {
            return Result::Invalid;
        }
        if (command.tick != currentTick)
            return Result::Stale;
        const auto prior = m_LastAccepted.find(command.actor);
        if (prior != m_LastAccepted.end() && command.sequence <= prior->second) {
            return Result::Duplicate;
        }
        if (!observation.available || observation.resolvedTarget != command.target) {
            return Result::Unavailable;
        }
        if (!observation.withinReach)
            return Result::Distant;
        if (!observation.unoccluded)
            return Result::Occluded;
        switch (command.kind) {
        case InteractionKind::Use:
        case InteractionKind::Trigger:
            break;
        case InteractionKind::Grab:
            if (!observation.heldBy.empty())
                return Result::OwnershipMismatch;
            break;
        case InteractionKind::Release:
            if (observation.heldBy != command.actor)
                return Result::OwnershipMismatch;
            break;
        case InteractionKind::TimerElapsed:
            if (!observation.timerReady)
                return Result::NotReady;
            break;
        default:
            return Result::Invalid;
        }
        m_LastAccepted.insert_or_assign(command.actor, command.sequence);
        return Result::Accepted;
    }

    // Clear only on a new session where all previous producers are retired.
    void Reset() noexcept { m_LastAccepted.clear(); }

  private:
    std::map<std::string, std::uint64_t, std::less<>> m_LastAccepted;
};

} // namespace Engine::Gameplay
