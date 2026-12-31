#include "GroupRaidAssignmentContract.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(AssignmentRecord) > 0 && sizeof(AssignmentEvent) > 0,
              "assignment lifecycle rows/events must remain complete detached values");
static_assert(MaxAssignmentLeaseDurationMs == 5000u,
              "the assignment lease duration contract must remain unchanged");
static_assert(std::is_same<
                  decltype(&ApplyAssignmentEvent),
                  AssignmentApplyResult (*)(AssignmentRecord&,
                                             AssignmentEvent const&)>::value,
              "the lifecycle transition function must remain part of the standalone assignment contract");
