#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_STORE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_STORE_H

#include "GroupRaidContract.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine
{
namespace GroupRaid
{

// Host adapters construct these detached values from live Core Group/Map
// objects. The Engine owns registry access, validation and lifetime fencing.
std::size_t PublishGroupRosterObservationFrame(
    std::vector<GroupRosterObservation> const& observations);
bool CopyCurrentCompleteGroupRoster(
    GroupIdentity const& group, GroupRosterCursor& cursor);
std::size_t ExpireStaleMapMemberPartitions(
    std::uint32_t nowMs, std::uint32_t maxAgeMs);
bool PublishMapMemberPartitionObservationFrame(
    MapPartitionIdentity const& partition, std::uint32_t sampledAtMs,
    std::vector<MapMemberPartitionObservation> const& observations);
bool InvalidateMapMemberPartitionMember(
    MapPartitionIdentity const& partition, Guid memberGuid,
    std::uint64_t expectedBindingGeneration,
    std::uint64_t tombstoneBindingGeneration, std::uint32_t sampledAtMs);
bool RetireMapMemberPartition(MapPartitionIdentity const& partition);

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
