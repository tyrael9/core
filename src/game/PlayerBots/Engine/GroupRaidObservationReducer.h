#ifndef MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_REDUCER_H
#define MANGOS_PARTYBOT_GROUP_RAID_OBSERVATION_REDUCER_H

#include "GroupRaidContract.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Phase 3 starts with a pure value-only reduction. The roster remains the
// authority for membership; Map partitions contribute only live observations.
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

inline bool HasGroupRaidObservationIssue(
    GroupRaidObservation const& observation, GroupRaidObservationIssue issue)
{
    return (observation.issues & static_cast<std::uint32_t>(issue)) != 0;
}

inline bool GroupRaidObservationSampleAge(
    std::uint32_t nowMs, std::uint32_t sampleAtMs,
    std::uint32_t maxAgeMs, std::uint32_t& ageMs)
{
    if (!ObservationSampleIsNotOlder(nowMs, sampleAtMs))
        return false;
    ageMs = static_cast<std::uint32_t>(nowMs - sampleAtMs);
    return ageMs <= maxAgeMs;
}

inline bool GroupRaidPartitionIdentityLess(
    MapPartitionIdentity const& left, MapPartitionIdentity const& right)
{
    if (left.mapId != right.mapId)
        return left.mapId < right.mapId;
    if (left.instanceId != right.instanceId)
        return left.instanceId < right.instanceId;
    return left.lifetimeGeneration < right.lifetimeGeneration;
}

// Reduce one authoritative full roster and the current copied Map cursors into
// one immutable-by-convention Group/Raid value. This function is serialized by
// its caller (the future World-thread publisher); it never dereferences Core
// objects and never assigns work. Partial/stale partitions never contribute
// their retained historical rows. A missing member remains present but Unknown.
//
// A Complete result means every roster GUID has exactly one fresh observation
// owner and all source samples fall within maxSkewMs. validFields remains
// independent per member: Complete does not invent fields a Map did not capture.
inline GroupRaidReductionResult ReduceGroupRaidObservation(
    GroupRosterCursor const& roster,
    std::vector<MapMemberPartitionCursor> const& sourcePartitions,
    std::uint32_t nowMs,
    std::uint32_t maxAgeMs,
    std::uint32_t maxSkewMs,
    GroupObservationCursor& publicationCursor,
    GroupRaidObservation& output)
{
    if (!roster.group.IsValid() || !roster.membership.IsValid() ||
        !roster.epoch.IsValid() || !IsValidGroupRosterType(roster.rosterType) ||
        !IsValidObservationCompleteness(roster.completeness))
        return GroupRaidReductionResult::InvalidRoster;
    if (!roster.initialized || !roster.hasCompleteRoster ||
        roster.completeness != ObservationCompleteness::Complete ||
        roster.members.empty() || roster.members.size() > MaxGroupRaidMembers)
        return GroupRaidReductionResult::IncompleteRoster;
    if (maxAgeMs >= 0x80000000u || maxSkewMs >= 0x80000000u ||
        maxSkewMs > maxAgeMs)
        return GroupRaidReductionResult::InvalidTimeWindow;
    if (sourcePartitions.size() > MaxGroupRaidPartitions)
        return GroupRaidReductionResult::TooManyPartitions;
    if (publicationCursor.initialized && publicationCursor.group != roster.group)
        return GroupRaidReductionResult::WrongGroup;
    if (publicationCursor.initialized &&
        publicationCursor.epoch.value == std::numeric_limits<std::uint64_t>::max())
        return GroupRaidReductionResult::EpochExhausted;

    std::uint32_t rosterAgeMs = 0;
    if (!GroupRaidObservationSampleAge(
            nowMs, roster.sampledAtMs, maxAgeMs, rosterAgeMs))
        return GroupRaidReductionResult::StaleRoster;

    // The authoritative roster cursor is GUID-sorted by ApplyGroupRosterObservation.
    // Validate that invariant here because this reducer is also a public pure seam.
    for (std::size_t i = 0; i < roster.members.size(); ++i)
    {
        if (!roster.members[i].IsValid(roster.rosterType) ||
            (i && roster.members[i - 1].guid >= roster.members[i].guid))
            return GroupRaidReductionResult::InvalidRoster;
    }

    GroupRaidObservation reduced;
    reduced.group = roster.group;
    reduced.membership = roster.membership;
    reduced.sampledAtMs = nowMs;
    reduced.rosterType = roster.rosterType;
    reduced.oldestSourceAgeMs = rosterAgeMs;
    reduced.newestSourceAgeMs = rosterAgeMs;
    reduced.oldestSourceSampleAtMs = roster.sampledAtMs;
    reduced.newestSourceSampleAtMs = roster.sampledAtMs;
    reduced.members.reserve(roster.members.size());
    for (GroupRosterMember const& rosterMember : roster.members)
    {
        GroupRaidObservationMember member;
        member.rosterMember = rosterMember;
        reduced.members.push_back(member);
    }

    std::vector<bool> duplicatePartition(sourcePartitions.size(), false);
    for (std::size_t i = 0; i < sourcePartitions.size(); ++i)
    {
        MapPartitionIdentity const& left = sourcePartitions[i].partition;
        if (!left.mapId || !left.instanceId)
            continue;
        for (std::size_t j = i + 1; j < sourcePartitions.size(); ++j)
        {
            MapPartitionIdentity const& right = sourcePartitions[j].partition;
            // A Map/instance pair can have only one live object lifetime. Two
            // generations in one reduction are ambiguous, not two partitions.
            if (left.mapId == right.mapId && left.instanceId == right.instanceId)
            {
                duplicatePartition[i] = true;
                duplicatePartition[j] = true;
                reduced.issues |= GroupRaidIssueDuplicatePartition;
            }
        }
    }

    std::vector<std::size_t> usablePartitions;
    std::uint32_t minSourceAgeMs = rosterAgeMs;
    std::uint32_t maxSourceAgeMs = rosterAgeMs;
    for (std::size_t i = 0; i < sourcePartitions.size(); ++i)
    {
        MapMemberPartitionCursor const& source = sourcePartitions[i];
        GroupRaidObservationPartition stamp;
        stamp.partition = source.partition;
        stamp.epoch = source.epoch;
        stamp.sampledAtMs = source.sampledAtMs;
        stamp.completeness = source.completeness;
        stamp.memberCount = static_cast<std::uint32_t>(source.members.size());

        if (!source.initialized || !source.partition.IsValid() ||
            !source.epoch.IsValid())
        {
            reduced.issues |= GroupRaidIssueInvalidPartition;
            reduced.partitions.push_back(stamp);
            continue;
        }
        if (source.group != roster.group)
        {
            reduced.issues |= GroupRaidIssueForeignGroupPartition;
            reduced.partitions.push_back(stamp);
            continue;
        }
        if (source.membership != roster.membership)
        {
            reduced.issues |= GroupRaidIssueMembershipMismatch;
            reduced.partitions.push_back(stamp);
            continue;
        }
        if (duplicatePartition[i])
        {
            reduced.partitions.push_back(stamp);
            continue;
        }

        std::uint32_t ageMs = 0;
        stamp.fresh = GroupRaidObservationSampleAge(
            nowMs, source.sampledAtMs, maxAgeMs, ageMs);
        if (!stamp.fresh)
        {
            reduced.issues |= GroupRaidIssueStalePartition;
            reduced.partitions.push_back(stamp);
            continue;
        }
        if (!IsValidObservationCompleteness(source.completeness) ||
            source.completeness != ObservationCompleteness::Complete ||
            !source.hasCompleteObservation ||
            source.members.size() > MaxGroupRaidMembers)
        {
            reduced.issues |= GroupRaidIssueIncompletePartition;
            reduced.partitions.push_back(stamp);
            continue;
        }

        stamp.usable = true;
        reduced.partitions.push_back(stamp);
        usablePartitions.push_back(i);
        if (ageMs > maxSourceAgeMs)
            maxSourceAgeMs = ageMs;
        if (ageMs < minSourceAgeMs)
            minSourceAgeMs = ageMs;
    }

    reduced.oldestSourceAgeMs = maxSourceAgeMs;
    reduced.newestSourceAgeMs = minSourceAgeMs;
    reduced.oldestSourceSampleAtMs =
        static_cast<std::uint32_t>(nowMs - maxSourceAgeMs);
    reduced.newestSourceSampleAtMs =
        static_cast<std::uint32_t>(nowMs - minSourceAgeMs);

    bool const samplesCoherent =
        (maxSourceAgeMs - minSourceAgeMs) <= maxSkewMs;
    if (!samplesCoherent)
        reduced.issues |= GroupRaidIssueSampleSkewExceeded;

    if (samplesCoherent)
    {
        std::vector<bool> ambiguousMember(reduced.members.size(), false);
        for (std::size_t partitionIndex : usablePartitions)
        {
            MapMemberPartitionCursor const& source = sourcePartitions[partitionIndex];
            for (MapMemberObservation const& observation : source.members)
            {
                if (!observation.IsValid())
                {
                    reduced.issues |= GroupRaidIssueInvalidMember;
                    continue;
                }

                auto member = std::lower_bound(
                    reduced.members.begin(), reduced.members.end(),
                    observation.memberGuid,
                    [](GroupRaidObservationMember const& value, Guid guid)
                    { return value.rosterMember.guid < guid; });
                if (member == reduced.members.end() ||
                    member->rosterMember.guid != observation.memberGuid)
                {
                    reduced.issues |= GroupRaidIssueForeignMember;
                    continue;
                }

                std::size_t const memberIndex = static_cast<std::size_t>(
                    member - reduced.members.begin());
                if (member->hasMapObservation || ambiguousMember[memberIndex])
                {
                    member->hasMapObservation = false;
                    member->completeness = ObservationCompleteness::Unknown;
                    member->partition = MapPartitionIdentity();
                    member->mapObservation = MapMemberObservation();
                    ambiguousMember[memberIndex] = true;
                    reduced.issues |= GroupRaidIssueDuplicateMember;
                    continue;
                }

                member->hasMapObservation = true;
                member->completeness = ObservationCompleteness::Complete;
                member->partition = source.partition;
                member->mapObservation = observation;
            }
        }
    }
    else
    {
        // A cross-Map sample outside the skew bound is not one coherent view.
        // Keep roster identity and partition stamps, but do not expose any rows.
        for (GroupRaidObservationPartition& partition : reduced.partitions)
            partition.usable = false;
    }

    for (GroupRaidObservationMember const& member : reduced.members)
        if (!member.hasMapObservation)
            reduced.issues |= GroupRaidIssueMissingMember;

    reduced.completeness = reduced.issues == GroupRaidIssueNone
        ? ObservationCompleteness::Complete
        : ObservationCompleteness::Partial;

    std::sort(reduced.partitions.begin(), reduced.partitions.end(),
        [](GroupRaidObservationPartition const& left,
           GroupRaidObservationPartition const& right)
        { return GroupRaidPartitionIdentityLess(left.partition, right.partition); });

    GroupObservationCursor nextCursor = publicationCursor;
    std::uint64_t nextEpoch = nextCursor.initialized
        ? nextCursor.epoch.value + 1 : 1;
    GroupObservationStamp stamp;
    stamp.group = roster.group;
    stamp.membership = roster.membership;
    stamp.epoch.value = nextEpoch;
    stamp.completeness = reduced.completeness;
    stamp.sampledAtMs = nowMs;
    ObservationApplyResult const applied = ApplyObservation(nextCursor, stamp);
    if (applied != ObservationApplyResult::Accepted)
        return GroupRaidReductionResult::StalePublication;

    reduced.epoch = stamp.epoch;
    publicationCursor = nextCursor;
    output = reduced;
    return reduced.completeness == ObservationCompleteness::Complete
        ? GroupRaidReductionResult::AcceptedComplete
        : GroupRaidReductionResult::AcceptedPartial;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
