#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_SOURCE_ALGORITHMS_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_SOURCE_ALGORITHMS_H

#include "EncounterObservationTypes.h"

#include <algorithm>
#include <cstddef>
#include <limits>

namespace PartyBotEngine {
namespace GroupRaid {

inline bool IsEncounterSubjectObservationValidForPartition(
    EncounterSubjectObservation const& subject,
    MapPartitionIdentity const& partition)
{
    if (!IsValidEncounterSubjectKind(subject.kind) ||
        subject.guid == 0 || subject.entry == 0 ||
        subject.sourcePartition != partition ||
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

    return true;
}

inline bool EncounterMapPartitionSubjectGuidLess(
    EncounterSubjectObservation const& left,
    EncounterSubjectObservation const& right)
{
    return left.guid < right.guid;
}

// Applies one Map-owned value frame to its monotonic partition cursor. Partial
// frames advance the epoch/freshness fence but discard the previous subjects;
// they never retain historical entities as if they were current.
inline EncounterMapPartitionApplyResult ApplyEncounterMapPartitionObservation(
    EncounterMapPartitionCursor& cursor,
    EncounterMapPartitionObservation const& observation)
{
    if (!observation.group.IsValid() || !observation.membership.IsValid() ||
        !observation.partition.IsValid() || !observation.epoch.IsValid())
        return EncounterMapPartitionApplyResult::InvalidIdentity;
    if (!IsValidObservationCompleteness(observation.completeness))
        return EncounterMapPartitionApplyResult::InvalidCompleteness;
    if (!IsValidEncounterMapActivityState(observation.activity) ||
        (observation.activityAuthoritative &&
         observation.activity == EncounterMapActivityState::Unknown))
        return EncounterMapPartitionApplyResult::InvalidActivity;
    if (!observation.instanceSources.IsValid())
        return EncounterMapPartitionApplyResult::InvalidInstanceSources;

    if (cursor.initialized)
    {
        if (observation.group != cursor.group)
            return EncounterMapPartitionApplyResult::WrongGroup;
        if (observation.partition != cursor.partition)
            return EncounterMapPartitionApplyResult::WrongPartition;
        if (observation.membership.value < cursor.membership.value)
            return EncounterMapPartitionApplyResult::StaleMembership;
        if (!ObservationSampleIsNotOlder(
                observation.sampledAtMs, cursor.sampledAtMs))
            return EncounterMapPartitionApplyResult::StaleSampleTime;
        if (observation.epoch.value < cursor.epoch.value)
            return EncounterMapPartitionApplyResult::OutOfOrderEpoch;
        if (observation.epoch == cursor.epoch)
            return EncounterMapPartitionApplyResult::Duplicate;
    }

    bool const membershipChanged = cursor.initialized &&
        observation.membership != cursor.membership;

    if (observation.subjects.size() > MaxEncounterObservationSubjects ||
        observation.removedObjects.size() > MaxEncounterObservationSubjects)
        return EncounterMapPartitionApplyResult::InvalidSubject;

    for (std::size_t i = 0; i < observation.removedObjects.size(); ++i)
    {
        EncounterMapObjectIdentity const& removed = observation.removedObjects[i];
        if (!removed.IsValid())
            return EncounterMapPartitionApplyResult::InvalidSubject;
        for (std::size_t j = 0; j < i; ++j)
            if (observation.removedObjects[j].guid == removed.guid)
                return EncounterMapPartitionApplyResult::DuplicateSubject;
        for (EncounterSubjectObservation const& subject : observation.subjects)
            if (subject.guid == removed.guid)
                return EncounterMapPartitionApplyResult::InvalidSubject;
    }

    std::vector<EncounterSubjectObservation> canonical = observation.subjects;
    for (EncounterSubjectObservation const& subject : canonical)
        if (!IsEncounterSubjectObservationValidForPartition(
                subject, observation.partition))
            return EncounterMapPartitionApplyResult::InvalidSubject;

    std::sort(canonical.begin(), canonical.end(),
        EncounterMapPartitionSubjectGuidLess);
    for (std::size_t i = 1; i < canonical.size(); ++i)
        if (canonical[i - 1].guid == canonical[i].guid)
            return EncounterMapPartitionApplyResult::DuplicateSubject;

    if (observation.completeness != ObservationCompleteness::Complete)
    {
        cursor.group = observation.group;
        cursor.membership = observation.membership;
        cursor.partition = observation.partition;
        cursor.epoch = observation.epoch;
        cursor.sampledAtMs = observation.sampledAtMs;
        cursor.completeness = observation.completeness;
        cursor.activity =
            observation.activity == EncounterMapActivityState::Active ||
            (observation.activity == EncounterMapActivityState::Inactive &&
             observation.activityAuthoritative)
                ? observation.activity : EncounterMapActivityState::Unknown;
        cursor.activityAuthoritative =
            observation.activityAuthoritative &&
            cursor.activity != EncounterMapActivityState::Unknown;
        cursor.instanceSources = observation.instanceSources;
        // These are positive facts copied from this Partial frame only. Do not
        // retain any subject from an earlier complete/partial publication.
        cursor.subjects.swap(canonical);
        cursor.removedObjects = observation.removedObjects;
        cursor.removedObjectsTruncated = observation.removedObjectsTruncated;
        cursor.initialized = true;
        cursor.hasCompleteObservation = false;
        return EncounterMapPartitionApplyResult::AcceptedIncomplete;
    }

    if (!membershipChanged && cursor.hasCompleteObservation)
    {
        // Membership is the primary reuse fence. Creature GUIDs are map-local
        // identities, so a prior current subject may never be replaced by an
        // older source epoch (already checked above).
    }

    cursor.group = observation.group;
    cursor.membership = observation.membership;
    cursor.partition = observation.partition;
    cursor.epoch = observation.epoch;
    cursor.sampledAtMs = observation.sampledAtMs;
    cursor.completeness = ObservationCompleteness::Complete;
    cursor.activity =
        observation.activity == EncounterMapActivityState::Active ||
        (observation.activity == EncounterMapActivityState::Inactive &&
         observation.activityAuthoritative)
            ? observation.activity : EncounterMapActivityState::Unknown;
    cursor.activityAuthoritative =
        observation.activityAuthoritative &&
        cursor.activity != EncounterMapActivityState::Unknown;
    cursor.instanceSources = observation.instanceSources;
    cursor.subjects.swap(canonical);
    cursor.removedObjects = observation.removedObjects;
    cursor.removedObjectsTruncated = observation.removedObjectsTruncated;
    cursor.initialized = true;
    cursor.hasCompleteObservation = true;
    return EncounterMapPartitionApplyResult::AcceptedComplete;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
