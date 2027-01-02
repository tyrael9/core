#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_REDUCER_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_REDUCER_H

#include "EncounterObservationSourceAlgorithms.h"
#include "GroupRaidObservationTypes.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <tuple>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

enum class EncounterObservationReductionResult : std::uint8_t
{
    AcceptedComplete,
    AcceptedPartial,
    InvalidGroupObservation,
    InvalidSession,
    InvalidTimeWindow,
    TooManyPartitions,
    WrongGroup,
    EpochExhausted,
    StalePublication
};

inline bool EncounterObservationSampleAge(
    std::uint32_t nowMs, std::uint32_t sampleAtMs,
    std::uint32_t maxAgeMs, std::uint32_t& ageMs)
{
    if (!ObservationSampleIsNotOlder(nowMs, sampleAtMs))
        return false;
    ageMs = static_cast<std::uint32_t>(nowMs - sampleAtMs);
    return ageMs <= maxAgeMs;
}

// Encounter lifecycle is derived from the Group's exact expected Map set
// and authoritative Map activity, not from the independently Partial subject
// census. The Store emits Active from positive current activity (or preserves
// an already-active session through Unknown); it emits Ended only after every
// expected Map has fresh authoritative Inactive through the settle window.
// Callers still require the current Complete Group observation/Authority gate.
inline bool IsCurrentEncounterLifecycleObservation(
    EncounterObservationFrame const& observation,
    GroupIdentity const& expectedGroup,
    MembershipGeneration expectedMembership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    std::uint32_t ageMs = 0;
    return expectedGroup.IsValid() && expectedMembership.IsValid() &&
        observation.group == expectedGroup &&
        observation.membership == expectedMembership &&
        observation.encounter.IsValid() &&
        observation.encounter.group == expectedGroup &&
        observation.epoch.IsValid() &&
        IsValidObservationCompleteness(observation.completeness) &&
        observation.completeness != ObservationCompleteness::Unknown &&
        IsValidEncounterLifecycleState(observation.lifecycle) &&
        (observation.lifecycle == EncounterLifecycleState::Active ||
         observation.lifecycle == EncounterLifecycleState::Ended) &&
        EncounterObservationSampleAge(
            nowMs, observation.sampledAtMs, maxAgeMs, ageMs);
}

inline bool EncounterObservationPartitionLess(
    EncounterObservationPartition const& left,
    EncounterObservationPartition const& right)
{
    if (left.identity.mapId != right.identity.mapId)
        return left.identity.mapId < right.identity.mapId;
    if (left.identity.instanceId != right.identity.instanceId)
        return left.identity.instanceId < right.identity.instanceId;
    return left.identity.lifetimeGeneration < right.identity.lifetimeGeneration;
}

inline bool EncounterMapPartitionCursorMatches(
    EncounterMapPartitionCursor const& cursor,
    GroupIdentity const& group, MembershipGeneration membership,
    MapPartitionIdentity const& partition)
{
    return cursor.initialized && cursor.group == group &&
        cursor.membership == membership && cursor.partition == partition;
}

// Reduces Map-owned encounter source frames against the exact partition set in
// the already-reduced Group/Raid observation. Missing/stale/partial partitions
// make the result Partial; subjects from only fresh Complete partitions may
// remain visible, but consumers must not infer absence from a Partial frame.
inline EncounterObservationReductionResult ReduceEncounterObservation(
    GroupRaidObservation const& groupObservation,
    EncounterSessionView const& session,
    std::vector<EncounterMapPartitionCursor> const& sourcePartitions,
    std::uint32_t nowMs, std::uint32_t maxAgeMs, std::uint32_t maxSkewMs,
    EncounterObservationCursor& publicationCursor,
    EncounterObservationFrame& output)
{
    if (!groupObservation.group.IsValid() ||
        !groupObservation.membership.IsValid() ||
        !groupObservation.epoch.IsValid() ||
        !IsValidObservationCompleteness(groupObservation.completeness))
        return EncounterObservationReductionResult::InvalidGroupObservation;
    if (!session.hasIdentity || !session.identity.IsValid() ||
        session.identity.group != groupObservation.group ||
        !IsValidEncounterLifecycleState(session.lifecycle) ||
        session.lifecycle == EncounterLifecycleState::Unknown ||
        session.lifecycle == EncounterLifecycleState::Inactive)
        return EncounterObservationReductionResult::InvalidSession;
    if (maxAgeMs >= 0x80000000u || maxSkewMs >= 0x80000000u ||
        maxSkewMs > maxAgeMs)
        return EncounterObservationReductionResult::InvalidTimeWindow;
    if (sourcePartitions.size() > MaxEncounterObservationPartitions ||
        groupObservation.partitions.size() > MaxEncounterObservationPartitions)
        return EncounterObservationReductionResult::TooManyPartitions;

    for (std::size_t i = 0; i < groupObservation.partitions.size(); ++i)
    {
        GroupRaidObservationPartition const& expected =
            groupObservation.partitions[i];
        if (!expected.partition.IsValid() || !expected.epoch.IsValid())
            return EncounterObservationReductionResult::InvalidGroupObservation;
        for (std::size_t j = 0; j < i; ++j)
            if (groupObservation.partitions[j].partition ==
                expected.partition)
                return EncounterObservationReductionResult::InvalidGroupObservation;
    }
    if (publicationCursor.initialized &&
        (publicationCursor.group != groupObservation.group ||
         publicationCursor.encounter != session.identity))
        publicationCursor = EncounterObservationCursor();
    if (publicationCursor.initialized &&
        publicationCursor.epoch.value ==
            std::numeric_limits<std::uint64_t>::max())
        return EncounterObservationReductionResult::EpochExhausted;

    EncounterObservationFrame reduced;
    reduced.group = groupObservation.group;
    reduced.membership = groupObservation.membership;
    reduced.encounter = session.identity;
    reduced.sampledAtMs = nowMs;
    reduced.lifecycle = session.lifecycle;
    reduced.phaseKnown = false;
    reduced.phaseId = 0;
    bool complete = groupObservation.completeness ==
        ObservationCompleteness::Complete &&
        !groupObservation.partitions.empty();
    if (groupObservation.partitions.empty())
        reduced.issues |= EncounterObservationIssueMask(
            EncounterObservationIssue::MissingPartition);

    std::uint32_t groupAgeMs = 0;
    if (!EncounterObservationSampleAge(
            nowMs, groupObservation.sampledAtMs, maxAgeMs, groupAgeMs))
    {
        complete = false;
        reduced.issues |= EncounterObservationIssueMask(
            EncounterObservationIssue::InvalidGroupObservation);
    }

    std::uint32_t oldestAgeMs = groupAgeMs;
    std::uint32_t newestAgeMs = groupAgeMs;
    bool haveSourceSample = true;

    // The Group/Raid frame defines the complete expected Map set. A stale or
    // unusable partition in that frame cannot be omitted from this decision.
    for (GroupRaidObservationPartition const& expected :
         groupObservation.partitions)
    {
        EncounterObservationPartition stamp;
        stamp.identity = expected.partition;
        stamp.epoch = expected.epoch;
        stamp.sampledAtMs = expected.sampledAtMs;
        stamp.completeness = expected.completeness;
        stamp.fresh = expected.fresh;
        stamp.usable = false;

        if (!expected.partition.IsValid() || !expected.fresh ||
            !expected.usable ||
            expected.completeness != ObservationCompleteness::Complete)
        {
            complete = false;
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::IncompletePartition);
            reduced.partitions.push_back(stamp);
            continue;
        }

        std::size_t matchCount = 0;
        EncounterMapPartitionCursor const* match = nullptr;
        for (EncounterMapPartitionCursor const& source : sourcePartitions)
        {
            if (source.partition == expected.partition &&
                source.group == groupObservation.group)
            {
                ++matchCount;
                match = &source;
            }
        }
        if (matchCount != 1 || !match)
        {
            complete = false;
            reduced.issues |= EncounterObservationIssueMask(
                matchCount > 1 ? EncounterObservationIssue::DuplicatePartition
                               : EncounterObservationIssue::MissingPartition);
            reduced.partitions.push_back(stamp);
            continue;
        }

        stamp.epoch = match->epoch;
        stamp.sampledAtMs = match->sampledAtMs;
        stamp.subjectCount = static_cast<std::uint32_t>(match->subjects.size());
        stamp.completeness = match->completeness;
        std::uint32_t sourceAgeMs = 0;
        bool const sourceFresh = match->initialized &&
            match->group == groupObservation.group &&
            match->membership == groupObservation.membership &&
            match->partition == expected.partition &&
            EncounterObservationSampleAge(
                nowMs, match->sampledAtMs, maxAgeMs, sourceAgeMs);
        stamp.fresh = sourceFresh;
        if (!sourceFresh)
        {
            complete = false;
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::StalePartition);
            reduced.partitions.push_back(stamp);
            continue;
        }
        bool const sourceComplete = match->hasCompleteObservation &&
            match->completeness == ObservationCompleteness::Complete;
        if (!sourceComplete)
        {
            complete = false;
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::IncompletePartition);
        }

        // Activity knowledge is deliberately orthogonal to subject-set
        // completeness. Unknown activity cannot end an encounter, but it does
        // not invalidate a source that otherwise proves a complete census.
        stamp.usable = true;
        reduced.partitions.push_back(stamp);
        if (sourceAgeMs > oldestAgeMs)
            oldestAgeMs = sourceAgeMs;
        if (!haveSourceSample || sourceAgeMs < newestAgeMs)
            newestAgeMs = sourceAgeMs;
        haveSourceSample = true;
    }

    // Any source cursor not represented by the exact Group/Raid partition set
    // is stale, foreign or from a previous Map lifetime. Never merge it.
    for (EncounterMapPartitionCursor const& source : sourcePartitions)
    {
        bool expected = false;
        for (GroupRaidObservationPartition const& partition :
             groupObservation.partitions)
            if (source.partition == partition.partition)
            {
                expected = true;
                break;
            }
        if (!expected)
        {
            complete = false;
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::UnexpectedPartition);
        }
    }

    if (oldestAgeMs - newestAgeMs > maxSkewMs)
    {
        complete = false;
        reduced.issues |= EncounterObservationIssueMask(
            EncounterObservationIssue::SampleSkewExceeded);
        // Incoherent source samples are not exposed as one raid-wide view.
        for (EncounterObservationPartition& partition : reduced.partitions)
            partition.usable = false;
    }
    reduced.oldestSourceAgeMs = oldestAgeMs;
    reduced.newestSourceAgeMs = newestAgeMs;

    bool const coherent = oldestAgeMs - newestAgeMs <= maxSkewMs;
    if (coherent)
    {
        std::map<std::uint32_t, std::uint32_t> sourceSchemas;
        std::map<std::uint32_t, bool> conflictingSourceSchemas;
        typedef std::tuple<std::uint32_t, std::uint32_t,
            std::uint64_t, Guid> EncounterSubjectKey;
        std::map<EncounterSubjectKey, EncounterSubjectObservation> subjectsByGuid;
        std::map<EncounterSubjectKey, bool> duplicateSubjects;
        std::map<EncounterSubjectKey, EncounterSubjectRemovalObservation>
            removedSubjectsByKey;
        auto markRemovalHistoryTruncated =
            [&reduced](MapPartitionIdentity const& partition)
        {
            if (std::find(
                    reduced.removedSubjectPartitionsTruncated.begin(),
                    reduced.removedSubjectPartitionsTruncated.end(), partition) ==
                    reduced.removedSubjectPartitionsTruncated.end() &&
                reduced.removedSubjectPartitionsTruncated.size() <
                    MaxEncounterObservationPartitions)
                reduced.removedSubjectPartitionsTruncated.push_back(partition);
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::RemovedObjectHistoryTruncated);
        };
        for (EncounterObservationPartition const& stamp : reduced.partitions)
        {
            if (!stamp.usable)
                continue;

            EncounterMapPartitionCursor const* source = nullptr;
            for (EncounterMapPartitionCursor const& candidate : sourcePartitions)
                if (candidate.partition == stamp.identity &&
                    candidate.group == groupObservation.group)
                {
                    source = &candidate;
                    break;
                }
            if (!source)
                continue;

            EncounterObservationInstanceSourcePartition sourceValues;
            sourceValues.partition = source->partition;
            sourceValues.snapshot = source->instanceSources;
            // Bindings are derived only after all valid/deduplicated subjects
            // have been assembled below; validate the copied source value here.
            if (!sourceValues.partition.IsValid() ||
                !sourceValues.snapshot.IsValid())
            {
                reduced.issues |= EncounterObservationIssueMask(
                    EncounterObservationIssue::InvalidInstanceSource);
                sourceValues.snapshot = EncounterInstanceSourceSnapshot();
            }
            else if (sourceValues.snapshot.completeness !=
                     EncounterInstanceSourceCompleteness::Unknown)
            {
                std::uint32_t const sourceSetId =
                    sourceValues.snapshot.sourceSetId;
                auto const schema = sourceSchemas.find(sourceSetId);
                if (schema == sourceSchemas.end())
                    sourceSchemas.emplace(sourceSetId,
                        sourceValues.snapshot.schemaVersion);
                else if (schema->second !=
                         sourceValues.snapshot.schemaVersion)
                    conflictingSourceSchemas[sourceSetId] = true;
            }
            reduced.instanceSourcePartitions.push_back(sourceValues);

            for (EncounterMapObjectIdentity const& removed : source->removedObjects)
            {
                if (!removed.IsValid())
                {
                    complete = false;
                    reduced.issues |= EncounterObservationIssueMask(
                        EncounterObservationIssue::InvalidSubject);
                    continue;
                }
                EncounterSubjectKey const key(
                    source->partition.mapId,
                    source->partition.instanceId,
                    source->partition.lifetimeGeneration, removed.guid);
                EncounterSubjectRemovalObservation value;
                value.guid = removed.guid;
                value.entry = removed.entry;
                value.kind = removed.kind;
                value.sourcePartition = source->partition;
                if (removedSubjectsByKey.find(key) !=
                    removedSubjectsByKey.end())
                {
                    complete = false;
                    reduced.issues |= EncounterObservationIssueMask(
                        EncounterObservationIssue::DuplicateSubject);
                    continue;
                }
                // The Group-wide detached frame has the same 512-subject
                // bound as positive observations. Never let many Map-local
                // ledgers expand it beyond the contract; mark the exact
                // overflowing partition so Assignment Authority can fail
                // closed for targets from that Map lifetime.
                if (removedSubjectsByKey.size() >=
                    MaxEncounterObservationSubjects)
                {
                    markRemovalHistoryTruncated(source->partition);
                    continue;
                }
                removedSubjectsByKey.emplace(key, value);
            }
            if (source->removedObjectsTruncated)
                markRemovalHistoryTruncated(source->partition);

            for (EncounterSubjectObservation const& subject : source->subjects)
            {
                if (!IsEncounterSubjectObservationValidForPartition(
                        subject, source->partition))
                {
                    complete = false;
                    reduced.issues |= EncounterObservationIssueMask(
                        EncounterObservationIssue::InvalidSubject);
                    continue;
                }
                EncounterSubjectKey const key(
                    subject.sourcePartition.mapId,
                    subject.sourcePartition.instanceId,
                    subject.sourcePartition.lifetimeGeneration,
                    subject.guid);
                if (subjectsByGuid.find(key) != subjectsByGuid.end())
                {
                    duplicateSubjects[key] = true;
                    complete = false;
                    reduced.issues |= EncounterObservationIssueMask(
                        EncounterObservationIssue::DuplicateSubject);
                    continue;
                }
                subjectsByGuid.emplace(key, subject);
            }
        }

        // A provider ID denotes one schema contract across this Group frame.
        // If Map partitions disagree, retain the partition slots but replace
        // that provider's payloads with explicit Unknown values.
        for (auto const& conflict : conflictingSourceSchemas)
        {
            reduced.issues |= EncounterObservationIssueMask(
                EncounterObservationIssue::InstanceSourceSchemaConflict);
            for (EncounterObservationInstanceSourcePartition& sourceValues :
                 reduced.instanceSourcePartitions)
                if (sourceValues.snapshot.sourceSetId == conflict.first)
                    sourceValues.snapshot = EncounterInstanceSourceSnapshot();
        }
        std::sort(reduced.instanceSourcePartitions.begin(),
            reduced.instanceSourcePartitions.end(),
            [](EncounterObservationInstanceSourcePartition const& left,
               EncounterObservationInstanceSourcePartition const& right)
            {
                if (left.partition.mapId != right.partition.mapId)
                    return left.partition.mapId < right.partition.mapId;
                if (left.partition.instanceId != right.partition.instanceId)
                    return left.partition.instanceId < right.partition.instanceId;
                return left.partition.lifetimeGeneration <
                    right.partition.lifetimeGeneration;
            });

        for (auto const& duplicate : duplicateSubjects)
            subjectsByGuid.erase(duplicate.first);
        reduced.subjects.reserve(subjectsByGuid.size());
        for (auto const& subject : subjectsByGuid)
            reduced.subjects.push_back(subject.second);
        reduced.removedSubjects.reserve(removedSubjectsByKey.size());
        for (auto const& removed : removedSubjectsByKey)
            reduced.removedSubjects.push_back(removed.second);

        // Bind each curated source only to a positively observed Creature
        // with its exact entry in the same Map lifetime. A missing match is
        // Unknown because this subject census can be Partial.
        for (EncounterObservationInstanceSourcePartition& sourceValues :
             reduced.instanceSourcePartitions)
        {
            if (sourceValues.snapshot.completeness ==
                EncounterInstanceSourceCompleteness::Unknown)
                continue;

            for (EncounterInstanceSourceObservation const& sourceRow :
                 sourceValues.snapshot.sources)
            {
                EncounterInstanceSourceSubjectBinding binding;
                binding.sourceId = sourceRow.sourceId;
                std::size_t matchCount = 0;
                Guid matchedGuid = 0;
                EncounterSubjectObservation const* matchedSubject = nullptr;
                if (sourceRow.subjectEntry != 0)
                {
                    for (EncounterSubjectObservation const& subject : reduced.subjects)
                        if (subject.sourcePartition == sourceValues.partition &&
                            subject.kind == EncounterSubjectKind::Creature &&
                            subject.entry == sourceRow.subjectEntry)
                        {
                            ++matchCount;
                            matchedGuid = subject.guid;
                            matchedSubject = &subject;
                        }
                }
                if (matchCount == 1)
                {
                    binding.state =
                        EncounterInstanceSourceSubjectBindingState::Unique;
                    binding.subjectGuid = matchedGuid;
                    if (sourceRow.phaseEvidenceAuraSpellId != 0 &&
                        matchedSubject &&
                        (matchedSubject->validFields & EncounterSubjectHasAuras))
                        for (EncounterAuraObservation const& aura : matchedSubject->auras)
                            if (aura.spellId == sourceRow.phaseEvidenceAuraSpellId)
                            {
                                binding.observedPhaseId = sourceRow.positivePhaseId;
                                break;
                            }
                }
                else if (matchCount > 1)
                {
                    binding.state =
                        EncounterInstanceSourceSubjectBindingState::Ambiguous;
                }
                // Zero matches or no audited entry mapping stays Unknown.
                sourceValues.subjectBindings.push_back(binding);
            }

            std::vector<bool> progressStatesKnown;
            for (EncounterInstanceSourceObservation const& sourceRow :
                 sourceValues.snapshot.sources)
            {
                if (sourceRow.progressGroupId == 0)
                    continue;
                std::size_t progressIndex = 0;
                for (; progressIndex < sourceValues.progressGroups.size();
                     ++progressIndex)
                    if (sourceValues.progressGroups[progressIndex].progressGroupId ==
                        sourceRow.progressGroupId)
                        break;
                if (progressIndex == sourceValues.progressGroups.size())
                {
                    EncounterInstanceSourceProgressGroup progress;
                    progress.progressGroupId = sourceRow.progressGroupId;
                    sourceValues.progressGroups.push_back(progress);
                    progressStatesKnown.push_back(true);
                }

                EncounterInstanceSourceProgressGroup& progress =
                    sourceValues.progressGroups[progressIndex];
                ++progress.observedSourceCount;
                if (sourceRow.state == EncounterInstanceSourceState::Completed)
                    ++progress.observedCompletedCount;
                else if (sourceRow.state != EncounterInstanceSourceState::Unknown)
                    ++progress.observedNotCompletedCount;
                if (sourceRow.state == EncounterInstanceSourceState::Unknown)
                    progressStatesKnown[progressIndex] = false;
            }
            for (std::size_t i = 0; i < sourceValues.progressGroups.size(); ++i)
                sourceValues.progressGroups[i].complete =
                    sourceValues.snapshot.completeness ==
                        EncounterInstanceSourceCompleteness::Complete &&
                    progressStatesKnown[i];

            for (EncounterInstanceSourceObservation const& observer :
                 sourceValues.snapshot.sources)
            {
                if (observer.progressObserverGroupId == 0)
                    continue;
                EncounterInstanceSourceProgressGroup* progress = nullptr;
                for (EncounterInstanceSourceProgressGroup& candidate :
                     sourceValues.progressGroups)
                    if (candidate.progressGroupId == observer.progressObserverGroupId)
                    {
                        progress = &candidate;
                        break;
                    }
                if (!progress)
                    continue;

                EncounterInstanceSourceSubjectBinding const* binding = nullptr;
                for (EncounterInstanceSourceSubjectBinding const& candidate :
                     sourceValues.subjectBindings)
                    if (candidate.sourceId == observer.sourceId)
                    {
                        binding = &candidate;
                        break;
                    }
                if (!binding ||
                    binding->state != EncounterInstanceSourceSubjectBindingState::Unique)
                    continue;

                EncounterSubjectObservation const* subject = nullptr;
                for (EncounterSubjectObservation const& candidate : reduced.subjects)
                    if (candidate.sourcePartition == sourceValues.partition &&
                        candidate.guid == binding->subjectGuid &&
                        candidate.kind == EncounterSubjectKind::Creature)
                    {
                        subject = &candidate;
                        break;
                    }
                if (!subject ||
                    subject->alive != EncounterFactState::True ||
                    !(subject->validFields & EncounterSubjectHasAuras))
                    continue;

                std::size_t auraCount = 0;
                EncounterAuraObservation const* observerAura = nullptr;
                for (EncounterAuraObservation const& aura : subject->auras)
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
        }
    }

    reduced.completeness = complete
        ? ObservationCompleteness::Complete
        : ObservationCompleteness::Partial;

    if (publicationCursor.initialized &&
        publicationCursor.epoch.value ==
            std::numeric_limits<std::uint64_t>::max())
        return EncounterObservationReductionResult::EpochExhausted;
    EncounterObservationCursor next = publicationCursor;
    next.group = groupObservation.group;
    next.encounter = session.identity;
    next.epoch.value = next.initialized ? next.epoch.value + 1 : 1;
    next.initialized = true;
    reduced.epoch = next.epoch;
    publicationCursor = next;
    output = std::move(reduced);

    return output.completeness == ObservationCompleteness::Complete
        ? EncounterObservationReductionResult::AcceptedComplete
        : EncounterObservationReductionResult::AcceptedPartial;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
