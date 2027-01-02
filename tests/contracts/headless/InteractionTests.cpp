#include "Engine/Gameplay/Interaction.hpp"

#include <cstdlib>
#include <iostream>

using namespace Engine::Gameplay;
#define REQUIRE(expression)                                                                        \
    do {                                                                                           \
        if (!(expression)) {                                                                       \
            std::cerr << "failed: " << #expression << " at " << __LINE__ << '\n';                  \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)

int main() {
    using R = InteractionResult;
    InteractionAdmission admission;
    InteractionCommand request{"player", "lamp", InteractionKind::Use, 10, 1};
    InteractionObservation observed{"lamp", true, true, true, {}, false};
    REQUIRE(admission.Admit(request, 9, observed) == R::Stale);
    observed.withinReach = false;
    REQUIRE(admission.Admit(request, 10, observed) == R::Distant);
    observed.withinReach = true;
    observed.unoccluded = false;
    REQUIRE(admission.Admit(request, 10, observed) == R::Occluded);
    observed.unoccluded = true;
    observed.resolvedTarget = "different";
    REQUIRE(admission.Admit(request, 10, observed) == R::Unavailable);
    observed.resolvedTarget = "lamp";
    REQUIRE(admission.Admit(request, 10, observed) == R::Accepted);
    REQUIRE(admission.Admit(request, 10, observed) == R::Duplicate);
    request.sequence = 2;
    request.kind = InteractionKind::Grab;
    observed.heldBy = "other";
    REQUIRE(admission.Admit(request, 10, observed) == R::OwnershipMismatch);
    observed.heldBy = {};
    REQUIRE(admission.Admit(request, 10, observed) == R::Accepted);
    request.sequence = 3;
    request.kind = InteractionKind::Release;
    REQUIRE(admission.Admit(request, 10, observed) == R::OwnershipMismatch);
    observed.heldBy = "player";
    REQUIRE(admission.Admit(request, 10, observed) == R::Accepted);
    request.sequence = 4;
    request.kind = InteractionKind::TimerElapsed;
    REQUIRE(admission.Admit(request, 10, observed) == R::NotReady);
    observed.timerReady = true;
    REQUIRE(admission.Admit(request, 10, observed) == R::Accepted);
    request.sequence = 5;
    request.kind = InteractionKind::Trigger;
    observed.available = false;
    REQUIRE(admission.Admit(request, 10, observed) == R::Unavailable);
    observed.available = true;
    REQUIRE(admission.Admit(request, 10, observed) == R::Accepted);
    request.actor = "invalid actor";
    REQUIRE(admission.Admit(request, 10, observed) == R::Invalid);
    // Checkpoint replay: copy committed session admission state, replay same
    // fixed-tick inputs and derive identical accepted puzzle transitions.
    auto replay = admission;
    request.actor = "player";
    request.sequence = 6;
    request.tick = 11;
    unsigned first = 0;
    unsigned second = 0;
    for (auto *ledger : {&admission, &replay}) {
        auto &count = ledger == &admission ? first : second;
        for (unsigned i = 0; i < 2; ++i) {
            if (ledger->Admit(request, 11, observed) == R::Accepted)
                ++count;
        }
    }
    REQUIRE(first == 1 && first == second);
    std::cout << "interaction contracts passed\n";
}
