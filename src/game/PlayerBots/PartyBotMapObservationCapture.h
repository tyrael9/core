#ifndef MANGOS_PARTYBOT_MAP_OBSERVATION_CAPTURE_H
#define MANGOS_PARTYBOT_MAP_OBSERVATION_CAPTURE_H

#include "Engine/GroupRaidObservationReducer.h"
#include <cstdint>
#include <vector>

class Map;
class Player;

namespace PartyBotHost
{
// A detached Map-thread sample. The borrowed Map reference is consumed
// synchronously by CapturePartyBotMapMemberPartitionFrame and never retained.
struct MapMemberPartitionFrame
{
    PartyBotEngine::GroupRaid::MapPartitionIdentity partition;
    std::uint32_t sampledAtMs = 0;
    std::vector<PartyBotEngine::GroupRaid::MapMemberPartitionObservation> observations;
};

// Host-only Core sampling; the returned frame contains values only.
MapMemberPartitionFrame CapturePartyBotMapMemberPartitionFrame(Map& map);

// Copy a PartyBot follow target/formation from a live Player on its owner thread.
bool CopyPartyBotFollowMovementObservation(
    Player* player, std::uint64_t& targetGuid, std::uint8_t& formationSlot);
}

#endif
