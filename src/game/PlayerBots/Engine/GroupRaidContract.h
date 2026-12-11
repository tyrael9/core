#ifndef MANGOS_PARTYBOT_GROUP_RAID_CONTRACT_H
#define MANGOS_PARTYBOT_GROUP_RAID_CONTRACT_H

#include "DecisionTypes.h"
#include <algorithm>
#include <cmath>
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

// One Map object/instance lifetime. The generation distinguishes a newly
// created Map object that reuses the same (mapId, instanceId) pair.
struct MapPartitionIdentity
{
    std::uint32_t mapId = 0;
    std::uint32_t instanceId = 0;
    std::uint64_t lifetimeGeneration = 0;

    bool IsValid() const { return lifetimeGeneration != 0; }
};
inline bool operator==(MapPartitionIdentity const& left,
                       MapPartitionIdentity const& right)
{
    return left.mapId == right.mapId &&
        left.instanceId == right.instanceId &&
        left.lifetimeGeneration == right.lifetimeGeneration;
}
inline bool operator!=(MapPartitionIdentity const& left,
                       MapPartitionIdentity const& right)
{ return !(left == right); }

enum MemberObservationField : std::uint32_t
{
    MemberFieldHealthResources = 1u << 0,
    MemberFieldPosition = 1u << 1,
    MemberFieldCombat = 1u << 2,
    MemberFieldTarget = 1u << 3,
    MemberFieldCurrentSpell = 1u << 4,
    MemberFieldHealerIdentity = 1u << 5,
    MemberFieldInFlightHeal = 1u << 6,
    MemberFieldIncomingHealCredit = 1u << 7,
    MemberFieldHealSpellProfiles = 1u << 8
};
inline std::uint32_t KnownMemberObservationFieldMask()
{
    return MemberFieldHealthResources | MemberFieldPosition |
        MemberFieldCombat | MemberFieldTarget | MemberFieldCurrentSpell |
        MemberFieldHealerIdentity | MemberFieldInFlightHeal |
        MemberFieldIncomingHealCredit | MemberFieldHealSpellProfiles;
}

// Small scalar copy of a class-allowlisted direct-heal spell. The Core
// SpellEntry pointer never leaves the owning Map thread.
struct MapMemberDirectHealSpellProfile
{
    std::uint32_t spellId = 0;
    std::uint32_t baseHealing = 0;
    std::uint32_t manaCost = 0;
    std::uint32_t castTimeMs = 0;
    bool supportedSingleTargetDirect = false;

    bool IsValid() const { return spellId != 0 && baseHealing != 0; }
};
static std::uint32_t const MaxMemberDirectHealSpellProfiles = 32u;

// Values copied on the owning Map thread only. Fields are independently
// optional; consumers must inspect validFields before using a family.
struct MapMemberObservation
{
    Guid memberGuid = 0;
    MemberBindingGeneration bindingGeneration;
    std::uint32_t validFields = 0;

    std::uint32_t health = 0;
    std::uint32_t maxHealth = 0;
    std::uint32_t power = 0;
    std::uint32_t maxPower = 0;
    std::uint8_t classId = 0;
    bool isHealerBot = false;
    Guid inFlightHealTargetGuid = 0;
    std::uint32_t inFlightHealSpellId = 0;
    std::uint32_t inFlightHealAmount = 0;
    std::uint32_t inFlightHealRemainingCastMs = 0;
    std::uint64_t inFlightHealActionId = 0;
    bool inFlightHealEngineAction = false;
    std::uint32_t periodicHealRemainingAmount = 0;
    std::uint32_t allSchoolAbsorbRemainingAmount = 0;
    std::vector<MapMemberDirectHealSpellProfile> directHealSpellProfiles;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float orientation = 0.0f;
    Guid victimGuid = 0;
    std::uint32_t currentSpellId = 0;
    std::uint32_t currentSpellState = 0;
    bool alive = false;
    bool inCombat = false;

    bool IsValid() const
    {
        if (!memberGuid || !bindingGeneration.IsValid() ||
            !validFields || (validFields & ~KnownMemberObservationFieldMask()))
            return false;
        if ((validFields & MemberFieldHealthResources) &&
            (!maxHealth || health > maxHealth))
            return false;
        if ((validFields & MemberFieldPosition) &&
            (!std::isfinite(x) || !std::isfinite(y) ||
             !std::isfinite(z) || !std::isfinite(orientation)))
            return false;
        // Class identity is useful when known, but it is not required for
        // every Group member. Only a member advertised as a healer Bot must
        // carry a class value; old Core Map fixtures and unknown-class humans
        // remain valid non-healer observations.
        if ((validFields & MemberFieldHealerIdentity) && isHealerBot && !classId)
            return false;
        if ((validFields & MemberFieldInFlightHeal) &&
            inFlightHealAmount && (!inFlightHealTargetGuid || !inFlightHealSpellId))
            return false;
        if ((validFields & MemberFieldInFlightHeal) && inFlightHealEngineAction &&
            (!inFlightHealActionId || !inFlightHealTargetGuid || !inFlightHealSpellId))
            return false;
        if (validFields & MemberFieldHealSpellProfiles)
        {
            if (directHealSpellProfiles.size() > MaxMemberDirectHealSpellProfiles ||
                (!directHealSpellProfiles.empty() && !isHealerBot))
                return false;
            for (std::size_t i = 0; i < directHealSpellProfiles.size(); ++i)
            {
                if (!directHealSpellProfiles[i].IsValid())
                    return false;
                for (std::size_t j = 0; j < i; ++j)
                    if (directHealSpellProfiles[j].spellId ==
                        directHealSpellProfiles[i].spellId)
                        return false;
            }
        }
        return true;
    }
};

struct MapMemberPartitionObservation
{
    GroupIdentity group;
    MembershipGeneration membership;
    MapPartitionIdentity partition;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    std::vector<MapMemberObservation> members;
};

enum class MapMemberPartitionApplyResult : std::uint8_t
{
    AcceptedComplete,
    AcceptedIncomplete,
    InvalidIdentity,
    WrongGroup,
    WrongPartition,
    StaleMembership,
    OutOfOrderEpoch,
    Duplicate,
    StaleSampleTime,
    InvalidCompleteness,
    InvalidMember,
    DuplicateMember,
    StaleBinding
};

// One cursor per (GroupIdentity, MapPartitionIdentity). A partial publication
// advances freshness but retains the last complete partition only while the
// MembershipGeneration is unchanged. A roster generation change invalidates
// old rows immediately; an empty Complete partition is a valid local result.
struct MapMemberPartitionCursor
{
    GroupIdentity group;
    MembershipGeneration membership;
    MapPartitionIdentity partition;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    std::vector<MapMemberObservation> members;
    bool initialized = false;
    bool hasCompleteObservation = false;
};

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
    Transfer,
    RenewLease,
    // Bind one genuine Core-dispatched action to the addressed InFlight row.
    BindAction,
    // Core action terminals are nested execution facts. They do not complete
    // the longer-lived Group/Raid responsibility or release its global slot.
    CoreActionSucceeded,
    CoreActionFailed,
    CoreActionInterrupted,
    CoreActionRejected
};

enum class CoreActionOutcome : std::uint8_t
{
    None,
    Succeeded,
    Failed,
    Interrupted,
    Rejected
};

inline bool IsValidCoreActionOutcome(CoreActionOutcome outcome)
{
    return outcome == CoreActionOutcome::None ||
        outcome == CoreActionOutcome::Succeeded ||
        outcome == CoreActionOutcome::Failed ||
        outcome == CoreActionOutcome::Interrupted ||
        outcome == CoreActionOutcome::Rejected;
}

inline CoreActionOutcome CoreActionOutcomeForEvent(AssignmentEventKind kind)
{
    switch (kind)
    {
        case AssignmentEventKind::CoreActionSucceeded:
            return CoreActionOutcome::Succeeded;
        case AssignmentEventKind::CoreActionFailed:
            return CoreActionOutcome::Failed;
        case AssignmentEventKind::CoreActionInterrupted:
            return CoreActionOutcome::Interrupted;
        case AssignmentEventKind::CoreActionRejected:
            return CoreActionOutcome::Rejected;
        default:
            return CoreActionOutcome::None;
    }
}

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
    InvalidNewOwner,
    InvalidLease,
    StaleLease,
    WrongAction
};

// Candidate and renewal leases are deliberately short. Renewal must be
// owner-originated, keep the same assignment generation, and extend no farther
// than this bound beyond the owner's current Core tick.
static const std::uint32_t MaxAssignmentLeaseDurationMs = 5000u;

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
    // One optional genuine Core action may be bound to this InFlight assignment.
    std::uint64_t executionActionId = 0;
    Guid executionTargetGuid = 0;
    std::uint32_t executionSpellId = 0;
    // The most recent nested Core action result is retained for exact replay
    // protection while the responsibility itself remains InFlight.
    std::uint64_t lastCoreActionId = 0;
    Guid lastCoreActionTargetGuid = 0;
    std::uint32_t lastCoreActionSpellId = 0;
    CoreActionOutcome lastCoreActionOutcome = CoreActionOutcome::None;
    AssignmentState state = AssignmentState::Proposed;
    bool hasExpiry = false;
    std::uint32_t expiresAtMs = 0;

    bool IsValid() const
    {
        return group.IsValid() && membership.IsValid() && id.IsValid() &&
            generation.IsValid() && sourceObservationEpoch.IsValid() &&
            IsValidAssignmentState(state) &&
            ((executionActionId == 0 && !executionTargetGuid && !executionSpellId) ||
             (executionActionId != 0 && executionTargetGuid && executionSpellId)) &&
            ((lastCoreActionId == 0 && !lastCoreActionTargetGuid &&
              !lastCoreActionSpellId && lastCoreActionOutcome == CoreActionOutcome::None) ||
             (lastCoreActionId != 0 && lastCoreActionTargetGuid &&
              lastCoreActionSpellId && lastCoreActionOutcome != CoreActionOutcome::None)) &&
            IsValidCoreActionOutcome(lastCoreActionOutcome) &&
            (!executionActionId || executionActionId != lastCoreActionId) &&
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
    // Owner-originated events carry both the stable owner GUID and the exact
    // actor/session binding that produced the event. Zero actorGuid denotes
    // the global authority and must be paired with an invalid actorBinding.
    Guid actorGuid = 0;
    MemberBindingGeneration actorBinding;
    Guid newOwnerGuid = 0;
    // Exact Core Spell identity for BindAction and its terminal outcome.
    std::uint64_t actionId = 0;
    Guid actionTargetGuid = 0;
    std::uint32_t actionSpellId = 0;
    std::uint32_t nowMs = 0;
    std::uint32_t leaseUntilMs = 0;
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
        static_cast<std::uint8_t>(AssignmentEventKind::CoreActionRejected))
        return AssignmentApplyResult::IllegalTransition;

    // Core action results are nested under the longer-lived assignment. Keep
    // the last exact terminal so replay remains idempotent after the active
    // action binding is cleared and a successor action may be dispatched.
    bool const hasCoreActionTerminal =
        CoreActionOutcomeForEvent(event.kind) != CoreActionOutcome::None;
    bool const exactCurrentActionIdentity = record.executionActionId
        ? event.actionId == record.executionActionId &&
          event.actionTargetGuid == record.executionTargetGuid &&
          event.actionSpellId == record.executionSpellId
        : !event.actionId && !event.actionTargetGuid && !event.actionSpellId;
    bool const exactLastActionIdentity = record.lastCoreActionId &&
        event.actionId == record.lastCoreActionId &&
        event.actionTargetGuid == record.lastCoreActionTargetGuid &&
        event.actionSpellId == record.lastCoreActionSpellId;
    if (hasCoreActionTerminal && exactLastActionIdentity &&
        CoreActionOutcomeForEvent(event.kind) == record.lastCoreActionOutcome)
        return AssignmentApplyResult::Duplicate;
    if (event.kind == AssignmentEventKind::BindAction &&
        record.state == AssignmentState::InFlight && ownerMatches &&
        record.executionActionId && exactCurrentActionIdentity)
        return AssignmentApplyResult::Duplicate;
    if ((event.kind == AssignmentEventKind::Succeed &&
         record.state == AssignmentState::Satisfied && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Reject &&
         record.state == AssignmentState::Rejected &&
         (ownerMatches || authorityActor) && exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Fail &&
         record.state == AssignmentState::Failed && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Interrupt &&
         record.state == AssignmentState::Interrupted && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Expire &&
         record.state == AssignmentState::Expired && authorityActor) ||
        (event.kind == AssignmentEventKind::Cancel &&
         record.state == AssignmentState::Cancelled && authorityActor))
        return AssignmentApplyResult::Duplicate;

    bool const isOwnerTerminal =
        event.kind == AssignmentEventKind::Succeed ||
        event.kind == AssignmentEventKind::Reject ||
        event.kind == AssignmentEventKind::Fail ||
        event.kind == AssignmentEventKind::Interrupt;
    // Assignment-level terminal events must be actionless. A Core Spell
    // terminal is recorded through the nested CoreAction* event kinds above;
    // it cannot directly satisfy/fail the longer-lived responsibility.
    if (isOwnerTerminal && (record.executionActionId || event.actionId ||
        event.actionTargetGuid || event.actionSpellId))
        return AssignmentApplyResult::WrongAction;
    if (hasCoreActionTerminal && !exactCurrentActionIdentity)
        return AssignmentApplyResult::WrongAction;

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
            // The authority may reject a proposal before assignment. Once
            // addressed, only the exact owner may reject work it cannot safely
            // perform; another Bot cannot release the shared slot.
            if (authorityActor)
            {
                if (record.state == AssignmentState::Rejected)
                    return AssignmentApplyResult::Duplicate;
                if (record.state != AssignmentState::Proposed)
                    return AssignmentApplyResult::IllegalTransition;
            }
            else
            {
                if (!ownerMatches)
                    return AssignmentApplyResult::WrongOwner;
                if (record.state != AssignmentState::Assigned &&
                    record.state != AssignmentState::Transferred &&
                    record.state != AssignmentState::InFlight)
                    return AssignmentApplyResult::IllegalTransition;
            }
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
            // Action correlation belongs to the predecessor generation and
            // must not block a successor owner from binding its own Core action.
            record.executionActionId = 0;
            record.executionTargetGuid = 0;
            record.executionSpellId = 0;
            record.lastCoreActionId = 0;
            record.lastCoreActionTargetGuid = 0;
            record.lastCoreActionSpellId = 0;
            record.lastCoreActionOutcome = CoreActionOutcome::None;
            // The new owner has the live generation immediately; the explicit
            // Transferred state requires it to acknowledge execution via Start.
            record.state = AssignmentState::Transferred;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::RenewLease:
        {
            // Renewals are heartbeats, not new work: keep the same assignment
            // generation and require a strictly later, bounded deadline.
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight || !record.hasExpiry)
                return AssignmentApplyResult::IllegalTransition;
            if (AssignmentDeadlineReached(event.nowMs, record.expiresAtMs))
                return AssignmentApplyResult::StaleLease;

            std::uint32_t const requestedDuration =
                static_cast<std::uint32_t>(event.leaseUntilMs - event.nowMs);
            if (!requestedDuration ||
                requestedDuration > MaxAssignmentLeaseDurationMs)
                return AssignmentApplyResult::InvalidLease;

            std::uint32_t const currentRemaining =
                static_cast<std::uint32_t>(record.expiresAtMs - event.nowMs);
            if (requestedDuration == currentRemaining)
                return AssignmentApplyResult::Duplicate;
            if (requestedDuration < currentRemaining)
                return AssignmentApplyResult::StaleLease;

            record.expiresAtMs = event.leaseUntilMs;
            return AssignmentApplyResult::Applied;
        }

        case AssignmentEventKind::BindAction:
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            if (!event.actionId || !event.actionTargetGuid || !event.actionSpellId ||
                record.executionActionId ||
                event.actionId == record.lastCoreActionId)
                return AssignmentApplyResult::WrongAction;
            record.executionActionId = event.actionId;
            record.executionTargetGuid = event.actionTargetGuid;
            record.executionSpellId = event.actionSpellId;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::CoreActionSucceeded:
        case AssignmentEventKind::CoreActionFailed:
        case AssignmentEventKind::CoreActionInterrupted:
        case AssignmentEventKind::CoreActionRejected:
        {
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight ||
                !record.executionActionId || !exactCurrentActionIdentity)
                return AssignmentApplyResult::WrongAction;
            record.lastCoreActionId = record.executionActionId;
            record.lastCoreActionTargetGuid = record.executionTargetGuid;
            record.lastCoreActionSpellId = record.executionSpellId;
            record.lastCoreActionOutcome = CoreActionOutcomeForEvent(event.kind);
            // Clear only the completed action binding. The Group/Raid
            // responsibility remains InFlight and retains its global slot.
            record.executionActionId = 0;
            record.executionTargetGuid = 0;
            record.executionSpellId = 0;
            return AssignmentApplyResult::Applied;
        }
    }

    return AssignmentApplyResult::IllegalTransition;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
