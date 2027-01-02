#ifndef MANGOS_PARTYBOT_GROUP_RAID_SOURCE_OBSERVATION_ALGORITHMS_H
#define MANGOS_PARTYBOT_GROUP_RAID_SOURCE_OBSERVATION_ALGORITHMS_H

#include "GroupRaidSourceObservationTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Pure cursor/roster transition algorithms over detached source-observation
// DTOs. This header owns no Core pointers and no assignment authority state.

inline ObservationApplyResult ApplyObservation(
    GroupObservationCursor& cursor, GroupObservationStamp const& stamp)
{
    if (!stamp.group.IsValid() || !stamp.membership.IsValid() ||
        !stamp.epoch.IsValid())
        return ObservationApplyResult::InvalidIdentity;
    if (!IsValidObservationCompleteness(stamp.completeness))
        return ObservationApplyResult::InvalidCompleteness;

    if (!cursor.initialized)
    {
        cursor.group = stamp.group;
        cursor.membership = stamp.membership;
        cursor.epoch = stamp.epoch;
        cursor.completeness = stamp.completeness;
        cursor.sampledAtMs = stamp.sampledAtMs;
        cursor.initialized = true;
        return ObservationApplyResult::Accepted;
    }

    if (stamp.group != cursor.group)
        return ObservationApplyResult::WrongGroup;

    if (stamp.membership.value < cursor.membership.value)
        return ObservationApplyResult::StaleMembership;

    // ObservationEpoch is Group-wide publication order, independent of
    // MembershipGeneration. A roster change must never reset this sequence.
    // Check sample time first so delayed publications are identified as stale
    // even if their producer also reused an old epoch.
    if (!ObservationSampleIsNotOlder(stamp.sampledAtMs, cursor.sampledAtMs))
        return ObservationApplyResult::StaleSampleTime;
    if (stamp.epoch.value < cursor.epoch.value)
        return ObservationApplyResult::OutOfOrderEpoch;
    if (stamp.epoch == cursor.epoch)
        return ObservationApplyResult::Duplicate;

    cursor.membership = stamp.membership;
    cursor.epoch = stamp.epoch;
    cursor.completeness = stamp.completeness;
    cursor.sampledAtMs = stamp.sampledAtMs;
    return ObservationApplyResult::Accepted;
}

inline MemberBindingApplyResult AdvanceMemberBindingGeneration(
    MemberBindingCursor& cursor, Guid memberGuid)
{
    if (!memberGuid)
        return MemberBindingApplyResult::InvalidMember;
    if (!cursor.initialized)
    {
        cursor.memberGuid = memberGuid;
        cursor.generation.value = 1;
        cursor.initialized = true;
        return MemberBindingApplyResult::Initialized;
    }
    if (cursor.memberGuid != memberGuid)
        return MemberBindingApplyResult::WrongMember;
    if (!cursor.generation.TryAdvance())
        return MemberBindingApplyResult::GenerationExhausted;
    return MemberBindingApplyResult::Rebound;
}

inline bool SameGroupRosterIdentitySet(
    std::vector<GroupRosterMember> const& left,
    std::vector<GroupRosterMember> const& right)
{
    if (left.size() != right.size())
        return false;
    for (std::size_t i = 0; i < left.size(); ++i)
        if (left[i].guid != right[i].guid)
            return false;
    return true;
}

inline GroupRosterApplyResult ApplyGroupRosterObservation(
    GroupRosterCursor& cursor, GroupRosterObservation const& observation)
{
    if (!observation.group.IsValid() || !observation.epoch.IsValid())
        return GroupRosterApplyResult::InvalidIdentity;
    if (!IsValidObservationCompleteness(observation.completeness))
        return GroupRosterApplyResult::InvalidCompleteness;
    if (!IsValidGroupRosterType(observation.rosterType))
        return GroupRosterApplyResult::InvalidRosterType;
    if (cursor.initialized && observation.group != cursor.group)
        return GroupRosterApplyResult::WrongGroup;

    if (cursor.initialized)
    {
        if (!ObservationSampleIsNotOlder(observation.sampledAtMs, cursor.sampledAtMs))
            return GroupRosterApplyResult::StaleSampleTime;
        if (observation.epoch.value < cursor.epoch.value)
            return GroupRosterApplyResult::OutOfOrderEpoch;
        if (observation.epoch == cursor.epoch)
            return GroupRosterApplyResult::Duplicate;
    }

    // Unknown/Partial publications advance freshness but cannot erase the
    // last complete GUID set or advance MembershipGeneration.
    if (observation.completeness != ObservationCompleteness::Complete)
    {
        if (!cursor.initialized)
        {
            cursor.group = observation.group;
            cursor.initialized = true;
        }
        cursor.epoch = observation.epoch;
        cursor.sampledAtMs = observation.sampledAtMs;
        cursor.completeness = observation.completeness;
        return GroupRosterApplyResult::AcceptedIncomplete;
    }

    if (observation.members.empty())
        return GroupRosterApplyResult::EmptyRoster;
    if (observation.members.size() > 40)
        return GroupRosterApplyResult::TooManyMembers;
    if (observation.rosterType == GroupRosterType::Party &&
        observation.members.size() > 5)
        return GroupRosterApplyResult::PartyRosterTooLarge;

    std::vector<GroupRosterMember> canonical = observation.members;
    std::sort(canonical.begin(), canonical.end(), GroupRosterMemberGuidLess);
    for (std::size_t i = 0; i < canonical.size(); ++i)
    {
        if (!canonical[i].IsValid(observation.rosterType))
            return GroupRosterApplyResult::InvalidMember;
        if (i && canonical[i - 1].guid == canonical[i].guid)
            return GroupRosterApplyResult::DuplicateMember;
    }

    bool const membershipChanged = !cursor.hasCompleteRoster ||
        !SameGroupRosterIdentitySet(cursor.members, canonical);
    MembershipGeneration nextMembership = cursor.membership;
    if (membershipChanged)
    {
        if (!nextMembership.IsValid())
            nextMembership.value = 1;
        else if (!nextMembership.TryAdvance())
            return GroupRosterApplyResult::MembershipGenerationExhausted;
    }

    cursor.group = observation.group;
    cursor.membership = nextMembership;
    cursor.epoch = observation.epoch;
    cursor.sampledAtMs = observation.sampledAtMs;
    cursor.completeness = ObservationCompleteness::Complete;
    cursor.rosterType = observation.rosterType;
    cursor.members.swap(canonical);
    cursor.initialized = true;
    cursor.hasCompleteRoster = true;
    return GroupRosterApplyResult::AcceptedComplete;
}

inline MapMemberPartitionApplyResult ApplyMapMemberPartitionObservation(
    MapMemberPartitionCursor& cursor,
    MapMemberPartitionObservation const& observation)
{
    if (!observation.group.IsValid() || !observation.membership.IsValid() ||
        !observation.partition.IsValid() || !observation.epoch.IsValid())
        return MapMemberPartitionApplyResult::InvalidIdentity;
    if (!IsValidObservationCompleteness(observation.completeness))
        return MapMemberPartitionApplyResult::InvalidCompleteness;

    if (cursor.initialized)
    {
        if (observation.group != cursor.group)
            return MapMemberPartitionApplyResult::WrongGroup;
        if (observation.partition != cursor.partition)
            return MapMemberPartitionApplyResult::WrongPartition;
        if (observation.membership.value < cursor.membership.value)
            return MapMemberPartitionApplyResult::StaleMembership;
        if (!ObservationSampleIsNotOlder(
                observation.sampledAtMs, cursor.sampledAtMs))
            return MapMemberPartitionApplyResult::StaleSampleTime;
        if (observation.epoch.value < cursor.epoch.value)
            return MapMemberPartitionApplyResult::OutOfOrderEpoch;
        if (observation.epoch == cursor.epoch)
            return MapMemberPartitionApplyResult::Duplicate;
    }

    bool const membershipChanged = cursor.initialized &&
        observation.membership != cursor.membership;
    if (observation.completeness != ObservationCompleteness::Complete)
    {
        if (!cursor.initialized)
        {
            cursor.group = observation.group;
            cursor.partition = observation.partition;
            cursor.initialized = true;
        }
        if (membershipChanged)
        {
            cursor.members.clear();
            cursor.hasCompleteObservation = false;
        }
        cursor.membership = observation.membership;
        cursor.epoch = observation.epoch;
        cursor.sampledAtMs = observation.sampledAtMs;
        cursor.completeness = observation.completeness;
        return MapMemberPartitionApplyResult::AcceptedIncomplete;
    }

    std::vector<MapMemberObservation> canonical = observation.members;
    std::sort(canonical.begin(), canonical.end(),
        [](MapMemberObservation const& left, MapMemberObservation const& right)
        { return left.memberGuid < right.memberGuid; });

    for (std::size_t i = 0; i < canonical.size(); ++i)
    {
        if (!canonical[i].IsValid())
            return MapMemberPartitionApplyResult::InvalidMember;
        if (i && canonical[i - 1].memberGuid == canonical[i].memberGuid)
            return MapMemberPartitionApplyResult::DuplicateMember;
    }

    // Within one unchanged membership/Map partition, a lower actor binding
    // can never overwrite a newer reconnect or local actor rebind.
    if (!membershipChanged && cursor.hasCompleteObservation)
    {
        for (MapMemberObservation const& incoming : canonical)
        {
            auto previous = std::lower_bound(cursor.members.begin(),
                cursor.members.end(), incoming.memberGuid,
                [](MapMemberObservation const& member, Guid guid)
                { return member.memberGuid < guid; });
            if (previous != cursor.members.end() &&
                previous->memberGuid == incoming.memberGuid &&
                incoming.bindingGeneration.value <
                    previous->bindingGeneration.value)
                return MapMemberPartitionApplyResult::StaleBinding;
        }
    }

    cursor.group = observation.group;
    cursor.membership = observation.membership;
    cursor.partition = observation.partition;
    cursor.epoch = observation.epoch;
    cursor.sampledAtMs = observation.sampledAtMs;
    cursor.completeness = ObservationCompleteness::Complete;
    cursor.members.swap(canonical);
    cursor.initialized = true;
    cursor.hasCompleteObservation = true;
    return MapMemberPartitionApplyResult::AcceptedComplete;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
