#include "GroupRaidObservationStore.h"

#include "GroupRosterRegistry.h"
#include "MapMemberPartitionRegistry.h"
#include "GroupRaidObservationRegistry.h"

namespace PartyBotEngine
{
namespace GroupRaid
{

std::size_t PublishGroupRosterObservationFrame(
    std::vector<GroupRosterObservation> const& observations)
{
    return GroupRosterRegistry::Instance().PublishFrame(observations);
}

bool CopyCurrentCompleteGroupRoster(
    GroupIdentity const& group, GroupRosterCursor& cursor)
{
    return GroupRosterRegistry::Instance().CopyCurrentComplete(group, cursor);
}

std::size_t ExpireStaleMapMemberPartitions(
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    return MapMemberPartitionRegistry::Instance().ExpireStalePartitions(
        nowMs, maxAgeMs);
}

bool PublishMapMemberPartitionObservationFrame(
    MapPartitionIdentity const& partition, std::uint32_t sampledAtMs,
    std::vector<MapMemberPartitionObservation> const& observations)
{
    return MapMemberPartitionRegistry::Instance().PublishFrame(
        partition, sampledAtMs, observations) ==
        MapMemberPartitionRegistry::PublishResult::Accepted;
}

bool InvalidateMapMemberPartitionMember(
    MapPartitionIdentity const& partition, Guid memberGuid,
    std::uint64_t expectedBindingGeneration,
    std::uint64_t tombstoneBindingGeneration, std::uint32_t sampledAtMs)
{
    return MapMemberPartitionRegistry::Instance().InvalidateMember(
        partition, memberGuid, expectedBindingGeneration,
        tombstoneBindingGeneration, sampledAtMs);
}

bool RetireMapMemberPartition(MapPartitionIdentity const& partition)
{
    return MapMemberPartitionRegistry::Instance().RetirePartition(partition);
}

std::size_t CopyAllCurrentCompleteGroupRosters(
    std::vector<GroupRosterCursor>& cursors)
{
    return GroupRosterRegistry::Instance().CopyAllCurrentComplete(cursors);
}

std::size_t CopyMapMemberPartitionsForGroup(
    GroupIdentity const& group,
    std::vector<MapMemberPartitionCursor>& cursors)
{
    return MapMemberPartitionRegistry::Instance().CopyPartitionsForGroup(
        group, cursors);
}

void BeginGroupRaidObservationFrame()
{
    GroupRaidObservationRegistry::Instance().BeginFrame();
}

GroupRaidReductionResult ReduceAndPublishGroupRaidObservation(
    GroupRosterCursor const& roster,
    std::vector<MapMemberPartitionCursor> const& partitions,
    std::uint32_t nowMs, std::uint32_t maxAgeMs, std::uint32_t maxSkewMs)
{
    return GroupRaidObservationRegistry::Instance().ReduceAndPublish(
        roster, partitions, nowMs, maxAgeMs, maxSkewMs);
}

void EndGroupRaidObservationFrame()
{
    GroupRaidObservationRegistry::Instance().EndFrame();
}

bool CopyCurrentGroupRaidObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    GroupRaidObservation& observation)
{
    return GroupRaidObservationRegistry::Instance().CopyCurrent(
        group, membership, nowMs, maxAgeMs, observation);
}

std::uint32_t GroupRaidObservationDefaultMaxSourceAgeMs()
{
    return GroupRaidObservationRegistry::DefaultMaxSourceAgeMs;
}

std::uint32_t GroupRaidObservationDefaultMaxSampleSkewMs()
{
    return GroupRaidObservationRegistry::DefaultMaxSampleSkewMs;
}

} // namespace GroupRaid
} // namespace PartyBotEngine
