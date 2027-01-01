#ifndef MANGOS_PARTYBOT_GROUP_RAID_SOURCE_OBSERVATION_TYPES_H
#define MANGOS_PARTYBOT_GROUP_RAID_SOURCE_OBSERVATION_TYPES_H

#include "GroupRaidIdentityTypes.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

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
    MemberFieldClassIdentity = MemberFieldHealerIdentity,
    MemberFieldInFlightHeal = 1u << 6,
    MemberFieldIncomingHealCredit = 1u << 7,
    MemberFieldHealSpellProfiles = 1u << 8,
    MemberFieldAuras = 1u << 9,
    MemberFieldEncounterCapabilities = 1u << 10
};
inline std::uint32_t KnownMemberObservationFieldMask()
{
    return MemberFieldHealthResources | MemberFieldPosition |
        MemberFieldCombat | MemberFieldTarget | MemberFieldCurrentSpell |
        MemberFieldHealerIdentity | MemberFieldInFlightHeal |
        MemberFieldIncomingHealCredit | MemberFieldHealSpellProfiles |
        MemberFieldAuras | MemberFieldEncounterCapabilities;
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

// Detached scalar Aura identity/effect data. This deliberately contains no
// Core Aura/Spell pointers. Multiple applications of one spell are distinct
// only when their caster GUIDs differ.
struct MapMemberAuraObservation
{
    std::uint32_t spellId = 0;
    Guid casterGuid = 0;
    std::uint8_t stackCount = 0;
    bool stackCountKnown = false;
    std::uint32_t remainingMs = 0;
    bool remainingTimeKnown = false;

    bool IsValid() const
    {
        return spellId != 0 &&
            (stackCountKnown ? stackCount != 0 : stackCount == 0) &&
            (remainingTimeKnown || remainingMs == 0);
    }
};
static std::size_t const MaxMapMemberAuras = 128u;
static std::size_t const MaxMapMemberEncounterSpellIds = 128u;

// Positive-only detached view of the current CombatBotBaseAI role and its
// selected spell repertoire. This is not a copy of the Player spellbook.
// Partial spell lists may prove presence but never prove absence.
struct MapMemberEncounterCapabilities
{
    std::uint32_t roleMask = 0;
    ObservationCompleteness roleCompleteness = ObservationCompleteness::Unknown;
    std::vector<std::uint32_t> knownSpellIds;
    ObservationCompleteness spellCompleteness = ObservationCompleteness::Unknown;
    bool IsEmpty() const
    {
        return !roleMask && roleCompleteness == ObservationCompleteness::Unknown &&
            knownSpellIds.empty() && spellCompleteness == ObservationCompleteness::Unknown;
    }
    bool IsValid() const
    {
        if (!IsValidObservationCompleteness(roleCompleteness) ||
            !IsValidObservationCompleteness(spellCompleteness) ||
            (roleMask & ~KnownGroupRaidEncounterRoleMask()) ||
            (roleCompleteness == ObservationCompleteness::Unknown && roleMask) ||
            (spellCompleteness == ObservationCompleteness::Unknown && !knownSpellIds.empty()) ||
            knownSpellIds.size() > MaxMapMemberEncounterSpellIds)
            return false;
        for (std::size_t i = 0; i < knownSpellIds.size(); ++i)
            if (!knownSpellIds[i] || (i && knownSpellIds[i - 1] >= knownSpellIds[i]))
                return false;
        return true;
    }
};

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
    MapMemberEncounterCapabilities encounterCapabilities;
    std::vector<MapMemberAuraObservation> auras;
    ObservationCompleteness auraCompleteness = ObservationCompleteness::Unknown;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float orientation = 0.0f;
    Guid victimGuid = 0;
    std::uint32_t currentSpellId = 0;
    std::uint32_t currentSpellState = 0;
    bool alive = false;
    bool inCombat = false;

    // Absence is authoritative only for a Complete Aura list. Partial lists
    // retain positive observations but must never prove that an Aura is absent.
    bool HasCompleteAuraList() const
    {
        return (validFields & MemberFieldAuras) &&
            auraCompleteness == ObservationCompleteness::Complete;
    }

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
        bool const hasEncounterCapabilitiesField =
            (validFields & MemberFieldEncounterCapabilities) != 0;
        if (!hasEncounterCapabilitiesField && !encounterCapabilities.IsEmpty())
            return false;
        if (hasEncounterCapabilitiesField && !encounterCapabilities.IsValid())
            return false;
        bool const hasAuraField = (validFields & MemberFieldAuras) != 0;
        if (!hasAuraField)
        {
            if (!auras.empty() ||
                auraCompleteness != ObservationCompleteness::Unknown)
                return false;
        }
        else
        {
            if (auraCompleteness != ObservationCompleteness::Partial &&
                auraCompleteness != ObservationCompleteness::Complete)
                return false;
            if (auras.size() > MaxMapMemberAuras)
                return false;
            for (std::size_t i = 0; i < auras.size(); ++i)
            {
                if (!auras[i].IsValid())
                    return false;
                for (std::size_t j = 0; j < i; ++j)
                    if (auras[j].spellId == auras[i].spellId &&
                        auras[j].casterGuid == auras[i].casterGuid)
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

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
