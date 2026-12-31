#include "PartyCoordinatorReservationTypes.h"

#include <type_traits>

static_assert(std::is_trivially_copyable<PartyBotEngine::Reservation>::value,
              "Coordinator reservation rows must remain detached scalar values");
static_assert(std::is_trivially_copyable<PartyBotEngine::ThreatReservation>::value,
              "Threat reservation rows must remain detached scalar values");
static_assert(sizeof(PartyBotEngine::Reservation) > 0,
              "Reservation must be a complete public value type");
static_assert(sizeof(PartyBotEngine::ThreatReservation) > 0,
              "ThreatReservation must be a complete public value type");
