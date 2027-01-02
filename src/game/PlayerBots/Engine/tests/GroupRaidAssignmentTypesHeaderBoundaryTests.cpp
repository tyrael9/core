#include "GroupRaidAssignmentTypes.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(sizeof(AssignmentSlot) > 0 && sizeof(AssignmentCandidate) > 0 &&
                  sizeof(AuthorizedAssignment) > 0,
              "assignment producer/consumer values must be complete DTOs");
static_assert(std::is_same<decltype(AuthorizedAssignment::lifecycle),
                           AssignmentRecord>::value,
              "authorized rows must own the standalone assignment lifecycle record");

static_assert(std::is_same<decltype(AssignmentRecord::objective),
                           EncounterObjectiveIdentity>::value,
              "the authoritative lifecycle row must retain the exact objective generation");

static_assert(std::is_same<decltype(AssignmentCandidate::objective),
                           EncounterObjectiveCandidate>::value &&
                  std::is_same<decltype(AuthorizedAssignment::objective),
                               EncounterObjectiveCandidate>::value,
              "assignment producer and authorized receipt must retain objective values");
