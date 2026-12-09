#ifndef MANGOS_PARTYBOT_GROUP_RAID_CONTRACT_H
#define MANGOS_PARTYBOT_GROUP_RAID_CONTRACT_H

#include "DecisionTypes.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// Strong, value-only identities. Group generation distinguishes reuse of a
// Core Group ID; map/instance are deliberately not part of GroupIdentity.
struct GroupIdentity
{
    std::uint32_t coreGroupId = 0;
    std::uint64_t generation = 0;

    bool IsValid() const { return coreGroupId != 0 && generation != 0; }
};

inline bool operator==(GroupIdentity const& left, GroupIdentity const& right)
{
    return left.coreGroupId == right.coreGroupId &&
        left.generation == right.generation;
}
inline bool operator!=(GroupIdentity const& left, GroupIdentity const& right)
{
    return !(left == right);
}

struct MembershipGeneration
{
    std::uint64_t value = 0;

    bool IsValid() const { return value != 0; }
    bool TryAdvance()
    {
        if (value == std::numeric_limits<std::uint64_t>::max())
            return false;
        ++value;
        return true;
    }
};
inline bool operator==(MembershipGeneration left, MembershipGeneration right)
{
    return left.value == right.value;
}
inline bool operator!=(MembershipGeneration left, MembershipGeneration right)
{
    return !(left == right);
}

struct ObservationEpoch
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(ObservationEpoch left, ObservationEpoch right)
{
    return left.value == right.value;
}
inline bool operator!=(ObservationEpoch left, ObservationEpoch right)
{
    return !(left == right);
}

struct EncounterIdentity
{
    GroupIdentity group;
    std::uint64_t encounterId = 0;
    std::uint64_t generation = 0;

    bool IsValid() const
    {
        return group.IsValid() && encounterId != 0 && generation != 0;
    }
};
inline bool operator==(EncounterIdentity const& left,
                       EncounterIdentity const& right)
{
    return left.group == right.group &&
        left.encounterId == right.encounterId &&
        left.generation == right.generation;
}
inline bool operator!=(EncounterIdentity const& left,
                       EncounterIdentity const& right)
{
    return !(left == right);
}

struct AssignmentId
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(AssignmentId left, AssignmentId right)
{
    return left.value == right.value;
}
inline bool operator!=(AssignmentId left, AssignmentId right)
{
    return !(left == right);
}

struct AssignmentGeneration
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
};
inline bool operator==(AssignmentGeneration left, AssignmentGeneration right)
{
    return left.value == right.value;
}
inline bool operator!=(AssignmentGeneration left, AssignmentGeneration right)
{
    return !(left == right);
}

enum class ObservationCompleteness : std::uint8_t
{
    Unknown,
    Partial,
    Complete
};

inline bool IsValidObservationCompleteness(ObservationCompleteness completeness)
{
    return completeness == ObservationCompleteness::Unknown ||
        completeness == ObservationCompleteness::Partial ||
        completeness == ObservationCompleteness::Complete;
}

inline bool CanTreatMissingAsAbsent(ObservationCompleteness completeness)
{
    return completeness == ObservationCompleteness::Complete;
}

// Core's uint32 millisecond clock wraps. A sample is not older when it is
// equal to, or less than half the serial-number space ahead of, the previous
// sample. Publishers must keep observation delay below 2^31 milliseconds.
inline bool ObservationSampleIsNotOlder(std::uint32_t sampleAtMs,
                                         std::uint32_t previousSampleAtMs)
{
    return static_cast<std::uint32_t>(sampleAtMs - previousSampleAtMs) <
        0x80000000u;
}

struct GroupObservationStamp
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch epoch;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    std::uint32_t sampledAtMs = 0;

    bool IsValid() const
    {
        return group.IsValid() && membership.IsValid() && epoch.IsValid() &&
            IsValidObservationCompleteness(completeness);
    }
};

enum class ObservationApplyResult : std::uint8_t
{
    Accepted,
    Duplicate,
    InvalidIdentity,
    WrongGroup,
    StaleMembership,
    OutOfOrderEpoch,
    StaleSampleTime,
    InvalidCompleteness
};

// This cursor orders publications for one Group identity. A newer membership
// generation starts a new epoch sequence; a missing/partial sample is still
// recorded as incomplete, never reinterpreted as an empty roster.
struct GroupObservationCursor
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch epoch;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    std::uint32_t sampledAtMs = 0;
    bool initialized = false;
};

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

// A MemberBindingGeneration identifies one live actor/session binding for
// a stable roster GUID. It advances on reconnect, AI/session rebind or Map
// transfer when a new actor binding supersedes the previous one.
struct MemberBindingGeneration
{
    std::uint64_t value = 0;
    bool IsValid() const { return value != 0; }
    bool TryAdvance()
    {
        if (value == std::numeric_limits<std::uint64_t>::max())
            return false;
        ++value;
        return true;
    }
};
inline bool operator==(MemberBindingGeneration left, MemberBindingGeneration right)
{ return left.value == right.value; }
inline bool operator!=(MemberBindingGeneration left, MemberBindingGeneration right)
{ return !(left == right); }

struct MemberBindingCursor
{
    Guid memberGuid = 0;
    MemberBindingGeneration generation;
    bool initialized = false;
};

enum class MemberBindingApplyResult : std::uint8_t
{
    Initialized, Rebound, WrongMember, InvalidMember, GenerationExhausted
};

// Called only when the World-side session/AI/Map binding registry observes a
// new binding for this stable roster GUID. The GUID is never itself a binding.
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

enum class GroupRosterType : std::uint8_t { Unknown, Party, Raid };
enum class GroupParticipantKind : std::uint8_t { Unknown, Human, Bot };
enum class GroupParticipantProvenance : std::uint8_t
{
    Unknown,
    LiveWorldSession,
    PlayerBotRegistry,
    CharacterCache
};

// Authoritative Core Group metadata only. No online/map/position/health fields
// appear here, so offline and out-of-shard members remain part of the roster.
struct GroupRosterMember
{
    Guid guid = 0;
    std::string name;
    std::uint8_t subgroup = 0;
    bool assistant = false;
    GroupParticipantKind participantKind = GroupParticipantKind::Unknown;
    GroupParticipantProvenance participantProvenance =
        GroupParticipantProvenance::Unknown;

    bool IsValid(GroupRosterType rosterType) const
    {
        if (!guid || subgroup >= 8)
            return false;
        if (rosterType == GroupRosterType::Party && subgroup != 0)
            return false;

        bool const validKind =
            participantKind == GroupParticipantKind::Unknown ||
            participantKind == GroupParticipantKind::Human ||
            participantKind == GroupParticipantKind::Bot;
        bool const validProvenance =
            participantProvenance == GroupParticipantProvenance::Unknown ||
            participantProvenance == GroupParticipantProvenance::LiveWorldSession ||
            participantProvenance == GroupParticipantProvenance::PlayerBotRegistry ||
            participantProvenance == GroupParticipantProvenance::CharacterCache;
        if (!validKind || !validProvenance)
            return false;
        if (participantKind == GroupParticipantKind::Unknown)
            return participantProvenance == GroupParticipantProvenance::Unknown;
        if (participantKind == GroupParticipantKind::Human)
            return participantProvenance == GroupParticipantProvenance::LiveWorldSession ||
                participantProvenance == GroupParticipantProvenance::CharacterCache;
        return participantProvenance == GroupParticipantProvenance::LiveWorldSession ||
            participantProvenance == GroupParticipantProvenance::PlayerBotRegistry;
    }
};

inline bool GroupRosterMemberGuidLess(
    GroupRosterMember const& left, GroupRosterMember const& right)
{ return left.guid < right.guid; }

struct GroupRosterObservation
{
    GroupIdentity group;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    GroupRosterType rosterType = GroupRosterType::Unknown;
    std::vector<GroupRosterMember> members;
};

enum class GroupRosterApplyResult : std::uint8_t
{
    AcceptedComplete,
    AcceptedIncomplete,
    Duplicate,
    InvalidIdentity,
    WrongGroup,
    OutOfOrderEpoch,
    StaleSampleTime,
    InvalidCompleteness,
    InvalidRosterType,
    EmptyRoster,
    TooManyMembers,
    PartyRosterTooLarge,
    InvalidMember,
    DuplicateMember,
    MembershipGenerationExhausted
};

struct GroupRosterCursor
{
    GroupIdentity group;
    MembershipGeneration membership;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    GroupRosterType rosterType = GroupRosterType::Unknown;
    std::vector<GroupRosterMember> members; // Last authoritative Complete roster.
    bool initialized = false;
    bool hasCompleteRoster = false;
};

inline bool IsValidGroupRosterType(GroupRosterType rosterType)
{
    return rosterType == GroupRosterType::Unknown ||
        rosterType == GroupRosterType::Party ||
        rosterType == GroupRosterType::Raid;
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

enum class AssignmentState : std::uint8_t
{
    Proposed,
    Assigned,
    Transferred,
    InFlight,
    Satisfied,
    Rejected,
    Failed,
    Interrupted,
    Expired,
    Cancelled
};

inline bool IsValidAssignmentState(AssignmentState state)
{
    return state == AssignmentState::Proposed ||
        state == AssignmentState::Assigned ||
        state == AssignmentState::Transferred ||
        state == AssignmentState::InFlight ||
        state == AssignmentState::Satisfied ||
        state == AssignmentState::Rejected ||
        state == AssignmentState::Failed ||
        state == AssignmentState::Interrupted ||
        state == AssignmentState::Expired ||
        state == AssignmentState::Cancelled;
}

enum class AssignmentEventKind : std::uint8_t
{
    Assign,
    Start,
    Succeed,
    Reject,
    Fail,
    Interrupt,
    Expire,
    Cancel,
    Transfer
};

enum class AssignmentApplyResult : std::uint8_t
{
    Applied,
    Duplicate,
    InvalidIdentity,
    WrongGroup,
    StaleMembership,
    StaleEncounter,
    StaleAssignmentId,
    StaleAssignmentGeneration,
    MissingOwner,
    WrongOwner,
    IllegalTransition,
    NotExpired,
    GenerationExhausted,
    InvalidState,
    InvalidNewOwner
};

struct AssignmentRecord
{
    GroupIdentity group;
    MembershipGeneration membership;
    bool hasEncounter = false;
    EncounterIdentity encounter;
    AssignmentId id;
    AssignmentGeneration generation;
    ObservationEpoch sourceObservationEpoch;
    Guid ownerGuid = 0;
    AssignmentState state = AssignmentState::Proposed;
    bool hasExpiry = false;
    std::uint32_t expiresAtMs = 0;

    bool IsValid() const
    {
        return group.IsValid() && membership.IsValid() && id.IsValid() &&
            generation.IsValid() && sourceObservationEpoch.IsValid() &&
            IsValidAssignmentState(state) &&
            (!hasEncounter || (encounter.IsValid() && encounter.group == group));
    }
};

struct AssignmentEvent
{
    AssignmentEventKind kind = AssignmentEventKind::Assign;
    GroupIdentity group;
    MembershipGeneration membership;
    bool hasEncounter = false;
    EncounterIdentity encounter;
    AssignmentId id;
    AssignmentGeneration generation;
    // actorGuid is the current owner for owner-originated events. Zero
    // represents the global authority for Assign/Reject/Expire/Cancel.
    Guid actorGuid = 0;
    Guid newOwnerGuid = 0;
    std::uint32_t nowMs = 0;
};

inline bool InitializeAssignmentProposal(
    AssignmentRecord& record, GroupIdentity const& group,
    MembershipGeneration membership, bool hasEncounter,
    EncounterIdentity const& encounter, AssignmentId id,
    AssignmentGeneration generation, ObservationEpoch sourceObservationEpoch,
    bool hasExpiry, std::uint32_t expiresAtMs)
{
    if (!group.IsValid() || !membership.IsValid() || !id.IsValid() ||
        !generation.IsValid() || !sourceObservationEpoch.IsValid())
        return false;
    if (hasEncounter &&
        (!encounter.IsValid() || encounter.group != group))
        return false;

    AssignmentRecord proposal;
    proposal.group = group;
    proposal.membership = membership;
    proposal.hasEncounter = hasEncounter;
    if (hasEncounter)
        proposal.encounter = encounter;
    proposal.id = id;
    proposal.generation = generation;
    proposal.sourceObservationEpoch = sourceObservationEpoch;
    proposal.state = AssignmentState::Proposed;
    proposal.hasExpiry = hasExpiry;
    proposal.expiresAtMs = expiresAtMs;
    record = proposal;
    return true;
}

inline bool IsActiveAssignmentState(AssignmentState state)
{
    return state == AssignmentState::Proposed ||
        state == AssignmentState::Assigned ||
        state == AssignmentState::Transferred ||
        state == AssignmentState::InFlight;
}

inline bool IsTerminalAssignmentState(AssignmentState state)
{
    return !IsActiveAssignmentState(state);
}

// Millisecond clocks are uint32_t Core timers. Use half-range serial arithmetic
// so a short deadline remains correct across the 32-bit timer wrap boundary.
inline bool AssignmentDeadlineReached(std::uint32_t nowMs,
                                      std::uint32_t deadlineMs)
{
    return static_cast<std::uint32_t>(nowMs - deadlineMs) <
        0x80000000u;
}

inline AssignmentApplyResult ApplyAssignmentEvent(
    AssignmentRecord& record, AssignmentEvent const& event)
{
    if (!record.IsValid())
        return AssignmentApplyResult::InvalidState;
    if (!event.group.IsValid() || !event.membership.IsValid() ||
        !event.id.IsValid() || !event.generation.IsValid())
        return AssignmentApplyResult::InvalidIdentity;

    if (event.group != record.group)
        return AssignmentApplyResult::WrongGroup;
    if (event.membership != record.membership)
        return AssignmentApplyResult::StaleMembership;
    if (event.hasEncounter != record.hasEncounter ||
        (record.hasEncounter && event.encounter != record.encounter))
        return AssignmentApplyResult::StaleEncounter;
    if (event.id != record.id)
        return AssignmentApplyResult::StaleAssignmentId;
    if (event.generation != record.generation)
        return AssignmentApplyResult::StaleAssignmentGeneration;

    bool const ownerMatches = record.ownerGuid != 0 &&
        event.actorGuid == record.ownerGuid;
    bool const authorityActor = event.actorGuid == 0;
    if (static_cast<std::uint8_t>(event.kind) >
        static_cast<std::uint8_t>(AssignmentEventKind::Transfer))
        return AssignmentApplyResult::IllegalTransition;

    // Exact replay of terminal facts is harmless and does not mutate state.
    if ((event.kind == AssignmentEventKind::Succeed &&
         record.state == AssignmentState::Satisfied && ownerMatches) ||
        (event.kind == AssignmentEventKind::Reject &&
         record.state == AssignmentState::Rejected && authorityActor) ||
        (event.kind == AssignmentEventKind::Fail &&
         record.state == AssignmentState::Failed && ownerMatches) ||
        (event.kind == AssignmentEventKind::Interrupt &&
         record.state == AssignmentState::Interrupted && ownerMatches) ||
        (event.kind == AssignmentEventKind::Expire &&
         record.state == AssignmentState::Expired && authorityActor) ||
        (event.kind == AssignmentEventKind::Cancel &&
         record.state == AssignmentState::Cancelled && authorityActor))
        return AssignmentApplyResult::Duplicate;

    switch (event.kind)
    {
        case AssignmentEventKind::Assign:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (record.state == AssignmentState::Assigned &&
                record.ownerGuid != 0 &&
                record.ownerGuid == event.newOwnerGuid)
                return AssignmentApplyResult::Duplicate;
            if (record.state != AssignmentState::Proposed)
                return AssignmentApplyResult::IllegalTransition;
            if (event.newOwnerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            record.ownerGuid = event.newOwnerGuid;
            record.state = AssignmentState::Assigned;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Start:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state == AssignmentState::InFlight)
                return AssignmentApplyResult::Duplicate;
            if (record.state != AssignmentState::Assigned &&
                record.state != AssignmentState::Transferred)
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::InFlight;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Succeed:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Satisfied;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Reject:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (record.state != AssignmentState::Proposed)
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Rejected;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Fail:
        case AssignmentEventKind::Interrupt:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state != AssignmentState::Assigned &&
                record.state != AssignmentState::Transferred &&
                record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            record.state = event.kind == AssignmentEventKind::Fail
                ? AssignmentState::Failed : AssignmentState::Interrupted;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Expire:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            if (!record.hasExpiry ||
                !AssignmentDeadlineReached(event.nowMs, record.expiresAtMs))
                return AssignmentApplyResult::NotExpired;
            record.state = AssignmentState::Expired;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Cancel:
            // Shared ownership is released only by the Group/Raid authority.
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Cancelled;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Transfer:
            // Only the one Group/Raid authority may transfer shared ownership.
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            if (event.newOwnerGuid == 0 ||
                event.newOwnerGuid == record.ownerGuid)
                return AssignmentApplyResult::InvalidNewOwner;
            if (record.generation.value ==
                std::numeric_limits<std::uint64_t>::max())
                return AssignmentApplyResult::GenerationExhausted;
            ++record.generation.value;
            record.ownerGuid = event.newOwnerGuid;
            // The new owner has the live generation immediately; the explicit
            // Transferred state requires it to acknowledge execution via Start.
            record.state = AssignmentState::Transferred;
            return AssignmentApplyResult::Applied;
    }

    return AssignmentApplyResult::IllegalTransition;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
