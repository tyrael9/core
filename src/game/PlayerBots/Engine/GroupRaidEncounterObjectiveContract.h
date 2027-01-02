#ifndef MANGOS_PARTYBOT_GROUP_RAID_ENCOUNTER_OBJECTIVE_CONTRACT_H
#define MANGOS_PARTYBOT_GROUP_RAID_ENCOUNTER_OBJECTIVE_CONTRACT_H

#include "GroupRaidIdentityTypes.h"
#include "GroupRaidMapPartitionIdentity.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

// The Group/Raid roster is bounded at 40. An objective may reserve fewer than
// its maximum capacity, but it may never exceed the whole-group cardinality.
static std::size_t const MaxEncounterObjectiveActors = 40u;
static std::size_t const MaxEncounterObjectiveRequiredSpellIds = 8u;
static std::size_t const MaxEncounterObjectivesPerGroup = 40u;

enum class EncounterObjectiveAssignmentKind : std::uint8_t
{
    EncounterMechanic = 0,
    WorldInteraction
};

// Content Providers own the meaning of objectiveId. generation changes when
// the same logical objective is reactivated or its contract is replaced.
// EncounterIdentity already includes the single Group generation; no Map or
// subgroup is part of this global objective key.
struct EncounterObjectiveIdentity
{
    EncounterIdentity encounter;
    std::uint32_t objectiveId = 0;
    std::uint64_t generation = 0;

    bool IsValid() const
    {
        return encounter.IsValid() && objectiveId != 0 && generation != 0;
    }

    bool IsEmpty() const
    {
        return !encounter.group.coreGroupId && !encounter.group.generation &&
            !encounter.encounterId && !encounter.generation &&
            !objectiveId && !generation;
    }
};

inline bool operator==(EncounterObjectiveIdentity const& left,
                       EncounterObjectiveIdentity const& right)
{
    return left.encounter == right.encounter &&
        left.objectiveId == right.objectiveId &&
        left.generation == right.generation;
}

inline bool operator!=(EncounterObjectiveIdentity const& left,
                       EncounterObjectiveIdentity const& right)
{
    return !(left == right);
}

inline bool operator<(EncounterObjectiveIdentity const& left,
                      EncounterObjectiveIdentity const& right)
{
    if (left.encounter.group.coreGroupId != right.encounter.group.coreGroupId)
        return left.encounter.group.coreGroupId < right.encounter.group.coreGroupId;
    if (left.encounter.group.generation != right.encounter.group.generation)
        return left.encounter.group.generation < right.encounter.group.generation;
    if (left.encounter.encounterId != right.encounter.encounterId)
        return left.encounter.encounterId < right.encounter.encounterId;
    if (left.encounter.generation != right.encounter.generation)
        return left.encounter.generation < right.encounter.generation;
    if (left.objectiveId != right.objectiveId)
        return left.objectiveId < right.objectiveId;
    return left.generation < right.generation;
}

enum class EncounterObjectiveEvidenceKind : std::uint8_t
{
    AuraPresentOnSubject = 0,
    AuraAbsentFromSubject,
    SubjectStateEquals,
    ObservedSpellAction
};

// A success predicate names one exact subject. actorGuid is used only by
// ObservedSpellAction: zero accepts any positively observed contributor, while
// a nonzero value pins the action to that exact actor. Group roster membership
// is never itself evidence that a human accepted or completed an objective.
struct EncounterObjectiveSuccessEvidence
{
    EncounterObjectiveEvidenceKind kind =
        EncounterObjectiveEvidenceKind::AuraPresentOnSubject;
    Guid actorGuid = 0;
    std::uint32_t spellId = 0;
    std::uint32_t stateValue = 0;
    bool requiresCompleteObservation = false;

    bool IsValid() const
    {
        switch (kind)
        {
            case EncounterObjectiveEvidenceKind::AuraPresentOnSubject:
                return !actorGuid && spellId && !stateValue;
            case EncounterObjectiveEvidenceKind::AuraAbsentFromSubject:
                // Absence is valid only from a complete Aura observation.
                return !actorGuid && spellId && !stateValue &&
                    requiresCompleteObservation;
            case EncounterObjectiveEvidenceKind::SubjectStateEquals:
                return !actorGuid && !spellId;
            case EncounterObjectiveEvidenceKind::ObservedSpellAction:
                // A positive action event is independently useful under
                // Partial roster coverage; it is never inferred from presence.
                return spellId && !stateValue &&
                    !requiresCompleteObservation;
        }
        return false;
    }
};

// Detached content-provider output. All candidate producers feed the same
// Group-wide arbitration pass; this value deliberately contains no Bot owner,
// Coordinator pointer, Map pointer, or per-Bot private observation state.
// Zero role/class masks mean unrestricted. Nonzero masks are provider-schema
// bitsets, and every listed spell is a required capability for an owner.
struct EncounterObjectiveCandidate
{
    EncounterObjectiveIdentity identity;
    ObservationEpoch sourceObservationEpoch;
    EncounterObjectiveAssignmentKind assignmentKind =
        EncounterObjectiveAssignmentKind::EncounterMechanic;
    Guid subjectGuid = 0;
    // Creature/Object GUIDs are Map-local; bind the target to its exact
    // source Map lifetime so equal GUIDs in different raid shards do not alias.
    MapPartitionIdentity subjectPartition;
    std::uint8_t requiredActorCount = 1;
    std::uint8_t maximumActorCount = 1;
    std::uint32_t eligibleRoleMask = 0;
    std::uint32_t eligibleClassMask = 0;
    std::vector<std::uint32_t> requiredSpellIds;
    std::uint32_t priority = 0;
    bool hasDeadline = false;
    std::uint32_t deadlineAtMs = 0;
    EncounterObjectiveSuccessEvidence successEvidence;

    bool IsValid() const
    {
        if (!identity.IsValid() || !sourceObservationEpoch.IsValid() ||
            !subjectGuid || !subjectPartition.IsValid() || !requiredActorCount ||
            maximumActorCount < requiredActorCount ||
            maximumActorCount > MaxEncounterObjectiveActors ||
            requiredSpellIds.size() > MaxEncounterObjectiveRequiredSpellIds ||
            (eligibleRoleMask & ~KnownGroupRaidEncounterRoleMask()) ||
            static_cast<std::uint8_t>(assignmentKind) >
                static_cast<std::uint8_t>(EncounterObjectiveAssignmentKind::WorldInteraction) ||
            (!hasDeadline && deadlineAtMs != 0) ||
            !successEvidence.IsValid() ||
            (successEvidence.kind == EncounterObjectiveEvidenceKind::ObservedSpellAction &&
             successEvidence.actorGuid &&
             (requiredActorCount != 1u || maximumActorCount != 1u)))
            return false;

        for (std::size_t i = 0; i < requiredSpellIds.size(); ++i)
        {
            if (!requiredSpellIds[i])
                return false;
            if (std::find(requiredSpellIds.begin(),
                          requiredSpellIds.begin() + i,
                          requiredSpellIds[i]) != requiredSpellIds.begin() + i)
                return false;
        }
        return true;
    }

    bool IsExpired(std::uint32_t nowMs) const
    {
        // Core millisecond deadlines use half-range serial arithmetic so a
        // short objective deadline remains correct across uint32 clock wrap.
        return hasDeadline &&
            static_cast<std::uint32_t>(nowMs - deadlineAtMs) < 0x80000000u;
    }
};

// Priority and sourceObservationEpoch may change between Group frames;
// identity-bound work must otherwise remain immutable within one generation.
inline bool SameEncounterObjectiveDefinition(
    EncounterObjectiveCandidate const& left,
    EncounterObjectiveCandidate const& right)
{
    EncounterObjectiveSuccessEvidence const& a = left.successEvidence;
    EncounterObjectiveSuccessEvidence const& b = right.successEvidence;
    return left.identity == right.identity &&
        left.assignmentKind == right.assignmentKind &&
        left.subjectGuid == right.subjectGuid &&
        left.subjectPartition == right.subjectPartition &&
        left.requiredActorCount == right.requiredActorCount &&
        left.maximumActorCount == right.maximumActorCount &&
        left.eligibleRoleMask == right.eligibleRoleMask &&
        left.eligibleClassMask == right.eligibleClassMask &&
        left.requiredSpellIds == right.requiredSpellIds &&
        left.hasDeadline == right.hasDeadline &&
        left.deadlineAtMs == right.deadlineAtMs &&
        a.kind == b.kind && a.actorGuid == b.actorGuid &&
        a.spellId == b.spellId && a.stateValue == b.stateValue &&
        a.requiresCompleteObservation == b.requiresCompleteObservation;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
