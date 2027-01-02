#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_CONTRACT_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_CONTRACT_H

#include "EncounterObservationTypes.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

enum class EncounterObservationValidationResult : std::uint8_t
{
    AcceptedComplete,
    AcceptedPartial,
    AcceptedUnknown,
    InvalidIdentity,
    WrongGroup,
    StaleMembership,
    InvalidEpoch,
    InvalidCompleteness,
    InvalidLifecycle,
    InvalidPhase,
    FutureSample,
    StaleSample,
    TooManyPartitions,
    MissingPartition,
    InvalidPartition,
    DuplicatePartition,
    IncompletePartition,
    TooManySubjects,
    InvalidSubject,
    DuplicateSubject,
    SubjectPartitionMissing,
    TooManyRemovedSubjects,
    InvalidRemovedSubject,
    DuplicateRemovedSubject,
    RemovedSubjectPartitionMissing,
    RemovedSubjectAlsoPresent,
    TooManyRemovedSubjectPartitions,
    InvalidRemovedSubjectPartition,
    DuplicateRemovedSubjectPartition,
    TooManyInstanceSourcePartitions,
    InvalidInstanceSourcePartition,
    DuplicateInstanceSourcePartition,
    MissingInstanceSourcePartition,
    InstanceSourceSchemaConflict,
    InvalidInstanceSourceBinding,
    InstanceSourceSubjectBindingMismatch,
    InvalidInstanceSourceProgress
};

inline bool IsAcceptedEncounterObservation(
    EncounterObservationValidationResult result)
{
    return result == EncounterObservationValidationResult::AcceptedComplete ||
        result == EncounterObservationValidationResult::AcceptedPartial ||
        result == EncounterObservationValidationResult::AcceptedUnknown;
}

inline bool SameEncounterPartitionIdentity(
    MapPartitionIdentity const& left, MapPartitionIdentity const& right)
{
    return left.mapId == right.mapId &&
        left.instanceId == right.instanceId &&
        left.lifetimeGeneration == right.lifetimeGeneration;
}

inline bool HasEncounterObservationPartition(
    std::vector<EncounterObservationPartition> const& partitions,
    MapPartitionIdentity const& identity)
{
    for (EncounterObservationPartition const& partition : partitions)
        if (SameEncounterPartitionIdentity(partition.identity, identity))
            return true;
    return false;
}

inline bool IsValidEncounterSubjectObservation(
    EncounterSubjectObservation const& subject)
{
    if (subject.guid == 0 || subject.entry == 0 ||
        !IsValidEncounterSubjectKind(subject.kind) ||
        !subject.sourcePartition.IsValid() ||
        (subject.validFields & ~EncounterSubjectKnownFields) != 0 ||
        !IsValidEncounterFactState(subject.alive))
        return false;

    if (subject.validFields & EncounterSubjectHasPosition)
    {
        if (!std::isfinite(subject.position.x) ||
            !std::isfinite(subject.position.y) ||
            !std::isfinite(subject.position.z) ||
            !std::isfinite(subject.position.orientation))
            return false;
    }

    if (subject.validFields & EncounterSubjectHasHealth)
    {
        if (subject.kind != EncounterSubjectKind::Creature ||
            subject.maxHealth == 0 || subject.health > subject.maxHealth)
            return false;
    }
    else if (subject.health != 0 || subject.maxHealth != 0)
        return false;

    if (subject.validFields & EncounterSubjectHasVictim)
    {
        if (!subject.victim.IsValid() ||
            subject.victim.state == EncounterGuidFactState::Unknown)
            return false;
    }
    else if (!subject.victim.IsValid() ||
             subject.victim.state != EncounterGuidFactState::Unknown)
        return false;

    if (subject.validFields & EncounterSubjectHasCast)
    {
        if (!IsValidEncounterFactState(subject.hasCast) ||
            subject.hasCast == EncounterFactState::Unknown)
            return false;
        if (subject.hasCast == EncounterFactState::True)
        {
            if (!subject.cast.IsValid())
                return false;
        }
        else if (!subject.cast.IsEmpty())
            return false;
    }
    else if (subject.hasCast != EncounterFactState::Unknown ||
             !subject.cast.IsEmpty())
        return false;

    if (subject.validFields & EncounterSubjectHasAuras)
    {
        if (subject.auras.size() > MaxEncounterObservationAurasPerSubject)
            return false;
        for (std::size_t i = 0; i < subject.auras.size(); ++i)
        {
            EncounterAuraObservation const& aura = subject.auras[i];
            if (!aura.IsValidFor(subject.guid))
                return false;
            for (std::size_t j = 0; j < i; ++j)
                if (subject.auras[j].spellId == aura.spellId &&
                    subject.auras[j].casterGuid == aura.casterGuid)
                    return false;
        }
    }
    else if (!subject.auras.empty())
        return false;

    if (subject.validFields & EncounterSubjectHasInteraction)
    {
        if (subject.kind != EncounterSubjectKind::GameObject ||
            !IsValidEncounterFactState(subject.interactionAvailable) ||
            subject.interactionAvailable == EncounterFactState::Unknown)
            return false;
    }
    else if (subject.interactionAvailable != EncounterFactState::Unknown)
        return false;

    if (subject.validFields & EncounterSubjectHasGameObjectState)
    {
        if (subject.kind != EncounterSubjectKind::GameObject ||
            !subject.gameObjectState.IsValid())
            return false;
    }
    else if (!subject.gameObjectState.IsEmpty())
        return false;

    return true;
}

// Validates only detached values. It never resolves a Core object and never
// upgrades Unknown/Partial evidence to Complete. Unknown and stale observations
// remain explicit so callers can fail closed instead of inferring absence.
inline EncounterObservationValidationResult ValidateEncounterObservationFrame(
    EncounterObservationFrame const& frame,
    GroupIdentity const& expectedGroup,
    MembershipGeneration expectedMembership,
    std::uint32_t nowMs,
    std::uint32_t maxAgeMs)
{
    if (!expectedGroup.IsValid() || !expectedMembership.IsValid() ||
        !frame.group.IsValid() || !frame.membership.IsValid() ||
        !frame.encounter.IsValid())
        return EncounterObservationValidationResult::InvalidIdentity;
    if (frame.group != expectedGroup || frame.encounter.group != frame.group)
        return EncounterObservationValidationResult::WrongGroup;
    if (frame.membership != expectedMembership)
        return EncounterObservationValidationResult::StaleMembership;
    if (!frame.epoch.IsValid())
        return EncounterObservationValidationResult::InvalidEpoch;
    if (!IsValidObservationCompleteness(frame.completeness))
        return EncounterObservationValidationResult::InvalidCompleteness;
    if (!IsValidEncounterLifecycleState(frame.lifecycle))
        return EncounterObservationValidationResult::InvalidLifecycle;
    if ((frame.phaseKnown && frame.phaseId == 0) ||
        (!frame.phaseKnown && frame.phaseId != 0))
        return EncounterObservationValidationResult::InvalidPhase;

    if (!ObservationSampleIsNotOlder(nowMs, frame.sampledAtMs))
        return EncounterObservationValidationResult::FutureSample;
    if (static_cast<std::uint32_t>(nowMs - frame.sampledAtMs) > maxAgeMs)
        return EncounterObservationValidationResult::StaleSample;

    if (frame.partitions.size() > MaxEncounterObservationPartitions)
        return EncounterObservationValidationResult::TooManyPartitions;
    if (frame.completeness == ObservationCompleteness::Complete &&
        frame.partitions.empty())
        return EncounterObservationValidationResult::MissingPartition;
    if (frame.subjects.size() > MaxEncounterObservationSubjects)
        return EncounterObservationValidationResult::TooManySubjects;

    for (std::size_t i = 0; i < frame.partitions.size(); ++i)
    {
        EncounterObservationPartition const& partition = frame.partitions[i];
        if (!partition.IsValid() ||
            !ObservationSampleIsNotOlder(frame.sampledAtMs,
                                         partition.sampledAtMs) ||
            !ObservationSampleIsNotOlder(nowMs, partition.sampledAtMs))
            return EncounterObservationValidationResult::InvalidPartition;
        if (static_cast<std::uint32_t>(nowMs - partition.sampledAtMs) >
            maxAgeMs)
            return EncounterObservationValidationResult::StaleSample;
        if (frame.completeness == ObservationCompleteness::Complete &&
            partition.completeness != ObservationCompleteness::Complete)
            return EncounterObservationValidationResult::IncompletePartition;
        for (std::size_t j = 0; j < i; ++j)
            if (SameEncounterPartitionIdentity(
                    frame.partitions[j].identity, partition.identity))
                return EncounterObservationValidationResult::DuplicatePartition;
    }

    if (frame.instanceSourcePartitions.size() >
        MaxEncounterObservationPartitions)
        return EncounterObservationValidationResult::TooManyInstanceSourcePartitions;

    for (std::size_t i = 0; i < frame.instanceSourcePartitions.size(); ++i)
    {
        EncounterObservationInstanceSourcePartition const& source =
            frame.instanceSourcePartitions[i];
        if (!source.IsValid())
            return EncounterObservationValidationResult::InvalidInstanceSourcePartition;
        EncounterObservationPartition const* partition = nullptr;
        for (EncounterObservationPartition const& candidate : frame.partitions)
            if (SameEncounterPartitionIdentity(candidate.identity, source.partition))
            {
                partition = &candidate;
                break;
            }
        if (!partition || !partition->fresh || !partition->usable)
            return EncounterObservationValidationResult::InvalidInstanceSourcePartition;
        for (std::size_t j = 0; j < i; ++j)
        {
            EncounterObservationInstanceSourcePartition const& previous =
                frame.instanceSourcePartitions[j];
            if (SameEncounterPartitionIdentity(previous.partition, source.partition))
                return EncounterObservationValidationResult::DuplicateInstanceSourcePartition;
            if (source.snapshot.completeness !=
                    EncounterInstanceSourceCompleteness::Unknown &&
                previous.snapshot.completeness !=
                    EncounterInstanceSourceCompleteness::Unknown &&
                source.snapshot.sourceSetId == previous.snapshot.sourceSetId &&
                source.snapshot.schemaVersion != previous.snapshot.schemaVersion)
                return EncounterObservationValidationResult::InstanceSourceSchemaConflict;
        }
    }

    for (EncounterObservationPartition const& partition : frame.partitions)
    {
        if (!partition.fresh || !partition.usable)
            continue;
        std::size_t sourceCount = 0;
        for (EncounterObservationInstanceSourcePartition const& source :
             frame.instanceSourcePartitions)
            if (SameEncounterPartitionIdentity(source.partition, partition.identity))
                ++sourceCount;
        if (sourceCount != 1)
            return EncounterObservationValidationResult::MissingInstanceSourcePartition;
    }

    for (std::size_t i = 0; i < frame.subjects.size(); ++i)
    {
        EncounterSubjectObservation const& subject = frame.subjects[i];
        if (!IsValidEncounterSubjectObservation(subject))
            return EncounterObservationValidationResult::InvalidSubject;
        if (!HasEncounterObservationPartition(
                frame.partitions, subject.sourcePartition))
            return EncounterObservationValidationResult::SubjectPartitionMissing;
        for (std::size_t j = 0; j < i; ++j)
            if (frame.subjects[j].guid == subject.guid &&
                SameEncounterPartitionIdentity(
                    frame.subjects[j].sourcePartition, subject.sourcePartition))
                return EncounterObservationValidationResult::DuplicateSubject;
    }

    if (frame.removedSubjects.size() > MaxEncounterObservationSubjects)
        return EncounterObservationValidationResult::TooManyRemovedSubjects;
    if (frame.removedSubjectPartitionsTruncated.size() >
        MaxEncounterObservationPartitions)
        return EncounterObservationValidationResult::TooManyRemovedSubjectPartitions;

    for (std::size_t i = 0; i < frame.removedSubjects.size(); ++i)
    {
        EncounterSubjectRemovalObservation const& removed =
            frame.removedSubjects[i];
        if (!removed.IsValid())
            return EncounterObservationValidationResult::InvalidRemovedSubject;
        EncounterObservationPartition const* partition = nullptr;
        for (EncounterObservationPartition const& candidate : frame.partitions)
            if (SameEncounterPartitionIdentity(
                    candidate.identity, removed.sourcePartition) &&
                candidate.fresh && candidate.usable)
            {
                partition = &candidate;
                break;
            }
        if (!partition)
            return EncounterObservationValidationResult::RemovedSubjectPartitionMissing;
        for (std::size_t j = 0; j < i; ++j)
            if (frame.removedSubjects[j].guid == removed.guid &&
                SameEncounterPartitionIdentity(
                    frame.removedSubjects[j].sourcePartition,
                    removed.sourcePartition))
                return EncounterObservationValidationResult::DuplicateRemovedSubject;
        for (EncounterSubjectObservation const& subject : frame.subjects)
            if (subject.guid == removed.guid &&
                SameEncounterPartitionIdentity(
                    subject.sourcePartition, removed.sourcePartition))
                return EncounterObservationValidationResult::RemovedSubjectAlsoPresent;
    }

    for (std::size_t i = 0;
         i < frame.removedSubjectPartitionsTruncated.size(); ++i)
    {
        MapPartitionIdentity const& truncated =
            frame.removedSubjectPartitionsTruncated[i];
        bool current = false;
        for (EncounterObservationPartition const& partition : frame.partitions)
            if (partition.identity == truncated && partition.fresh &&
                partition.usable)
            {
                current = true;
                break;
            }
        if (!truncated.IsValid() || !current)
            return EncounterObservationValidationResult::InvalidRemovedSubjectPartition;
        for (std::size_t j = 0; j < i; ++j)
            if (SameEncounterPartitionIdentity(
                    frame.removedSubjectPartitionsTruncated[j], truncated))
                return EncounterObservationValidationResult::DuplicateRemovedSubjectPartition;
    }

    for (EncounterObservationInstanceSourcePartition const& sourcePartition :
         frame.instanceSourcePartitions)
    {
        if (sourcePartition.snapshot.completeness ==
            EncounterInstanceSourceCompleteness::Unknown)
            continue;

        for (EncounterInstanceSourceObservation const& sourceRow :
             sourcePartition.snapshot.sources)
        {
            EncounterInstanceSourceSubjectBinding const* binding = nullptr;
            for (EncounterInstanceSourceSubjectBinding const& candidate :
                 sourcePartition.subjectBindings)
                if (candidate.sourceId == sourceRow.sourceId)
                {
                    binding = &candidate;
                    break;
                }
            if (!binding || !binding->IsValid())
                return EncounterObservationValidationResult::InvalidInstanceSourceBinding;

            std::size_t matchCount = 0;
            Guid matchedGuid = 0;
            EncounterSubjectObservation const* matchedSubject = nullptr;
            if (sourceRow.subjectEntry != 0)
                for (EncounterSubjectObservation const& subject : frame.subjects)
                    if (SameEncounterPartitionIdentity(
                            subject.sourcePartition, sourcePartition.partition) &&
                        subject.kind == EncounterSubjectKind::Creature &&
                        subject.entry == sourceRow.subjectEntry)
                    {
                        ++matchCount;
                        matchedGuid = subject.guid;
                        matchedSubject = &subject;
                    }

            bool const matchesBinding =
                (matchCount == 0 &&
                 binding->state == EncounterInstanceSourceSubjectBindingState::Unknown &&
                 binding->subjectGuid == 0) ||
                (matchCount == 1 &&
                 binding->state == EncounterInstanceSourceSubjectBindingState::Unique &&
                 binding->subjectGuid == matchedGuid) ||
                (matchCount > 1 &&
                 binding->state == EncounterInstanceSourceSubjectBindingState::Ambiguous &&
                 binding->subjectGuid == 0);
            if (!matchesBinding)
                return EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch;

            std::uint32_t observedPhaseId = 0;
            if (matchCount == 1 && sourceRow.phaseEvidenceAuraSpellId != 0 &&
                matchedSubject &&
                (matchedSubject->validFields & EncounterSubjectHasAuras))
                for (EncounterAuraObservation const& aura : matchedSubject->auras)
                    if (aura.spellId == sourceRow.phaseEvidenceAuraSpellId)
                    {
                        observedPhaseId = sourceRow.positivePhaseId;
                        break;
                    }
            if (binding->observedPhaseId != observedPhaseId)
                return EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch;
        }

        std::vector<EncounterInstanceSourceProgressGroup> expectedProgressGroups;
        std::vector<bool> expectedProgressStatesKnown;
        for (EncounterInstanceSourceObservation const& sourceRow :
             sourcePartition.snapshot.sources)
        {
            if (sourceRow.progressGroupId == 0)
                continue;
            std::size_t progressIndex = 0;
            for (; progressIndex < expectedProgressGroups.size(); ++progressIndex)
                if (expectedProgressGroups[progressIndex].progressGroupId ==
                    sourceRow.progressGroupId)
                    break;
            if (progressIndex == expectedProgressGroups.size())
            {
                EncounterInstanceSourceProgressGroup progress;
                progress.progressGroupId = sourceRow.progressGroupId;
                expectedProgressGroups.push_back(progress);
                expectedProgressStatesKnown.push_back(true);
            }
            EncounterInstanceSourceProgressGroup& progress =
                expectedProgressGroups[progressIndex];
            ++progress.observedSourceCount;
            if (sourceRow.state == EncounterInstanceSourceState::Completed)
                ++progress.observedCompletedCount;
            else if (sourceRow.state != EncounterInstanceSourceState::Unknown)
                ++progress.observedNotCompletedCount;
            if (sourceRow.state == EncounterInstanceSourceState::Unknown)
                expectedProgressStatesKnown[progressIndex] = false;
        }
        for (std::size_t i = 0; i < expectedProgressGroups.size(); ++i)
            expectedProgressGroups[i].complete =
                sourcePartition.snapshot.completeness ==
                    EncounterInstanceSourceCompleteness::Complete &&
                expectedProgressStatesKnown[i];

        for (EncounterInstanceSourceObservation const& observer :
             sourcePartition.snapshot.sources)
        {
            if (observer.progressObserverGroupId == 0)
                continue;
            EncounterInstanceSourceProgressGroup* progress = nullptr;
            for (EncounterInstanceSourceProgressGroup& candidate :
                 expectedProgressGroups)
                if (candidate.progressGroupId == observer.progressObserverGroupId)
                {
                    progress = &candidate;
                    break;
                }
            if (!progress)
                return EncounterObservationValidationResult::InvalidInstanceSourceProgress;

            EncounterInstanceSourceSubjectBinding const* observerBinding = nullptr;
            for (EncounterInstanceSourceSubjectBinding const& candidate :
                 sourcePartition.subjectBindings)
                if (candidate.sourceId == observer.sourceId)
                {
                    observerBinding = &candidate;
                    break;
                }
            if (!observerBinding ||
                observerBinding->state != EncounterInstanceSourceSubjectBindingState::Unique)
                continue;

            EncounterSubjectObservation const* observerSubject = nullptr;
            for (EncounterSubjectObservation const& subject : frame.subjects)
                if (SameEncounterPartitionIdentity(
                        subject.sourcePartition, sourcePartition.partition) &&
                    subject.guid == observerBinding->subjectGuid &&
                    subject.kind == EncounterSubjectKind::Creature)
                {
                    observerSubject = &subject;
                    break;
                }
            if (!observerSubject ||
                observerSubject->alive != EncounterFactState::True ||
                !(observerSubject->validFields & EncounterSubjectHasAuras))
                continue;

            std::size_t auraCount = 0;
            EncounterAuraObservation const* observerAura = nullptr;
            for (EncounterAuraObservation const& aura : observerSubject->auras)
                if (aura.spellId == observer.progressObserverAuraSpellId)
                {
                    ++auraCount;
                    observerAura = &aura;
                }
            if (auraCount == 0)
            {
                progress->observerAuraKnown = true;
                progress->observerAuraStackCount = 0;
            }
            else if (auraCount == 1 && observerAura &&
                     observerAura->stackCountKnown)
            {
                progress->observerAuraKnown = true;
                progress->observerAuraStackCount = observerAura->stackCount;
            }

            if (progress->complete && progress->observerAuraKnown)
                progress->auraAgreement =
                    progress->observerAuraStackCount ==
                        progress->observedNotCompletedCount
                    ? EncounterInstanceSourceProgressAuraAgreement::Matches
                    : EncounterInstanceSourceProgressAuraAgreement::Mismatch;
        }

        if (expectedProgressGroups.size() != sourcePartition.progressGroups.size())
            return EncounterObservationValidationResult::InvalidInstanceSourceProgress;
        for (std::size_t i = 0; i < expectedProgressGroups.size(); ++i)
        {
            EncounterInstanceSourceProgressGroup const& expected =
                expectedProgressGroups[i];
            EncounterInstanceSourceProgressGroup const& actual =
                sourcePartition.progressGroups[i];
            if (!actual.IsValid() ||
                actual.progressGroupId != expected.progressGroupId ||
                actual.observedSourceCount != expected.observedSourceCount ||
                actual.observedCompletedCount != expected.observedCompletedCount ||
                actual.observedNotCompletedCount != expected.observedNotCompletedCount ||
                actual.complete != expected.complete ||
                actual.observerAuraKnown != expected.observerAuraKnown ||
                actual.observerAuraStackCount != expected.observerAuraStackCount ||
                actual.auraAgreement != expected.auraAgreement)
                return EncounterObservationValidationResult::InvalidInstanceSourceProgress;
        }
    }

    switch (frame.completeness)    {
        case ObservationCompleteness::Complete:
            return EncounterObservationValidationResult::AcceptedComplete;
        case ObservationCompleteness::Partial:
            return EncounterObservationValidationResult::AcceptedPartial;
        case ObservationCompleteness::Unknown:
            return EncounterObservationValidationResult::AcceptedUnknown;
    }
    return EncounterObservationValidationResult::InvalidCompleteness;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
