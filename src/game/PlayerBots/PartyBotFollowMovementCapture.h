#ifndef MANGOS_PARTYBOT_FOLLOW_MOVEMENT_CAPTURE_H
#define MANGOS_PARTYBOT_FOLLOW_MOVEMENT_CAPTURE_H

#include <cstdint>

class Player;

namespace PartyBotHost
{
// Synchronous owning-Map read; only the follow target and formation leave Host.
bool CopyPartyBotFollowMovementObservation(
    Player& player, std::uint64_t& targetGuid, std::uint8_t& formationSlot);
}

#endif
