#ifndef MANGOS_PARTYBOT_WORLD_ROSTER_OBSERVATION_CAPTURE_H
#define MANGOS_PARTYBOT_WORLD_ROSTER_OBSERVATION_CAPTURE_H

#include "Engine/GroupRaidObservationReducer.h"
#include <cstdint>
#include <vector>

namespace PartyBotHost
{
// Capture the authoritative offline-preserving Group roster on the World
// thread and return detached DTOs. No Core object pointer escapes this call.
std::vector<PartyBotEngine::GroupRaid::GroupRosterObservation>
CapturePartyBotWorldRosterObservationFrame(std::uint32_t sampledAtMs);
}

#endif
