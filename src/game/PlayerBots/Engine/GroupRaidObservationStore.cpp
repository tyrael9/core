#include "GroupRaidObservationStore.h"

#include "GroupRosterRegistry.h"
#include "MapMemberPartitionRegistry.h"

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

} // namespace GroupRaid
} // namespace PartyBotEngine
