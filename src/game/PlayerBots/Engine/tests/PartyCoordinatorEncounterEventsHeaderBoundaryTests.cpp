#include "PartyCoordinatorEncounterEvents.h"

#include <type_traits>

static_assert(std::is_trivially_copyable<PartyBotEngine::PartyMemberStateChange>::value,
              "party-member state changes must remain detached scalar values");
static_assert(std::is_trivially_copyable<PartyBotEngine::EncounterHeartbeat>::value,
              "encounter heartbeat must remain a detached scalar value");
static_assert(std::is_trivially_copyable<PartyBotEngine::EncounterTransition>::value,
              "encounter transitions must remain detached scalar values");
static_assert(sizeof(PartyBotEngine::EncounterTraceEventClass) == sizeof(std::uint8_t),
              "encounter trace classification must retain its compact value representation");
static_assert(sizeof(PartyBotEngine::EncounterTraceAdmission) == sizeof(std::uint8_t),
              "encounter trace admission must retain its compact value representation");
