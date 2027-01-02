#include "GroupRaidEncounterObjectiveContract.h"

#include <type_traits>

using namespace PartyBotEngine::GroupRaid;

static_assert(std::is_trivially_copyable<EncounterObjectiveIdentity>::value,
              "objective identity must remain a detached value");
static_assert(std::is_trivially_copyable<EncounterObjectiveSuccessEvidence>::value,
              "objective success evidence must remain a detached value");
static_assert(sizeof(EncounterObjectiveCandidate) > 0,
              "objective candidates must be complete standalone DTOs");
static_assert(MaxEncounterObjectiveActors == 40u &&
                  MaxEncounterObjectiveRequiredSpellIds == 8u,
              "objective bounds are part of the provider contract");
