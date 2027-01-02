#ifndef MANGOS_PARTYBOT_PARTY_COORDINATOR_TERMINAL_DISPATCH_H
#define MANGOS_PARTYBOT_PARTY_COORDINATOR_TERMINAL_DISPATCH_H

#include <cstdint>

namespace PartyBotEngine
{
// Terminal listeners pass exact shard and action identity values only.
// Engine resolves the existing shard and owns the Coordinator mutation.
void ReleasePartyCoordinatorThreatActionOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t actionId, std::uint64_t ownerGuid,
    std::uint64_t encounterId);

void ReleasePartyCoordinatorHealReservationOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t targetGuid, std::uint64_t ownerGuid,
    std::uint64_t actionId, std::uint32_t spellId,
    std::uint64_t encounterId);

void ReleasePartyCoordinatorControlReservationsOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t targetGuid, std::uint64_t ownerGuid,
    std::uint64_t actionId, std::uint32_t spellId,
    std::uint64_t encounterId);
}

#endif
