#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_STORE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_STORE_H

#include "GroupRaidObservationReducer.h"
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

// Compiled Engine consumers use the same storage boundary for World reduction,
// snapshot observation copies and Owner Receipt preflight reads.
std::size_t CopyAllCurrentCompleteGroupRosters(
    std::vector<GroupRosterCursor>& cursors);
std::size_t CopyMapMemberPartitionsForGroup(
    GroupIdentity const& group,
    std::vector<MapMemberPartitionCursor>& cursors);
void BeginGroupRaidObservationFrame();
GroupRaidReductionResult ReduceAndPublishGroupRaidObservation(
    GroupRosterCursor const& roster,
    std::vector<MapMemberPartitionCursor> const& partitions,
    std::uint32_t nowMs, std::uint32_t maxAgeMs, std::uint32_t maxSkewMs);
void EndGroupRaidObservationFrame();
bool CopyCurrentGroupRaidObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    GroupRaidObservation& observation);
std::uint32_t GroupRaidObservationDefaultMaxSourceAgeMs();
std::uint32_t GroupRaidObservationDefaultMaxSampleSkewMs();

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
