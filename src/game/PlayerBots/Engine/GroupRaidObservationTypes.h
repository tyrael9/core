#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_TYPES_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_TYPES_H

#include "GroupRaidIdentityTypes.h"
#include "GroupRaidSourceObservationTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Group/Raid observation capacity belongs to the value contract, not the reducer.
static std::size_t const MaxGroupRaidMembers = 40;
static std::size_t const MaxGroupRaidPartitions = 40;

enum GroupRaidObservationIssue : std::uint32_t
{
    GroupRaidIssueNone = 0,
    GroupRaidIssueIncompletePartition = 1u << 0,
    GroupRaidIssueStalePartition = 1u << 1,
    GroupRaidIssueMembershipMismatch = 1u << 2,
    GroupRaidIssueForeignGroupPartition = 1u << 3,
    GroupRaidIssueDuplicatePartition = 1u << 4,
    GroupRaidIssueInvalidPartition = 1u << 5,
    GroupRaidIssueForeignMember = 1u << 6,
    GroupRaidIssueInvalidMember = 1u << 7,
    GroupRaidIssueDuplicateMember = 1u << 8,
    GroupRaidIssueMissingMember = 1u << 9,
    GroupRaidIssueSampleSkewExceeded = 1u << 10
};

struct GroupRaidObservationMember
{
    GroupRosterMember rosterMember;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    bool hasMapObservation = false;
    MapPartitionIdentity partition;
    MapMemberObservation mapObservation;
};

struct GroupRaidObservationPartition
{
    MapPartitionIdentity partition;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    std::uint32_t memberCount = 0;
    bool fresh = false;
    bool usable = false;
};

struct GroupRaidObservation
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    std::uint32_t oldestSourceSampleAtMs = 0;
    std::uint32_t newestSourceSampleAtMs = 0;
    std::uint32_t oldestSourceAgeMs = 0;
    std::uint32_t newestSourceAgeMs = 0;
    std::uint32_t issues = GroupRaidIssueNone;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    GroupRosterType rosterType = GroupRosterType::Unknown;
    std::vector<GroupRaidObservationMember> members;
    std::vector<GroupRaidObservationPartition> partitions;
};

enum class GroupRaidReductionResult : std::uint8_t
{
    AcceptedComplete,
    AcceptedPartial,
    InvalidRoster,
    IncompleteRoster,
    StaleRoster,
    WrongGroup,
    TooManyPartitions,
    InvalidTimeWindow,
    EpochExhausted,
    StalePublication
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
