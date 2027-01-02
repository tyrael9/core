#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_TYPES_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_TYPES_H

#include "GroupRaidSourceObservationTypes.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

static std::size_t const MaxEncounterObservationPartitions = 40;
static std::size_t const MaxEncounterObservationSubjects = 512;
static std::size_t const MaxEncounterObservationAurasPerSubject = 128;

enum class EncounterFactState : std::uint8_t
{
    Unknown,
    False,
    True
};

inline bool IsValidEncounterFactState(EncounterFactState state)
{
    return state == EncounterFactState::Unknown ||
        state == EncounterFactState::False ||
        state == EncounterFactState::True;
}

enum class EncounterGuidFactState : std::uint8_t
{
    Unknown,
    None,
    Present
};

struct EncounterGuidFact
{
    EncounterGuidFactState state = EncounterGuidFactState::Unknown;
    Guid value = 0;

    bool IsValid() const
    {
        if (state == EncounterGuidFactState::Present)
            return value != 0;
        return (state == EncounterGuidFactState::Unknown ||
                state == EncounterGuidFactState::None) && value == 0;
    }
};

enum class EncounterLifecycleState : std::uint8_t
{
    Unknown,
    Inactive,
    Active,
    Ended
};

inline bool IsValidEncounterLifecycleState(EncounterLifecycleState state)
{
    return state == EncounterLifecycleState::Unknown ||
        state == EncounterLifecycleState::Inactive ||
        state == EncounterLifecycleState::Active ||
        state == EncounterLifecycleState::Ended;
}

enum class EncounterSubjectKind : std::uint8_t
{
    Unknown,
    Creature,
    GameObject
};

inline bool IsValidEncounterSubjectKind(EncounterSubjectKind kind)
{
    return kind == EncounterSubjectKind::Creature ||
        kind == EncounterSubjectKind::GameObject;
}

struct EncounterMapObjectIdentity
{
    Guid guid = 0;
    std::uint32_t entry = 0;
    EncounterSubjectKind kind = EncounterSubjectKind::Unknown;

    bool IsValid() const
    {
        return guid != 0 && entry != 0 &&
            IsValidEncounterSubjectKind(kind);
    }
};

enum class EncounterMapObjectRemovalKind : std::uint8_t
{
    Terminal,
    GridUnload
};

inline bool IsValidEncounterMapObjectRemovalKind(
    EncounterMapObjectRemovalKind kind)
{
    return kind == EncounterMapObjectRemovalKind::Terminal ||
        kind == EncounterMapObjectRemovalKind::GridUnload;
}

enum EncounterSubjectField : std::uint32_t
{
    EncounterSubjectHasPosition = 1u << 0,
    EncounterSubjectHasHealth = 1u << 1,
    EncounterSubjectHasVictim = 1u << 2,
    EncounterSubjectHasCast = 1u << 3,
    EncounterSubjectHasAuras = 1u << 4,
    EncounterSubjectHasInteraction = 1u << 5,
    EncounterSubjectHasGameObjectState = 1u << 6
};

static std::uint32_t const EncounterSubjectKnownFields =
    EncounterSubjectHasPosition | EncounterSubjectHasHealth |
    EncounterSubjectHasVictim | EncounterSubjectHasCast |
    EncounterSubjectHasAuras | EncounterSubjectHasInteraction |
    EncounterSubjectHasGameObjectState;

struct EncounterPositionObservation
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float orientation = 0.0f;
};

struct EncounterAuraObservation
{
    std::uint32_t spellId = 0;
    Guid casterGuid = 0; // Zero means the source did not expose caster identity.
    Guid targetGuid = 0;
    std::uint8_t stackCount = 0;
    bool stackCountKnown = false;
    std::uint32_t remainingMs = 0;
    bool remainingTimeKnown = false;

    bool IsValidFor(Guid expectedTarget) const
    {
        return spellId != 0 && targetGuid != 0 &&
            targetGuid == expectedTarget &&
            (!stackCountKnown || stackCount != 0);
    }
};

struct EncounterCastObservation
{
    std::uint32_t spellId = 0;
    Guid targetGuid = 0;
    std::uint32_t startedAtMs = 0;
    std::uint32_t durationMs = 0;
    bool channeling = false;

    bool IsValid() const { return spellId != 0; }
    bool IsEmpty() const
    {
        return spellId == 0 && targetGuid == 0 && startedAtMs == 0 &&
            durationMs == 0 && !channeling;
    }
};

// Detached raw Core fields only. These values do not imply that a GameObject
// is currently usable or that a Bot is authorized to interact with it.
struct EncounterGameObjectStateObservation
{
    std::uint32_t objectType = 0;
    std::uint32_t state = 0;
    std::uint32_t lootState = 0;
    std::uint32_t flags = 0;
    std::uint32_t dynamicFlags = 0;
    bool spawned = false;

    bool IsValid() const
    {
        // GameObjectDefines.h: type 31 is the MAX sentinel; state has 3
        // values and LootState has 4 values in the Vanilla 5875 baseline.
        return objectType < 31u && state < 3u && lootState < 4u;
    }

    bool IsEmpty() const
    {
        return objectType == 0 && state == 0 && lootState == 0 &&
            flags == 0 && dynamicFlags == 0 && !spawned;
    }
};

enum class EncounterMapActivityState : std::uint8_t
{
    Unknown,
    Inactive,
    Active
};

inline bool IsValidEncounterMapActivityState(EncounterMapActivityState state)
{
    return state == EncounterMapActivityState::Unknown ||
        state == EncounterMapActivityState::Inactive ||
        state == EncounterMapActivityState::Active;
}

struct EncounterObservationPartition
{
    MapPartitionIdentity identity;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    std::uint32_t subjectCount = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    bool fresh = false;
    bool usable = false;

    bool IsValid() const
    {
        return identity.IsValid() && epoch.IsValid() &&
            IsValidObservationCompleteness(completeness);
    }
};

struct EncounterSubjectObservation
{
    Guid guid = 0;
    std::uint32_t entry = 0;
    EncounterSubjectKind kind = EncounterSubjectKind::Unknown;
    MapPartitionIdentity sourcePartition;
    std::uint32_t validFields = 0;

    EncounterFactState alive = EncounterFactState::Unknown;
    std::uint32_t health = 0;
    std::uint32_t maxHealth = 0;
    EncounterGuidFact victim;

    EncounterPositionObservation position;
    EncounterFactState hasCast = EncounterFactState::Unknown;
    EncounterCastObservation cast;
    std::vector<EncounterAuraObservation> auras;
    EncounterFactState interactionAvailable = EncounterFactState::Unknown;
    EncounterGameObjectStateObservation gameObjectState;
};

struct EncounterSubjectRemovalObservation
{
    Guid guid = 0;
    std::uint32_t entry = 0;
    EncounterSubjectKind kind = EncounterSubjectKind::Unknown;
    MapPartitionIdentity sourcePartition;

    bool IsValid() const
    {
        return guid != 0 && entry != 0 &&
            IsValidEncounterSubjectKind(kind) && sourcePartition.IsValid();
    }
};

// One Map worker publishes one complete or explicitly incomplete value frame
// for each Group it observed. Epochs are assigned by the Engine store, not Host.
// Engine-owned copy of the curated instance-script roster. This contract is
// intentionally independent from Maps/InstanceEncounterObservation.h so no
// Core script/Map type becomes an Engine dependency.
static std::size_t const MaxEncounterInstanceSourceRows = 64;

enum class EncounterInstanceSourceState : std::uint8_t
{
    Unknown, NotStarted, InProgress, Failed, Completed, Special
};

inline bool IsValidEncounterInstanceSourceState(EncounterInstanceSourceState state)
{
    return state == EncounterInstanceSourceState::Unknown ||
        state == EncounterInstanceSourceState::NotStarted ||
        state == EncounterInstanceSourceState::InProgress ||
        state == EncounterInstanceSourceState::Failed ||
        state == EncounterInstanceSourceState::Completed ||
        state == EncounterInstanceSourceState::Special;
}

enum class EncounterInstanceSourceCompleteness : std::uint8_t
{
    Unknown, Partial, Complete
};

inline bool IsValidEncounterInstanceSourceCompleteness(
    EncounterInstanceSourceCompleteness completeness)
{
    return completeness == EncounterInstanceSourceCompleteness::Unknown ||
        completeness == EncounterInstanceSourceCompleteness::Partial ||
        completeness == EncounterInstanceSourceCompleteness::Complete;
}

struct EncounterInstanceSourceObservation
{
    std::uint32_t sourceId = 0;
    EncounterInstanceSourceState state = EncounterInstanceSourceState::Unknown;
    std::uint32_t subjectEntry = 0;
    std::uint32_t phaseEvidenceAuraSpellId = 0;
    std::uint32_t positivePhaseId = 0;
    std::uint32_t progressGroupId = 0;
    std::uint32_t progressObserverGroupId = 0;
    std::uint32_t progressObserverAuraSpellId = 0;
    bool IsValid() const
    {
        bool const hasPhaseEvidence = phaseEvidenceAuraSpellId != 0 ||
            positivePhaseId != 0;
        bool const hasProgressObserver = progressObserverGroupId != 0 ||
            progressObserverAuraSpellId != 0;
        return sourceId != 0 && IsValidEncounterInstanceSourceState(state) &&
            (!hasPhaseEvidence || (subjectEntry != 0 &&
                phaseEvidenceAuraSpellId != 0 && positivePhaseId != 0)) &&
            (!hasProgressObserver || (subjectEntry != 0 &&
                progressObserverGroupId != 0 &&
                progressObserverAuraSpellId != 0));
    }
};

// Per-Map derived count of explicitly grouped source rows. Counts are only
// exact when complete is true; otherwise they describe the rows observed.
enum class EncounterInstanceSourceProgressAuraAgreement : std::uint8_t
{
    Unknown,
    Matches,
    Mismatch
};

inline bool IsValidEncounterInstanceSourceProgressAuraAgreement(
    EncounterInstanceSourceProgressAuraAgreement agreement)
{
    return agreement == EncounterInstanceSourceProgressAuraAgreement::Unknown ||
        agreement == EncounterInstanceSourceProgressAuraAgreement::Matches ||
        agreement == EncounterInstanceSourceProgressAuraAgreement::Mismatch;
}

struct EncounterInstanceSourceProgressGroup
{
    std::uint32_t progressGroupId = 0;
    std::uint32_t observedSourceCount = 0;
    std::uint32_t observedCompletedCount = 0;
    std::uint32_t observedNotCompletedCount = 0;
    bool complete = false;
    bool observerAuraKnown = false;
    std::uint32_t observerAuraStackCount = 0;
    EncounterInstanceSourceProgressAuraAgreement auraAgreement =
        EncounterInstanceSourceProgressAuraAgreement::Unknown;

    bool IsValid() const
    {
        if (progressGroupId == 0 || observedSourceCount == 0 ||
            observedCompletedCount > observedSourceCount ||
            observedNotCompletedCount > observedSourceCount ||
            observedCompletedCount + observedNotCompletedCount > observedSourceCount ||
            !IsValidEncounterInstanceSourceProgressAuraAgreement(auraAgreement))
            return false;
        if (!observerAuraKnown && observerAuraStackCount != 0)
            return false;
        if (auraAgreement != EncounterInstanceSourceProgressAuraAgreement::Unknown &&
            (!complete || !observerAuraKnown))
            return false;
        return true;
    }
};

struct EncounterInstanceSourceSnapshot
{
    std::uint32_t sourceSetId = 0;
    std::uint32_t schemaVersion = 0;
    EncounterInstanceSourceCompleteness completeness =
        EncounterInstanceSourceCompleteness::Unknown;
    std::vector<EncounterInstanceSourceObservation> sources;
    bool IsValid() const
    {
        if (!IsValidEncounterInstanceSourceCompleteness(completeness))
            return false;
        if (completeness == EncounterInstanceSourceCompleteness::Unknown)
            return sourceSetId == 0 && schemaVersion == 0 && sources.empty();
        if (sourceSetId == 0 || schemaVersion == 0 || sources.empty() ||
            sources.size() > MaxEncounterInstanceSourceRows)
            return false;
        for (std::size_t i = 0; i < sources.size(); ++i)
        {
            if (!sources[i].IsValid()) return false;
            for (std::size_t j = 0; j < i; ++j)
                if (sources[j].sourceId == sources[i].sourceId) return false;
        }
        for (EncounterInstanceSourceObservation const& observer : sources)
        {
            if (observer.progressObserverGroupId == 0)
                continue;
            bool hasGroup = false;
            std::size_t observerCount = 0;
            for (EncounterInstanceSourceObservation const& candidate : sources)
            {
                if (candidate.progressGroupId == observer.progressObserverGroupId)
                    hasGroup = true;
                if (candidate.progressObserverGroupId == observer.progressObserverGroupId)
                    ++observerCount;
            }
            if (!hasGroup || observerCount != 1)
                return false;
        }
        return true;
    }
};

// Script-roster completeness is independent of Map subject-census completeness.
enum class EncounterInstanceSourceSubjectBindingState : std::uint8_t
{
    Unknown,
    Unique,
    Ambiguous
};

inline bool IsValidEncounterInstanceSourceSubjectBindingState(
    EncounterInstanceSourceSubjectBindingState state)
{
    return state == EncounterInstanceSourceSubjectBindingState::Unknown ||
        state == EncounterInstanceSourceSubjectBindingState::Unique ||
        state == EncounterInstanceSourceSubjectBindingState::Ambiguous;
}

struct EncounterInstanceSourceSubjectBinding
{
    std::uint32_t sourceId = 0;
    EncounterInstanceSourceSubjectBindingState state =
        EncounterInstanceSourceSubjectBindingState::Unknown;
    Guid subjectGuid = 0;
    std::uint32_t observedPhaseId = 0; // Zero means phase evidence is Unknown.

    bool IsValid() const
    {
        if (sourceId == 0 ||
            !IsValidEncounterInstanceSourceSubjectBindingState(state))
            return false;
        if (state != EncounterInstanceSourceSubjectBindingState::Unique &&
            observedPhaseId != 0)
            return false;
        return state == EncounterInstanceSourceSubjectBindingState::Unique
            ? subjectGuid != 0 : subjectGuid == 0;
    }
};
struct EncounterObservationInstanceSourcePartition
{
    MapPartitionIdentity partition;
    EncounterInstanceSourceSnapshot snapshot;
    std::vector<EncounterInstanceSourceSubjectBinding> subjectBindings;
    std::vector<EncounterInstanceSourceProgressGroup> progressGroups;

    bool IsValid() const
    {
        if (!partition.IsValid() || !snapshot.IsValid())
            return false;
        if (snapshot.completeness == EncounterInstanceSourceCompleteness::Unknown)
            return subjectBindings.empty() && progressGroups.empty();
        if (subjectBindings.size() != snapshot.sources.size())
            return false;
        for (std::size_t i = 0; i < subjectBindings.size(); ++i)
        {
            EncounterInstanceSourceSubjectBinding const& binding =
                subjectBindings[i];
            if (!binding.IsValid())
                return false;
            EncounterInstanceSourceObservation const* source = nullptr;
            for (EncounterInstanceSourceObservation const& candidate : snapshot.sources)
                if (candidate.sourceId == binding.sourceId)
                {
                    source = &candidate;
                    break;
                }
            if (!source ||
                (source->subjectEntry == 0 &&
                 binding.state != EncounterInstanceSourceSubjectBindingState::Unknown))
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (subjectBindings[j].sourceId == binding.sourceId)
                    return false;
        }
        for (std::size_t i = 0; i < progressGroups.size(); ++i)
        {
            if (!progressGroups[i].IsValid())
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (progressGroups[j].progressGroupId ==
                    progressGroups[i].progressGroupId)
                    return false;
        }
        return true;
    }
};

struct EncounterMapPartitionObservation
{
    GroupIdentity group;
    MembershipGeneration membership;
    MapPartitionIdentity partition;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    EncounterMapActivityState activity = EncounterMapActivityState::Unknown;
    // True only when an explicitly opted-in source owns this lifecycle fact.
    // It does not certify that the subject census is complete.
    bool activityAuthoritative = false;
    EncounterInstanceSourceSnapshot instanceSources;
    std::vector<EncounterSubjectObservation> subjects;
    // Positive terminal removals are independent of subject-census coverage.
    // Grid unloads are intentionally excluded from this value list.
    std::vector<EncounterMapObjectIdentity> removedObjects;
    bool removedObjectsTruncated = false;
};

struct EncounterMapPartitionCursor
{
    GroupIdentity group;
    MembershipGeneration membership;
    MapPartitionIdentity partition;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    EncounterMapActivityState activity = EncounterMapActivityState::Unknown;
    bool activityAuthoritative = false;
    EncounterInstanceSourceSnapshot instanceSources;
    std::vector<EncounterSubjectObservation> subjects;
    std::vector<EncounterMapObjectIdentity> removedObjects;
    bool removedObjectsTruncated = false;
    bool initialized = false;
    bool hasCompleteObservation = false;
};

enum class EncounterMapPartitionApplyResult : std::uint8_t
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
    InvalidActivity,
    InvalidInstanceSources,
    InvalidSubject,
    DuplicateSubject,
    SubjectPartitionMismatch,
    EpochExhausted
};

enum class EncounterObservationIssue : std::uint32_t
{
    None = 0,
    InvalidGroupObservation = 1u << 0,
    MissingPartition = 1u << 1,
    StalePartition = 1u << 2,
    IncompletePartition = 1u << 3,
    UnexpectedPartition = 1u << 4,
    DuplicatePartition = 1u << 5,
    InvalidSubject = 1u << 6,
    DuplicateSubject = 1u << 7,
    SampleSkewExceeded = 1u << 8,
    // Optional instance-script source diagnostics. These bits never upgrade
    // or downgrade the independent Creature/GameObject subject-census completeness.
    InstanceSourceSchemaConflict = 1u << 9,
    InvalidInstanceSource = 1u << 10,
    RemovedObjectHistoryTruncated = 1u << 11
};

inline std::uint32_t EncounterObservationIssueMask(EncounterObservationIssue issue)
{
    return static_cast<std::uint32_t>(issue);
}

struct EncounterSessionView
{
    EncounterIdentity identity;
    EncounterLifecycleState lifecycle = EncounterLifecycleState::Unknown;
    bool hasIdentity = false;
};

struct EncounterObservationCursor
{
    GroupIdentity group;
    EncounterIdentity encounter;
    ObservationEpoch epoch;
    bool initialized = false;
};

struct EncounterObservationFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    ObservationEpoch epoch;
    std::uint32_t sampledAtMs = 0;
    std::uint32_t oldestSourceAgeMs = 0;
    std::uint32_t newestSourceAgeMs = 0;
    std::uint32_t issues = EncounterObservationIssueMask(EncounterObservationIssue::None);
    ObservationCompleteness completeness = ObservationCompleteness::Unknown;
    EncounterLifecycleState lifecycle = EncounterLifecycleState::Unknown;
    bool phaseKnown = false;
    std::uint32_t phaseId = 0;

    // A Group-wide frame may combine values captured on multiple Map threads.
    // Every subject points back to the exact Map lifetime that sampled it.
    std::vector<EncounterObservationPartition> partitions;
    // One exact source snapshot per usable Map partition. Boss-state rows are
    // never flattened across separate dungeon/instance lifetimes.
    std::vector<EncounterObservationInstanceSourcePartition> instanceSourcePartitions;
    std::vector<EncounterSubjectObservation> subjects;
    // Exact positive terminal-removal events from fresh Map partitions.
    std::vector<EncounterSubjectRemovalObservation> removedSubjects;
    // Bounded removal history overflow is explicit and scoped to one Map lifetime.
    std::vector<MapPartitionIdentity> removedSubjectPartitionsTruncated;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
