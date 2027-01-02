#ifndef MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_AUTHORITY_H
#define MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_AUTHORITY_H

#include "EncounterObservationContract.h"
#include "GroupRaidObservationTypes.h"
#include "GroupRaidAssignmentTypes.h"
#include "GroupRaidObservedSpellAction.h"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <utility>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

class GroupRaidAssignmentAuthority
{
private:
    struct ObjectiveSubjectKey
    {
        MapPartitionIdentity partition;
        Guid guid = 0;

        bool operator<(ObjectiveSubjectKey const& other) const
        {
            if (partition.mapId != other.partition.mapId)
                return partition.mapId < other.partition.mapId;
            if (partition.instanceId != other.partition.instanceId)
                return partition.instanceId < other.partition.instanceId;
            if (partition.lifetimeGeneration != other.partition.lifetimeGeneration)
                return partition.lifetimeGeneration < other.partition.lifetimeGeneration;
            return guid < other.guid;
        }
    };

    struct ObjectiveEvidenceProgress
    {
        EncounterObjectiveCandidate definition;
        std::map<Guid, MemberBindingGeneration> contributors;
        bool satisfied = false;
    };

public:
    explicit GroupRaidAssignmentAuthority(GroupIdentity group) : m_group(group) {}

    GroupIdentity GetGroupIdentity() const { return m_group; }

    // Reconcile only a current, complete Group-wide Encounter lifecycle frame.
    // An Active successor retires objective work from older Encounter
    // generations; an authoritative Ended frame retires all outstanding
    // objective work and its partial positive-evidence ledger immediately.
    // Missing/Partial/Unknown Encounter frames must not call this method.
    AuthorityResult ReconcileEncounterLifecycle(
        EncounterIdentity const& encounter, bool active)
    {
        if (!encounter.IsValid() || encounter.group != m_group)
            return AuthorityResult::InvalidCandidate;

        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (!m_hasObservation || !m_observationUsable ||
            m_observation.completeness != ObservationCompleteness::Complete)
            return AuthorityResult::IncompleteObservation;

        if (m_hasEncounterLifecycle &&
            encounter != m_currentEncounter &&
            encounter.generation <= m_currentEncounter.generation)
            return AuthorityResult::StaleObservation;
        if (active && m_hasEncounterLifecycle &&
            encounter == m_currentEncounter && !m_currentEncounterActive)
            return AuthorityResult::StaleObservation;

        for (auto& pair : m_records)
        {
            AuthorizedAssignment& assignment = pair.second;
            AssignmentRecord const& lifecycle = assignment.lifecycle;
            if (!lifecycle.hasObjective || !lifecycle.hasEncounter ||
                !IsActiveAssignmentState(lifecycle.state))
                continue;
            bool const keepForCurrentEncounter =
                active && lifecycle.encounter == encounter;
            if (keepForCurrentEncounter)
                continue;
            CancelAssignmentLocked(assignment);
            m_slots.erase(assignment.slot);
        }

        for (auto it = m_objectiveEvidence.begin();
             it != m_objectiveEvidence.end();)
        {
            bool const keepForCurrentEncounter =
                active && it->first.encounter == encounter;
            if (!keepForCurrentEncounter)
                it = m_objectiveEvidence.erase(it);
            else
                ++it;
        }

        // A new Encounter identity owns a new subject-life ledger. Ended
        // also releases the ledger; a later Active frame must use a successor
        // generation and cannot reuse this one.
        if (!m_hasEncounterLifecycle || encounter != m_currentEncounter || !active)
        {
            m_knownDeadObjectiveSubjects.clear();
            m_knownRemovedObjectiveSubjects.clear();
            m_removedSubjectHistoryTruncatedPartitions.clear();
            m_objectiveSubjectLifeEpoch = ObservationEpoch();
        }

        m_currentEncounter = encounter;
        m_hasEncounterLifecycle = true;
        m_currentEncounterActive = active;
        return AuthorityResult::Accepted;
    }

    // Consume positive subject/lifecycle facts from exact current Map
    // lifetimes. Partial subject censuses can carry terminal removal events,
    // while missing subjects and GridUnload remain non-events.
    AuthorityResult ReconcileObjectiveSubjectLife(
        EncounterObservationFrame const& frame,
        std::uint32_t nowMs, std::uint32_t maxAgeMs)
    {
        if (maxAgeMs >= 0x80000000u)
            return AuthorityResult::InvalidCandidate;

        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        if (frame.group != m_group)
            return AuthorityResult::WrongGroup;
        if (frame.membership != m_observation.membership)
            return AuthorityResult::StaleMembership;
        if (!frame.encounter.IsValid() || frame.encounter.group != m_group ||
            !frame.epoch.IsValid() ||
            !IsValidObservationCompleteness(frame.completeness) ||
            frame.completeness == ObservationCompleteness::Unknown ||
            frame.lifecycle != EncounterLifecycleState::Active)
            return AuthorityResult::InvalidCandidate;
        if (!m_hasEncounterLifecycle || !m_currentEncounterActive ||
            frame.encounter != m_currentEncounter)
            return AuthorityResult::LifecycleRejected;
        if (!ObservationSampleIsNotOlder(nowMs, frame.sampledAtMs) ||
            static_cast<std::uint32_t>(nowMs - frame.sampledAtMs) > maxAgeMs)
            return AuthorityResult::IncompleteObservation;
        if (m_objectiveSubjectLifeEpoch.IsValid() &&
            frame.epoch.value <= m_objectiveSubjectLifeEpoch.value)
            return AuthorityResult::StaleObservation;
        if (frame.partitions.size() > MaxEncounterObservationPartitions ||
            frame.subjects.size() > MaxEncounterObservationSubjects ||
            frame.removedSubjects.size() > MaxEncounterObservationSubjects ||
            frame.removedSubjectPartitionsTruncated.size() >
                MaxEncounterObservationPartitions)
            return AuthorityResult::InvalidCandidate;

        auto sourcePartitionIsCurrent =
            [&](MapPartitionIdentity const& identity) -> bool
        {
            std::size_t encounterMatches = 0u;
            for (EncounterObservationPartition const& partition : frame.partitions)
            {
                if (partition.identity != identity)
                    continue;
                ++encounterMatches;
                if (!partition.IsValid() || !partition.fresh || !partition.usable ||
                    (frame.completeness == ObservationCompleteness::Complete &&
                     partition.completeness != ObservationCompleteness::Complete) ||
                    !ObservationSampleIsNotOlder(
                        frame.sampledAtMs, partition.sampledAtMs) ||
                    !ObservationSampleIsNotOlder(nowMs, partition.sampledAtMs) ||
                    static_cast<std::uint32_t>(
                        nowMs - partition.sampledAtMs) > maxAgeMs)
                    return false;
            }
            if (encounterMatches != 1u)
                return false;

            // MapId/InstanceId are reusable. Positive and terminal facts are
            // consumed only while the exact lifetime remains in the current
            // Complete Group observation.
            std::size_t groupMatches = 0u;
            for (GroupRaidObservationPartition const& partition :
                 m_observation.partitions)
                if (partition.partition == identity &&
                    partition.fresh && partition.usable &&
                    partition.completeness == ObservationCompleteness::Complete &&
                    ObservationSampleIsNotOlder(nowMs, partition.sampledAtMs) &&
                    static_cast<std::uint32_t>(
                        nowMs - partition.sampledAtMs) <= maxAgeMs)
                    ++groupMatches;
            return groupMatches == 1u;
        };

        // Validate every detached value before changing the ledger. A duplicate
        // or contradictory subject/removal pair fails closed independent of
        // input order.
        std::set<ObjectiveSubjectKey> uniqueSubjectKeys;
        for (EncounterSubjectObservation const& subject : frame.subjects)
        {
            ObjectiveSubjectKey const key = {
                subject.sourcePartition, subject.guid };
            if (!IsValidEncounterSubjectObservation(subject) ||
                !uniqueSubjectKeys.insert(key).second)
                return AuthorityResult::InvalidCandidate;
        }

        std::set<ObjectiveSubjectKey> uniqueRemovalKeys;
        for (EncounterSubjectRemovalObservation const& removed :
             frame.removedSubjects)
        {
            ObjectiveSubjectKey const key = {
                removed.sourcePartition, removed.guid };
            if (!removed.IsValid() || !uniqueRemovalKeys.insert(key).second ||
                uniqueSubjectKeys.find(key) != uniqueSubjectKeys.end())
                return AuthorityResult::InvalidCandidate;
        }

        std::vector<MapPartitionIdentity> uniqueTruncatedPartitions;
        for (MapPartitionIdentity const& partition :
             frame.removedSubjectPartitionsTruncated)
        {
            if (!partition.IsValid() ||
                std::find(uniqueTruncatedPartitions.begin(),
                          uniqueTruncatedPartitions.end(), partition) !=
                    uniqueTruncatedPartitions.end())
                return AuthorityResult::InvalidCandidate;
            uniqueTruncatedPartitions.push_back(partition);
        }

        auto retireSubjectEvidence =
            [&](MapPartitionIdentity const& partition, Guid subjectGuid)
        {
            for (auto it = m_objectiveEvidence.begin();
                 it != m_objectiveEvidence.end();)
            {
                if (it->first.encounter == frame.encounter &&
                    it->second.definition.subjectGuid == subjectGuid &&
                    it->second.definition.subjectPartition == partition &&
                    !it->second.satisfied)
                    it = m_objectiveEvidence.erase(it);
                else
                    ++it;
            }
        };
        auto cancelSubjectAssignments =
            [&](MapPartitionIdentity const& partition, Guid subjectGuid)
        {
            for (auto& pair : m_records)
            {
                AuthorizedAssignment& assignment = pair.second;
                AssignmentRecord& lifecycle = assignment.lifecycle;
                if (!assignment.hasObjective || !lifecycle.hasObjective ||
                    !IsActiveAssignmentState(lifecycle.state) ||
                    lifecycle.encounter != frame.encounter ||
                    assignment.objective.subjectPartition != partition ||
                    assignment.objective.subjectGuid != subjectGuid ||
                    assignment.slot.subjectGuid != subjectGuid)
                    continue;
                CancelAssignmentLocked(assignment);
                m_slots.erase(assignment.slot);
            }
        };
        auto cancelPartitionAssignments =
            [&](MapPartitionIdentity const& partition)
        {
            for (auto& pair : m_records)
            {
                AuthorizedAssignment& assignment = pair.second;
                AssignmentRecord& lifecycle = assignment.lifecycle;
                if (!assignment.hasObjective || !lifecycle.hasObjective ||
                    !IsActiveAssignmentState(lifecycle.state) ||
                    lifecycle.encounter != frame.encounter ||
                    assignment.objective.subjectPartition != partition)
                    continue;
                CancelAssignmentLocked(assignment);
                m_slots.erase(assignment.slot);
            }
        };
        auto retirePartitionEvidence =
            [&](MapPartitionIdentity const& partition)
        {
            for (auto it = m_objectiveEvidence.begin();
                 it != m_objectiveEvidence.end();)
            {
                if (it->first.encounter == frame.encounter &&
                    it->second.definition.subjectPartition == partition &&
                    !it->second.satisfied)
                    it = m_objectiveEvidence.erase(it);
                else
                    ++it;
            }
        };
        auto markPartitionRemovalHistoryTruncated =
            [&](MapPartitionIdentity const& partition)
        {
            if (std::find(
                    m_removedSubjectHistoryTruncatedPartitions.begin(),
                    m_removedSubjectHistoryTruncatedPartitions.end(),
                    partition) !=
                m_removedSubjectHistoryTruncatedPartitions.end())
                return;
            if (m_removedSubjectHistoryTruncatedPartitions.size() <
                MaxEncounterObservationPartitions)
                m_removedSubjectHistoryTruncatedPartitions.push_back(partition);
            // The source no longer has a complete terminal-removal ledger for
            // this Map lifetime. Fence all new objectives there and cancel
            // existing work once; unrelated Map partitions remain usable.
            retirePartitionEvidence(partition);
            cancelPartitionAssignments(partition);
        };

        // Any positively observed object proves that its own terminal-removal
        // fence is obsolete. Only a fresh explicit Creature Alive fact clears
        // the separate death fence.
        for (EncounterSubjectObservation const& subject : frame.subjects)
        {
            if (!sourcePartitionIsCurrent(subject.sourcePartition))
                continue;
            ObjectiveSubjectKey const key = {
                subject.sourcePartition, subject.guid };
            m_knownRemovedObjectiveSubjects.erase(key);

            if (subject.kind != EncounterSubjectKind::Creature ||
                (subject.alive != EncounterFactState::True &&
                 subject.alive != EncounterFactState::False))
                continue;

            if (subject.alive == EncounterFactState::True)
            {
                m_knownDeadObjectiveSubjects.erase(key);
                continue;
            }

            if (m_knownDeadObjectiveSubjects.size() <
                    MaxEncounterObservationSubjects * MaxEncounterObservationPartitions ||
                m_knownDeadObjectiveSubjects.find(key) !=
                    m_knownDeadObjectiveSubjects.end())
                m_knownDeadObjectiveSubjects.insert(key);

            retireSubjectEvidence(subject.sourcePartition, subject.guid);
            cancelSubjectAssignments(subject.sourcePartition, subject.guid);
        }

        // Terminal removals are positive lifecycle events, not an inference
        // from absence in a Partial census. Their keys include the exact Map
        // lifetime so the same GUID on another raid shard is independent.
        static std::size_t const MaxKnownRemovedObjectiveSubjects =
            MaxEncounterObservationSubjects * MaxEncounterObservationPartitions;
        for (EncounterSubjectRemovalObservation const& removed :
             frame.removedSubjects)
        {
            if (!sourcePartitionIsCurrent(removed.sourcePartition))
                continue;
            ObjectiveSubjectKey const key = {
                removed.sourcePartition, removed.guid };
            if (m_knownRemovedObjectiveSubjects.size() <
                    MaxKnownRemovedObjectiveSubjects ||
                m_knownRemovedObjectiveSubjects.find(key) !=
                    m_knownRemovedObjectiveSubjects.end())
                m_knownRemovedObjectiveSubjects.insert(key);
            else
            {
                // A saturated Authority fence cannot safely forget a removal.
                // Escalate to a per-Map fail-closed fence rather than dropping it.
                markPartitionRemovalHistoryTruncated(removed.sourcePartition);
                continue;
            }
            retireSubjectEvidence(removed.sourcePartition, removed.guid);
            cancelSubjectAssignments(removed.sourcePartition, removed.guid);
        }

        // Map-local registry overflow is sticky for the lifetime. Apply the
        // conservative cancellation only once per exact partition, and prevent
        // new objectives from being authorized there until that Map is retired.
        for (MapPartitionIdentity const& partition :
             uniqueTruncatedPartitions)
            if (sourcePartitionIsCurrent(partition))
                markPartitionRemovalHistoryTruncated(partition);

        // Forget fences for Map lifetimes no longer present in the current
        // Group partition set. A recycled MapId/InstanceId has a new generation.
        auto partitionStillCurrent = [&](MapPartitionIdentity const& identity)
        {
            for (GroupRaidObservationPartition const& partition :
                 m_observation.partitions)
                if (partition.partition == identity && partition.fresh &&
                    partition.usable &&
                    partition.completeness == ObservationCompleteness::Complete)
                    return true;
            return false;
        };
        for (auto it = m_knownRemovedObjectiveSubjects.begin();
             it != m_knownRemovedObjectiveSubjects.end();)
            if (!partitionStillCurrent(it->partition))
                it = m_knownRemovedObjectiveSubjects.erase(it);
            else
                ++it;
        for (auto it = m_knownDeadObjectiveSubjects.begin();
             it != m_knownDeadObjectiveSubjects.end();)
            if (!partitionStillCurrent(it->partition))
                it = m_knownDeadObjectiveSubjects.erase(it);
            else
                ++it;
        m_removedSubjectHistoryTruncatedPartitions.erase(
            std::remove_if(
                m_removedSubjectHistoryTruncatedPartitions.begin(),
                m_removedSubjectHistoryTruncatedPartitions.end(),
                [&](MapPartitionIdentity const& partition)
                { return !partitionStillCurrent(partition); }),
            m_removedSubjectHistoryTruncatedPartitions.end());

        m_objectiveSubjectLifeEpoch = frame.epoch;
        return AuthorityResult::Accepted;
    }

    // Only Complete, current Group-wide observations can authorize arbitration.
    // A Partial/Unknown update invalidates the previous decision context.
    AuthorityResult PublishObservation(GroupRaidObservation const& observation)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (!m_group.IsValid())
            return AuthorityResult::InvalidGroup;
        if (observation.group != m_group)
            return AuthorityResult::WrongGroup;
        if (!observation.membership.IsValid() || !observation.epoch.IsValid() ||
            !IsValidObservationCompleteness(observation.completeness) ||
            (observation.completeness == ObservationCompleteness::Complete &&
             !CompleteObservationIsWellFormed(observation)))
            return AuthorityResult::StaleObservation;
        if (m_hasObservation) {
            if (observation.membership.value < m_observation.membership.value)
                return AuthorityResult::StaleMembership;
            if (observation.epoch.value <= m_observation.epoch.value)
                return AuthorityResult::StaleObservation;
        }
        m_observation = observation;
        m_hasObservation = true;
        m_observationUsable =
            observation.completeness == ObservationCompleteness::Complete;
        m_arbitratedCurrentObservation = false;
        if (!m_observationUsable)
            CancelAllActiveLocked();
        else
            ReconcileAssignmentsLocked();
        return m_observationUsable ? AuthorityResult::Accepted :
            AuthorityResult::IncompleteObservation;
    }

    // Candidate ordering is deterministic across the whole Group: priority
    // descending, then owner GUID, subject GUID, responsibility and discriminator.
    // No subgroup/Map-local coordinator participates in arbitration.
    AuthorityResult Arbitrate(std::vector<AssignmentCandidate> candidates,
                              std::uint32_t nowMs,
                              std::vector<AuthorizedAssignment>& accepted)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        accepted.clear();
        if (m_retired)
            return AuthorityResult::Retired;
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        // The caller must submit the complete Group-wide candidate set exactly
        // once for this observation epoch. Per-Bot incremental arbitration
        // would make ownership depend on scheduler arrival order.
        if (m_arbitratedCurrentObservation)
            return AuthorityResult::AlreadyArbitrated;
        m_arbitratedCurrentObservation = true;
        ExpireAssignmentsLocked(nowMs);

        std::sort(candidates.begin(), candidates.end(),
            [](AssignmentCandidate const& a, AssignmentCandidate const& b) {
                if (a.priority != b.priority) return a.priority > b.priority;
                if (a.ownerGuid != b.ownerGuid) return a.ownerGuid < b.ownerGuid;
                if (a.slot.subjectGuid != b.slot.subjectGuid)
                    return a.slot.subjectGuid < b.slot.subjectGuid;
                if (a.slot.responsibility != b.slot.responsibility)
                    return static_cast<std::uint8_t>(a.slot.responsibility) <
                        static_cast<std::uint8_t>(b.slot.responsibility);
                if (a.slot.hasObjective != b.slot.hasObjective)
                    return a.slot.hasObjective < b.slot.hasObjective;
                if (a.slot.hasObjective && a.slot.objective != b.slot.objective)
                    return a.slot.objective < b.slot.objective;
                if (a.slot.discriminator != b.slot.discriminator)
                    return a.slot.discriminator < b.slot.discriminator;
                if (a.id.value != b.id.value)
                    return a.id.value < b.id.value;
                if (a.ownerBinding.value != b.ownerBinding.value)
                    return a.ownerBinding.value < b.ownerBinding.value;
                if (a.hasExpiry != b.hasExpiry)
                    return a.hasExpiry < b.hasExpiry;
                return a.expiresAtMs < b.expiresAtMs;
            });

        for (AssignmentCandidate const& candidate : candidates) {
            if (!candidate.ownerGuid || !candidate.slot.IsValid() ||
                !candidate.ownerBinding.IsValid() ||
                (candidate.slot.responsibility == AssignmentResponsibility::Healer &&
                 (!candidate.healSpellId || !candidate.healCoverageAmount)) ||
                (candidate.hasExpiry &&
                 AssignmentDeadlineReached(nowMs, candidate.expiresAtMs)))
                continue;
            if (!OwnerIsCurrentBot(candidate.ownerGuid, candidate.ownerBinding) ||
                (candidate.hasObjective &&
                 (ObjectiveOwnerIsKnownDeadLocked(
                      candidate.ownerGuid, candidate.ownerBinding) ||
                  ObjectiveSubjectIsKnownDeadLocked(
                      candidate.objective.identity,
                      candidate.objective.subjectPartition,
                      candidate.objective.subjectGuid))))
                continue;

            AssignmentId id = candidate.id;
            bool const generatedId = !id.IsValid();
            if (generatedId)
            {
                while (m_nextId && m_records.find(m_nextId) != m_records.end())
                {
                    ++m_nextId;
                    if (!m_nextId)
                        m_nextId = 0;
                }
                if (!m_nextId)
                    return AuthorityResult::IdExhausted;
                id.value = m_nextId;
            }
            if (m_records.find(id.value) != m_records.end() ||
                m_slots.find(candidate.slot) != m_slots.end())
                continue;

            if (candidate.hasObjective)
            {
                if (!IsObjectiveCandidateCurrentLocked(candidate, candidates, nowMs) ||
                    !ObjectiveDefinitionMatchesExistingLocked(candidate.objective) ||
                    HasActiveObjectiveOwnerLocked(
                        candidate.objective.identity, candidate.ownerGuid) ||
                    ObjectiveSeatAlreadySatisfiedLocked(candidate.slot) ||
                    ObjectiveEvidenceSatisfiedLocked(candidate.objective.identity))
                    continue;
                // All candidate, owner, slot and AssignmentId checks have passed.
                // Only now may a newer generation retire older active work/evidence.
                RetireSupersededObjectiveAssignmentsLocked(
                    candidate.objective.identity);
                RetireSupersededObjectiveEvidenceLocked(
                    candidate.objective.identity);
            }
            else if (candidate.slot.hasObjective ||
                     !candidate.objective.identity.IsEmpty())
                continue;

            AuthorizedAssignment item;
            bool const hasEncounter = candidate.hasObjective;
            EncounterIdentity const encounter = hasEncounter
                ? candidate.objective.identity.encounter : EncounterIdentity();
            bool assignmentHasExpiry = candidate.hasExpiry;
            std::uint32_t assignmentExpiresAtMs = candidate.expiresAtMs;
            if (candidate.hasObjective)
            {
                std::uint32_t const maximumLeaseAtMs =
                    nowMs + MaxAssignmentLeaseDurationMs;
                assignmentHasExpiry = true;
                assignmentExpiresAtMs = maximumLeaseAtMs;
                if (candidate.hasExpiry &&
                    static_cast<std::uint32_t>(candidate.expiresAtMs - nowMs) <
                        static_cast<std::uint32_t>(assignmentExpiresAtMs - nowMs))
                    assignmentExpiresAtMs = candidate.expiresAtMs;
                if (candidate.objective.hasDeadline &&
                    static_cast<std::uint32_t>(
                        candidate.objective.deadlineAtMs - nowMs) <
                        static_cast<std::uint32_t>(assignmentExpiresAtMs - nowMs))
                    assignmentExpiresAtMs = candidate.objective.deadlineAtMs;
            }
            if (!InitializeAssignmentProposal(item.lifecycle, m_group,
                    m_observation.membership, hasEncounter, encounter,
                    id, AssignmentGeneration{1}, m_observation.epoch,
                    assignmentHasExpiry, assignmentExpiresAtMs,
                    candidate.hasObjective
                        ? candidate.objective.identity
                        : EncounterObjectiveIdentity()))
                continue;
            item.slot = candidate.slot;
            item.ownerBinding = candidate.ownerBinding;
            item.priority = candidate.priority;
            item.healSpellId = candidate.healSpellId;
            item.healCoverageAmount = candidate.healCoverageAmount;
            item.healManaCost = candidate.healManaCost;
            item.healCastTimeMs = candidate.healCastTimeMs;
            item.hasObjective = candidate.hasObjective;
            item.objective = candidate.objective;

            AssignmentEvent assign;
            assign.kind = AssignmentEventKind::Assign;
            assign.group = m_group;
            assign.membership = m_observation.membership;
            assign.hasEncounter = hasEncounter;
            assign.encounter = encounter;
            assign.hasObjective = item.lifecycle.hasObjective;
            assign.objective = item.lifecycle.objective;
            assign.id = id;
            assign.generation = item.lifecycle.generation;
            assign.newOwnerGuid = candidate.ownerGuid;
            if (ApplyAssignmentEvent(item.lifecycle, assign) !=
                AssignmentApplyResult::Applied)
                continue;
            if (generatedId)
            {
                ++m_nextId;
                if (!m_nextId)
                    m_nextId = 0;
            }

            m_records[id.value] = item;
            m_slots[item.slot] = id.value;
            accepted.push_back(item);
        }
        return AuthorityResult::Accepted;
    }

    // The authority serializes lifecycle transitions. Transfer changes owner
    // and AssignmentGeneration in the same critical section (atomic handoff).
    AuthorityResult ApplyEvent(AssignmentEvent const& event,
                               MemberBindingGeneration newOwnerBinding =
                                   MemberBindingGeneration())
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (event.group != m_group)
            return AuthorityResult::WrongGroup;
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        if (event.membership != m_observation.membership)
            return AuthorityResult::StaleMembership;
        // This transition is reachable only from validated World evidence
        // inside the Authority, never through the owner/event ingress API.
        if (event.kind == AssignmentEventKind::SatisfyByEvidence)
            return AuthorityResult::LifecycleRejected;
        auto it = m_records.find(event.id.value);
        if (it == m_records.end())
            return AuthorityResult::MissingAssignment;
        AuthorizedAssignment& assignment = it->second;
        if (event.kind != AssignmentEventKind::Expire &&
            ExpireAssignmentLocked(assignment, event.nowMs))
            return AuthorityResult::Expired;
        if (event.actorGuid) {
            if (!event.actorBinding.IsValid() ||
                event.actorBinding != assignment.ownerBinding ||
                !OwnerIsCurrentBot(event.actorGuid, event.actorBinding))
                return AuthorityResult::StaleOwnerBinding;
        } else if (event.actorBinding.IsValid()) {
            // Authority-originated transitions must not impersonate a Bot
            // actor binding (including stale bindings from an earlier session).
            return AuthorityResult::LifecycleRejected;
        }
        if (event.kind == AssignmentEventKind::BindAction &&
            (!event.actionTargetGuid ||
             event.actionTargetGuid != assignment.slot.subjectGuid))
            return AuthorityResult::LifecycleRejected;
        // A Heal assignment is a typed coverage responsibility, not merely a
        // target lock. Its Core action must use the exact direct-Heal profile
        // that was arbitrated into this slot; a different friendly spell must
        // never be attached to the Heal lifecycle by a stale/misrouted caller.
        if (event.kind == AssignmentEventKind::BindAction &&
            assignment.slot.responsibility == AssignmentResponsibility::Healer &&
            (!assignment.healSpellId ||
             event.actionSpellId != assignment.healSpellId))
            return AuthorityResult::LifecycleRejected;
        if (event.kind == AssignmentEventKind::RenewLease &&
            assignment.hasObjective && assignment.objective.hasDeadline &&
            AssignmentDeadlineReached(
                event.leaseUntilMs, assignment.objective.deadlineAtMs) &&
            event.leaseUntilMs != assignment.objective.deadlineAtMs)
            return AuthorityResult::InvalidLease;
        AssignmentRecord next = assignment.lifecycle;
        AssignmentApplyResult result = ApplyAssignmentEvent(next, event);
        if (result == AssignmentApplyResult::Duplicate)
            return AuthorityResult::Duplicate;
        if (result == AssignmentApplyResult::GenerationExhausted)
            return AuthorityResult::GenerationExhausted;
        if (result == AssignmentApplyResult::InvalidLease)
            return AuthorityResult::InvalidLease;
        if (result == AssignmentApplyResult::StaleLease)
            return AuthorityResult::StaleLease;
        if (result != AssignmentApplyResult::Applied)
            return AuthorityResult::LifecycleRejected;
        if (event.kind == AssignmentEventKind::Transfer) {
            if (!newOwnerBinding.IsValid() ||
                !OwnerIsCurrentBot(event.newOwnerGuid, newOwnerBinding))
                return AuthorityResult::OwnerUnavailable;
            assignment.ownerBinding = newOwnerBinding;
        }
        assignment.lifecycle = next;
        if (IsTerminalAssignmentState(next.state))
            m_slots.erase(assignment.slot);
        return AuthorityResult::Accepted;
    }

    bool CopyAssignment(AssignmentId id, AuthorizedAssignment& out) const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired) return false;
        auto it = m_records.find(id.value);
        if (it == m_records.end()) return false;
        out = it->second;
        return true;
    }

    // Copy the current Group-wide Heal reservations as value-only coverage.
    // The returned set is bounded by the 40-member roster and contains only
    // live owner bindings whose advertised spell profile still supports the
    // exact assigned direct-Heal spell. It is safe for the World-thread
    // candidate producer; no Map-owned Core object crosses this boundary.
    bool CopyActiveHealAssignments(
        std::uint32_t nowMs,
        std::vector<AuthorizedAssignment>& output) const
    {
        output.clear();
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired || !m_observationUsable)
            return false;

        for (auto const& pair : m_records)
        {
            AuthorizedAssignment const& assignment = pair.second;
            AssignmentRecord const& lifecycle = assignment.lifecycle;
            if (assignment.slot.responsibility != AssignmentResponsibility::Healer ||
                !IsActiveAssignmentState(lifecycle.state) ||
                lifecycle.group != m_group ||
                lifecycle.membership != m_observation.membership ||
                !lifecycle.IsValid() ||
                !assignment.ownerBinding.IsValid() ||
                !assignment.healSpellId || !assignment.healCoverageAmount ||
                (lifecycle.hasExpiry &&
                 AssignmentDeadlineReached(nowMs, lifecycle.expiresAtMs)) ||
                !OwnerIsCurrentBot(lifecycle.ownerGuid, assignment.ownerBinding))
                continue;

            GroupRaidObservationMember const* owner = nullptr;
            GroupRaidObservationMember const* target = nullptr;
            for (GroupRaidObservationMember const& member : m_observation.members)
            {
                if (member.rosterMember.guid == lifecycle.ownerGuid)
                    owner = &member;
                if (member.rosterMember.guid == assignment.slot.subjectGuid)
                    target = &member;
            }
            if (!owner || !target || !owner->hasMapObservation ||
                !target->hasMapObservation ||
                owner->completeness != ObservationCompleteness::Complete ||
                target->completeness != ObservationCompleteness::Complete ||
                owner->rosterMember.participantKind != GroupParticipantKind::Bot ||
                !owner->mapObservation.alive ||
                !target->mapObservation.alive ||
                owner->partition.mapId != target->partition.mapId ||
                owner->partition.instanceId != target->partition.instanceId ||
                owner->partition.lifetimeGeneration !=
                    target->partition.lifetimeGeneration ||
                !(owner->mapObservation.validFields & MemberFieldHealerIdentity) ||
                !(owner->mapObservation.validFields & MemberFieldHealSpellProfiles) ||
                !(owner->mapObservation.validFields & MemberFieldHealthResources) ||
                !(target->mapObservation.validFields & MemberFieldHealthResources) ||
                !owner->mapObservation.isHealerBot)
                continue;

            bool hasAssignedSpell = false;
            for (MapMemberDirectHealSpellProfile const& profile :
                     owner->mapObservation.directHealSpellProfiles)
                if (profile.spellId == assignment.healSpellId &&
                    profile.supportedSingleTargetDirect && profile.IsValid() &&
                    (lifecycle.state == AssignmentState::InFlight ||
                     profile.manaCost <= owner->mapObservation.power))
                {
                    hasAssignedSpell = true;
                    break;
                }
            if (!hasAssignedSpell)
                continue;

            if (output.size() >= MaxGroupRaidMembers)
            {
                output.clear();
                return false;
            }
            output.push_back(assignment);
        }
        return true;
    }

    // Copy current Group-wide objective seats as detached values. A row is
    // exportable only while its objective/slot/lifecycle, owner binding and
    // short lease are exact and current in this Authority's latest observation.
    bool CopyActiveObjectiveAssignments(
        std::uint32_t nowMs, std::vector<AuthorizedAssignment>& output) const
    {
        output.clear();
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired || !m_observationUsable)
            return false;

        std::set<std::pair<EncounterObjectiveIdentity, Guid>> seenOwners;
        std::set<std::pair<EncounterObjectiveIdentity, std::uint32_t>> seenSeats;
        std::size_t const maximumRows =
            MaxGroupRaidMembers * MaxEncounterObjectivesPerGroup;
        for (auto const& pair : m_records)
        {
            AuthorizedAssignment const& assignment = pair.second;
            AssignmentRecord const& lifecycle = assignment.lifecycle;
            bool const objectiveTagged = assignment.hasObjective ||
                assignment.slot.hasObjective || lifecycle.hasObjective;
            if (!objectiveTagged || !IsActiveAssignmentState(lifecycle.state))
                continue;

            if (!assignment.hasObjective || !assignment.slot.hasObjective ||
                !lifecycle.hasObjective || !lifecycle.hasEncounter ||
                !lifecycle.IsValid() || !assignment.slot.IsValid() ||
                !assignment.objective.IsValid() ||
                assignment.objective.identity != assignment.slot.objective ||
                assignment.objective.identity != lifecycle.objective ||
                assignment.objective.identity.encounter != lifecycle.encounter ||
                assignment.objective.identity.encounter.group != m_group ||
                assignment.slot.subjectGuid != assignment.objective.subjectGuid ||
                assignment.slot.discriminator >= assignment.objective.maximumActorCount ||
                (assignment.slot.responsibility != AssignmentResponsibility::EncounterMechanic &&
                 assignment.slot.responsibility != AssignmentResponsibility::WorldInteraction) ||
                !assignment.ownerBinding.IsValid() ||
                lifecycle.group != m_group ||
                lifecycle.membership != m_observation.membership)
            {
                output.clear();
                return false;
            }

            if ((lifecycle.hasExpiry &&
                 AssignmentDeadlineReached(nowMs, lifecycle.expiresAtMs)) ||
                assignment.objective.IsExpired(nowMs) ||
                !OwnerIsCurrentBot(lifecycle.ownerGuid, assignment.ownerBinding))
                continue;

            std::pair<EncounterObjectiveIdentity, Guid> const ownerKey(
                assignment.objective.identity, lifecycle.ownerGuid);
            std::pair<EncounterObjectiveIdentity, std::uint32_t> const seatKey(
                assignment.objective.identity, assignment.slot.discriminator);
            if (!lifecycle.ownerGuid || !seenOwners.insert(ownerKey).second ||
                !seenSeats.insert(seatKey).second || output.size() >= maximumRows)
            {
                output.clear();
                return false;
            }
            output.push_back(assignment);
        }
        return true;
    }
    // Consume only current, positive, Group-wide spell-action evidence.
    // The ledger counts distinct stable actor GUIDs, not casts: repeat actions
    // by one actor can never satisfy multiple required-actor seats.
    AuthorityResult SettleObservedSpellActionEvidence(
        EncounterObjectiveCandidate const& objective,
        EncounterObservationFrame const& encounterObservation,
        GroupRaidObservedSpellActionFrame const& frame,
        std::uint32_t nowMs, std::uint32_t maxAgeMs,
        std::uint8_t& distinctContributorCount,
        bool& objectiveSatisfied)
    {
        distinctContributorCount = 0u;
        objectiveSatisfied = false;
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (!m_hasObservation || !m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        if (m_hasEncounterLifecycle &&
            (!m_currentEncounterActive ||
             objective.identity.encounter != m_currentEncounter))
            return AuthorityResult::LifecycleRejected;
        if (!objective.IsValid() ||
            objective.successEvidence.kind !=
                EncounterObjectiveEvidenceKind::ObservedSpellAction ||
            objective.identity.encounter.group != m_group)
            return AuthorityResult::InvalidCandidate;
        if (ObjectiveSubjectIsKnownDeadLocked(
                objective.identity, objective.subjectPartition,
                objective.subjectGuid) ||
            !ObjectiveSubjectPartitionIsCurrentLocked(
                objective.subjectPartition))
            return AuthorityResult::LifecycleRejected;
        if (objective.sourceObservationEpoch != m_observation.epoch ||
            frame.groupObservationEpoch != m_observation.epoch)
            return AuthorityResult::StaleObservation;
        if (frame.group != m_group)
            return AuthorityResult::WrongGroup;
        if (frame.membership != m_observation.membership ||
            encounterObservation.membership != m_observation.membership)
            return AuthorityResult::StaleMembership;
        if (!frame.IsValid() ||
            frame.encounter != objective.identity.encounter ||
            encounterObservation.group != m_group ||
            encounterObservation.encounter != frame.encounter ||
            encounterObservation.encounter != objective.identity.encounter ||
            frame.encounterObservationEpoch != encounterObservation.epoch)
            return AuthorityResult::InvalidCandidate;
        if (maxAgeMs >= 0x80000000u ||
            !GroupRaidObservedSpellActionSampleIsFresh(
                nowMs, m_observation.sampledAtMs, maxAgeMs) ||
            encounterObservation.lifecycle != EncounterLifecycleState::Active ||
            encounterObservation.completeness != ObservationCompleteness::Complete ||
            encounterObservation.partitions.empty() ||
            encounterObservation.oldestSourceAgeMs > maxAgeMs ||
            !GroupRaidObservedSpellActionSampleIsFresh(
                nowMs, encounterObservation.sampledAtMs, maxAgeMs) ||
            !GroupRaidObservedSpellActionSampleIsFresh(
                nowMs, frame.sampledAtMs, maxAgeMs))
            return AuthorityResult::IncompleteObservation;
        if (objective.IsExpired(nowMs))
            return AuthorityResult::Expired;

        for (EncounterObservationPartition const& partition :
             encounterObservation.partitions)
        {
            if (!partition.IsValid() || !partition.fresh || !partition.usable ||
                partition.completeness != ObservationCompleteness::Complete ||
                !GroupRaidObservedSpellActionSampleIsFresh(
                    nowMs, partition.sampledAtMs, maxAgeMs))
                return AuthorityResult::IncompleteObservation;
            bool groupPartitionFound = false;
            for (GroupRaidObservationPartition const& groupPartition :
                 m_observation.partitions)
                if (groupPartition.partition == partition.identity &&
                    groupPartition.fresh && groupPartition.usable &&
                    groupPartition.completeness == ObservationCompleteness::Complete &&
                    GroupRaidObservedSpellActionSampleIsFresh(
                        nowMs, groupPartition.sampledAtMs, maxAgeMs))
                {
                    groupPartitionFound = true;
                    break;
                }
            if (!groupPartitionFound)
                return AuthorityResult::InvalidCandidate;
        }

        bool subjectObserved = false;
        for (GroupRaidObservationMember const& member : m_observation.members)
            if (member.rosterMember.guid == objective.subjectGuid &&
                member.partition == objective.subjectPartition &&
                member.completeness == ObservationCompleteness::Complete &&
                member.hasMapObservation &&
                member.mapObservation.IsValid() &&
                member.mapObservation.memberGuid == objective.subjectGuid)
            {
                subjectObserved = true;
                break;
            }
        for (EncounterSubjectObservation const& subject :
             encounterObservation.subjects)
            if (subject.guid == objective.subjectGuid &&
                subject.sourcePartition == objective.subjectPartition &&
                subject.entry && subject.kind != EncounterSubjectKind::Unknown)
            {
                for (EncounterObservationPartition const& partition :
                     encounterObservation.partitions)
                    if (partition.identity == subject.sourcePartition)
                    {
                        subjectObserved = true;
                        break;
                    }
                if (subjectObserved)
                    break;
            }
        if (!subjectObserved)
            return AuthorityResult::InvalidCandidate;

        // A new active Encounter replaces old encounter evidence. Expired
        // objectives and superseded generations are also pruned before the
        // fixed 40-objective per-Group bound is enforced.
        for (auto it = m_objectiveEvidence.begin();
             it != m_objectiveEvidence.end();)
            if (it->second.definition.IsExpired(nowMs) ||
                it->first.encounter != objective.identity.encounter)
                it = m_objectiveEvidence.erase(it);
            else
                ++it;
        for (auto const& entry : m_objectiveEvidence)
            if (SameLogicalObjective(entry.first, objective.identity) &&
                entry.first.generation > objective.identity.generation)
                return AuthorityResult::StaleObservation;
        RetireSupersededObjectiveEvidenceLocked(objective.identity);

        auto progressIt = m_objectiveEvidence.find(objective.identity);
        if (progressIt != m_objectiveEvidence.end() &&
            !SameEncounterObjectiveDefinition(
                progressIt->second.definition, objective))
            return AuthorityResult::InvalidCandidate;
        if (progressIt == m_objectiveEvidence.end())
        {
            if (m_objectiveEvidence.size() >= MaxEncounterObjectivesPerGroup)
                return AuthorityResult::InvalidCandidate;
            ObjectiveEvidenceProgress progress;
            progress.definition = objective;
            progressIt = m_objectiveEvidence.emplace(
                objective.identity, progress).first;
        }
        else
            progressIt->second.definition = objective;

        ObjectiveEvidenceProgress& progress = progressIt->second;
        bool addedContributor = false;
        bool refreshedContributorBinding = false;
        if (!progress.satisfied)
        {
            // Map observer callback arrival order is not a tactical ordering.
            // Sort all current positive contributors before filling the
            // objective's remaining seats so Map fan-out/order cannot choose
            // a different set of owners for the same World-frame evidence.
            std::vector<GroupRaidObservedSpellAction const*> eligibleActions;
            for (GroupRaidObservedSpellAction const& action : frame.actions)
                if (GroupRaidObservedSpellActionMatchesObjective(
                        frame, action, objective) &&
                    GroupRaidObservedSpellActionSourceIsCurrent(
                        m_observation, frame, action, nowMs, maxAgeMs))
                    eligibleActions.push_back(&action);

            std::sort(eligibleActions.begin(), eligibleActions.end(),
                [](GroupRaidObservedSpellAction const* left,
                   GroupRaidObservedSpellAction const* right)
                {
                    if (left->actorGuid != right->actorGuid)
                        return left->actorGuid < right->actorGuid;
                    if (left->spellRuntimeId != right->spellRuntimeId)
                        return left->spellRuntimeId < right->spellRuntimeId;
                    return left->targetGuid < right->targetGuid;
                });

            for (GroupRaidObservedSpellAction const* action : eligibleActions)
            {
                auto contributor = progress.contributors.find(action->actorGuid);
                if (contributor == progress.contributors.end())
                {
                    progress.contributors.insert(std::make_pair(
                        action->actorGuid, action->actorBindingGeneration));
                    addedContributor = true;
                }
                else if (contributor->second != action->actorBindingGeneration)
                {
                    // A rebinding does not create a second contributor, but
                    // the current binding must be retained for seat settlement.
                    contributor->second = action->actorBindingGeneration;
                    refreshedContributorBinding = true;
                }
                if (progress.contributors.size() >= objective.requiredActorCount)
                    break;
            }
        }

        distinctContributorCount = static_cast<std::uint8_t>(
            std::min<std::size_t>(
                progress.contributors.size(), MaxEncounterObjectiveActors));
        bool const newlySatisfied = !progress.satisfied &&
            progress.contributors.size() >= objective.requiredActorCount;
        if (newlySatisfied)
        {
            progress.satisfied = true;
            for (auto& pair : m_records)
            {
                AuthorizedAssignment& assignment = pair.second;
                AssignmentRecord& lifecycle = assignment.lifecycle;
                if (!lifecycle.hasObjective ||
                    lifecycle.objective != objective.identity ||
                    !IsActiveAssignmentState(lifecycle.state))
                    continue;
                // Evidence cannot settle an assignment whose own lease has
                // already elapsed, even when the objective remains active.
                if (ExpireAssignmentLocked(assignment, nowMs))
                    continue;

                auto contributor = progress.contributors.find(
                    lifecycle.ownerGuid);
                bool const exactBotContributor =
                    contributor != progress.contributors.end() &&
                    contributor->second == assignment.ownerBinding &&
                    !lifecycle.executionActionId;
                if (exactBotContributor)
                {
                    AssignmentEvent evidence;
                    evidence.kind = AssignmentEventKind::SatisfyByEvidence;
                    evidence.group = lifecycle.group;
                    evidence.membership = lifecycle.membership;
                    evidence.hasEncounter = lifecycle.hasEncounter;
                    evidence.encounter = lifecycle.encounter;
                    evidence.hasObjective = lifecycle.hasObjective;
                    evidence.objective = lifecycle.objective;
                    evidence.id = lifecycle.id;
                    evidence.generation = lifecycle.generation;
                    evidence.nowMs = nowMs;
                    AssignmentRecord next = lifecycle;
                    if (ApplyAssignmentEvent(next, evidence) ==
                        AssignmentApplyResult::Applied)
                    {
                        lifecycle = next;
                        m_slots.erase(assignment.slot);
                        continue;
                    }
                }

                // A Human contribution, a non-owner Bot contribution, or a
                // Bot with an unrelated bound Core action can complete the
                // objective, but it must not impersonate this seat's owner
                // terminal. Retire the remaining responsibility through the
                // normal authority cancellation path.
                CancelAssignmentLocked(assignment);
                m_slots.erase(assignment.slot);
            }
        }

        objectiveSatisfied = progress.satisfied;
        return addedContributor || refreshedContributorBinding || newlySatisfied
            ? AuthorityResult::Accepted
            : AuthorityResult::Duplicate;
    }


    // pointers cross the World/Map boundary. InFlight and terminal work is not
    // redelivered, and the per-Bot result is bounded by the maximum Group size.
    bool CopyPendingAssignmentsForOwner(
        Guid ownerGuid, MemberBindingGeneration ownerBinding,
        std::uint32_t nowMs,
        std::vector<AuthorizedAssignment>& output) const
    {
        output.clear();
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired || !m_observationUsable ||
            !OwnerIsCurrentBot(ownerGuid, ownerBinding))
            return false;

        for (auto const& pair : m_records) {
            AuthorizedAssignment const& assignment = pair.second;
            AssignmentState const state = assignment.lifecycle.state;
            if (assignment.lifecycle.ownerGuid != ownerGuid ||
                assignment.ownerBinding != ownerBinding ||
                (state != AssignmentState::Assigned &&
                 state != AssignmentState::Transferred) ||
                assignment.lifecycle.group != m_group ||
                assignment.lifecycle.membership != m_observation.membership ||
                !assignment.lifecycle.IsValid() ||
                (assignment.lifecycle.hasExpiry &&
                 AssignmentDeadlineReached(nowMs,
                     assignment.lifecycle.expiresAtMs)))
                continue;

            if (output.size() >= MaxGroupRaidMembers) {
                output.clear();
                return false;
            }
            output.push_back(assignment);
        }
        return true;
    }

    // Copy only active InFlight work belonging to this exact live Bot
    // binding. The Map-thread executor renews or terminates these rows after
    // rechecking the local Core actor/subject; no Core pointer crosses threads.
    bool CopyInFlightAssignmentsForOwner(
        Guid ownerGuid, MemberBindingGeneration ownerBinding,
        std::uint32_t nowMs,
        std::vector<AuthorizedAssignment>& output) const
    {
        output.clear();
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired || !m_observationUsable ||
            !OwnerIsCurrentBot(ownerGuid, ownerBinding))
            return false;

        for (auto const& pair : m_records) {
            AuthorizedAssignment const& assignment = pair.second;
            AssignmentRecord const& lifecycle = assignment.lifecycle;
            if (lifecycle.ownerGuid != ownerGuid ||
                assignment.ownerBinding != ownerBinding ||
                lifecycle.state != AssignmentState::InFlight ||
                lifecycle.group != m_group ||
                lifecycle.membership != m_observation.membership ||
                !lifecycle.IsValid() ||
                (lifecycle.hasExpiry &&
                 AssignmentDeadlineReached(nowMs, lifecycle.expiresAtMs)))
                continue;

            if (output.size() >= MaxGroupRaidMembers) {
                output.clear();
                return false;
            }
            output.push_back(assignment);
        }
        return true;
    }

    AuthorityResult BindInFlightHealAction(
        GroupIdentity const& group, MembershipGeneration membership,
        ObservationEpoch observationEpoch, Guid ownerGuid,
        MemberBindingGeneration ownerBinding, Guid targetGuid,
        std::uint32_t spellId, std::uint64_t actionId,
        std::uint32_t nowMs, AuthorizedAssignment& bound)
    {
        bound = AuthorizedAssignment();
        if (!group.IsValid() || !membership.IsValid() ||
            !observationEpoch.IsValid() || !ownerGuid ||
            !ownerBinding.IsValid() || !targetGuid || !spellId || !actionId)
            return AuthorityResult::InvalidCandidate;

        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return AuthorityResult::Retired;
        if (group != m_group || !m_hasObservation)
            return AuthorityResult::WrongGroup;
        if (!m_observationUsable)
            return AuthorityResult::IncompleteObservation;
        if (m_observation.group != group)
            return AuthorityResult::WrongGroup;
        if (m_observation.membership != membership)
            return AuthorityResult::StaleMembership;
        if (m_observation.epoch != observationEpoch ||
            m_observation.completeness != ObservationCompleteness::Complete)
            return AuthorityResult::StaleObservation;
        if (!OwnerIsCurrentBot(ownerGuid, ownerBinding))
            return AuthorityResult::StaleOwnerBinding;

        GroupRaidObservationMember const* owner = nullptr;
        GroupRaidObservationMember const* target = nullptr;
        std::size_t ownerMatches = 0;
        std::size_t targetMatches = 0;
        for (GroupRaidObservationMember const& member : m_observation.members)
        {
            if (member.rosterMember.guid == ownerGuid)
            {
                owner = &member;
                ++ownerMatches;
            }
            if (member.rosterMember.guid == targetGuid)
            {
                target = &member;
                ++targetMatches;
            }
        }
        if (ownerMatches != 1u || targetMatches != 1u || !owner || !target ||
            owner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            owner->completeness != ObservationCompleteness::Complete ||
            !owner->hasMapObservation ||
            owner->mapObservation.bindingGeneration != ownerBinding ||
            !owner->mapObservation.alive || !owner->mapObservation.isHealerBot ||
            !(owner->mapObservation.validFields & MemberFieldHealerIdentity) ||
            !(owner->mapObservation.validFields & MemberFieldHealSpellProfiles) ||
            target->completeness != ObservationCompleteness::Complete ||
            !target->hasMapObservation ||
            !(target->mapObservation.validFields & MemberFieldHealthResources) ||
            owner->partition != target->partition)
            return AuthorityResult::LifecycleRejected;

        AuthorizedAssignment* matching = nullptr;
        std::size_t matchingCount = 0;
        for (auto& pair : m_records)
        {
            AuthorizedAssignment& assignment = pair.second;
            AssignmentRecord const& lifecycle = assignment.lifecycle;
            if (lifecycle.ownerGuid != ownerGuid ||
                assignment.ownerBinding != ownerBinding ||
                assignment.slot.responsibility != AssignmentResponsibility::Healer ||
                assignment.slot.subjectGuid != targetGuid ||
                assignment.healSpellId != spellId ||
                lifecycle.group != group ||
                lifecycle.membership != membership ||
                lifecycle.state != AssignmentState::InFlight ||
                lifecycle.executionActionId ||
                !lifecycle.sourceObservationEpoch.IsValid() ||
                lifecycle.sourceObservationEpoch.value > observationEpoch.value ||
                !assignment.healCoverageAmount)
                continue;
            if (lifecycle.hasExpiry &&
                AssignmentDeadlineReached(nowMs, lifecycle.expiresAtMs))
            {
                ExpireAssignmentLocked(assignment, nowMs);
                continue;
            }
            matching = &assignment;
            ++matchingCount;
        }
        if (matchingCount != 1u || !matching)
            return matchingCount > 1u
                ? AuthorityResult::LifecycleRejected
                : AuthorityResult::MissingAssignment;

        // Action IDs are process-wide. Reusing one for a different responsibility
        // would make a later Core terminal ambiguous even if assignment IDs differ.
        for (auto const& pair : m_records)
            if (pair.second.lifecycle.executionActionId == actionId ||
                pair.second.lifecycle.lastCoreActionId == actionId)
                return AuthorityResult::LifecycleRejected;

        AssignmentEvent bind;
        bind.kind = AssignmentEventKind::BindAction;
        bind.group = group;
        bind.membership = membership;
        bind.hasEncounter = matching->lifecycle.hasEncounter;
        bind.encounter = matching->lifecycle.encounter;
        bind.hasObjective = matching->lifecycle.hasObjective;
        bind.objective = matching->lifecycle.objective;
        bind.id = matching->lifecycle.id;
        bind.generation = matching->lifecycle.generation;
        bind.actorGuid = ownerGuid;
        bind.actorBinding = ownerBinding;
        bind.actionId = actionId;
        bind.actionTargetGuid = targetGuid;
        bind.actionSpellId = spellId;
        bind.nowMs = nowMs;

        AssignmentRecord next = matching->lifecycle;
        AssignmentApplyResult const result = ApplyAssignmentEvent(next, bind);
        if (result == AssignmentApplyResult::Duplicate)
            return AuthorityResult::Duplicate;
        if (result == AssignmentApplyResult::GenerationExhausted)
            return AuthorityResult::GenerationExhausted;
        if (result == AssignmentApplyResult::InvalidLease)
            return AuthorityResult::InvalidLease;
        if (result == AssignmentApplyResult::StaleLease)
            return AuthorityResult::StaleLease;
        if (result != AssignmentApplyResult::Applied)
            return AuthorityResult::LifecycleRejected;

        matching->lifecycle = next;
        bound = *matching;
        return AuthorityResult::Accepted;
    }

    std::size_t ActiveCount() const
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_retired ? 0 : m_slots.size();
    }

    bool Retire()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_retired)
            return false;
        CancelAllActiveLocked();
        m_objectiveEvidence.clear();
        m_observationUsable = false;
        m_retired = true;
        return true;
    }

private:
    bool ObjectiveEvidenceSatisfiedLocked(
        EncounterObjectiveIdentity const& identity) const
    {
        auto const it = m_objectiveEvidence.find(identity);
        return it != m_objectiveEvidence.end() && it->second.satisfied;
    }

    void RetireSupersededObjectiveEvidenceLocked(
        EncounterObjectiveIdentity const& current)
    {
        for (auto it = m_objectiveEvidence.begin();
             it != m_objectiveEvidence.end();)
            if (SameLogicalObjective(it->first, current) &&
                it->first.generation < current.generation)
                it = m_objectiveEvidence.erase(it);
            else
                ++it;
    }

    bool CompleteObservationIsWellFormed(
        GroupRaidObservation const& observation) const
    {
        if (!IsValidGroupRosterType(observation.rosterType) ||
            observation.rosterType == GroupRosterType::Unknown ||
            observation.members.empty() ||
            observation.members.size() > MaxGroupRaidMembers ||
            observation.partitions.empty() ||
            observation.partitions.size() > MaxGroupRaidPartitions ||
            observation.issues != GroupRaidIssueNone)
            return false;

        std::size_t partitionMemberCount = 0;
        for (std::size_t i = 0; i < observation.partitions.size(); ++i) {
            GroupRaidObservationPartition const& partition = observation.partitions[i];
            if (!partition.partition.IsValid() || !partition.epoch.IsValid() ||
                partition.completeness != ObservationCompleteness::Complete ||
                !partition.fresh || !partition.usable)
                return false;
            partitionMemberCount += partition.memberCount;
            for (std::size_t j = i + 1; j < observation.partitions.size(); ++j) {
                GroupRaidObservationPartition const& other = observation.partitions[j];
                if (partition.partition.mapId == other.partition.mapId &&
                    partition.partition.instanceId == other.partition.instanceId)
                    return false;
            }
        }
        if (partitionMemberCount != observation.members.size())
            return false;

        for (std::size_t i = 0; i < observation.members.size(); ++i) {
            GroupRaidObservationMember const& member = observation.members[i];
            if (!member.rosterMember.IsValid(observation.rosterType) ||
                (i && observation.members[i - 1].rosterMember.guid >=
                    member.rosterMember.guid) ||
                member.completeness != ObservationCompleteness::Complete ||
                !member.hasMapObservation ||
                !member.partition.IsValid() ||
                !member.mapObservation.IsValid() ||
                member.mapObservation.memberGuid != member.rosterMember.guid)
                return false;

            std::size_t partitionMatches = 0;
            for (GroupRaidObservationPartition const& partition : observation.partitions)
                if (partition.partition == member.partition)
                    ++partitionMatches;
            if (partitionMatches != 1)
                return false;
        }
        return true;
    }

    bool OwnerIsCurrentBot(Guid guid, MemberBindingGeneration binding) const
    {
        if (!guid || !binding.IsValid())
            return false;
        std::size_t matches = 0;
        for (GroupRaidObservationMember const& member : m_observation.members) {
            if (member.rosterMember.guid != guid)
                continue;
            ++matches;
            if (member.rosterMember.participantKind != GroupParticipantKind::Bot ||
                !member.hasMapObservation ||
                member.mapObservation.memberGuid != guid ||
                !member.mapObservation.IsValid() ||
                member.mapObservation.bindingGeneration != binding)
                return false;
        }
        return matches == 1;
    }

    static bool SameLogicalObjective(
        EncounterObjectiveIdentity const& left,
        EncounterObjectiveIdentity const& right)
    {
        return left.encounter == right.encounter &&
            left.objectiveId == right.objectiveId;
    }

    // Death is a recovery signal only when the exact current Bot binding has
    // a valid Complete Map observation and explicitly publishes Combat fields.
    // Missing Combat data is Unknown and must not cancel or reject work.
    bool ObjectiveOwnerIsKnownDeadLocked(
        Guid ownerGuid, MemberBindingGeneration ownerBinding) const
    {
        if (!ownerGuid || !ownerBinding.IsValid())
            return false;

        GroupRaidObservationMember const* owner = nullptr;
        std::size_t matches = 0u;
        for (GroupRaidObservationMember const& member : m_observation.members)
            if (member.rosterMember.guid == ownerGuid)
            {
                owner = &member;
                ++matches;
            }

        if (matches != 1u || !owner ||
            owner->rosterMember.participantKind != GroupParticipantKind::Bot ||
            owner->completeness != ObservationCompleteness::Complete ||
            !owner->hasMapObservation ||
            !owner->mapObservation.IsValid() ||
            owner->mapObservation.memberGuid != ownerGuid ||
            owner->mapObservation.bindingGeneration != ownerBinding ||
            !(owner->mapObservation.validFields & MemberFieldCombat))
            return false;

        return !owner->mapObservation.alive;
    }

    bool ObjectiveSubjectPartitionIsCurrentLocked(
        MapPartitionIdentity const& partition) const
    {
        if (!partition.IsValid())
            return false;
        std::size_t matches = 0u;
        for (GroupRaidObservationPartition const& current :
             m_observation.partitions)
            if (current.partition == partition && current.fresh &&
                current.usable &&
                current.completeness == ObservationCompleteness::Complete)
                ++matches;
        return matches == 1u &&
            std::find(
                m_removedSubjectHistoryTruncatedPartitions.begin(),
                m_removedSubjectHistoryTruncatedPartitions.end(), partition) ==
                m_removedSubjectHistoryTruncatedPartitions.end();
    }

    bool ObjectiveSubjectIsKnownDeadLocked(
        EncounterObjectiveIdentity const& identity,
        MapPartitionIdentity const& partition, Guid subjectGuid) const
    {
        ObjectiveSubjectKey const key = {partition, subjectGuid};
        return subjectGuid && partition.IsValid() &&
            m_hasEncounterLifecycle && m_currentEncounterActive &&
            identity.encounter == m_currentEncounter &&
            (m_knownDeadObjectiveSubjects.find(key) !=
                 m_knownDeadObjectiveSubjects.end() ||
             m_knownRemovedObjectiveSubjects.find(key) !=
                 m_knownRemovedObjectiveSubjects.end());
    }

    static bool ObjectiveBatchIsConsistent(
        std::vector<AssignmentCandidate> const& candidates,
        EncounterObjectiveCandidate const& objective)
    {
        for (AssignmentCandidate const& other : candidates)
        {
            if (!other.hasObjective ||
                !SameLogicalObjective(other.objective.identity, objective.identity))
                continue;
            if (!other.objective.IsValid() ||
                !other.slot.hasObjective ||
                other.slot.objective != other.objective.identity ||
                other.slot.subjectGuid != other.objective.subjectGuid ||
                (other.slot.responsibility != AssignmentResponsibility::EncounterMechanic &&
                 other.slot.responsibility != AssignmentResponsibility::WorldInteraction) ||
                other.objective.identity.generation != objective.identity.generation ||
                !SameEncounterObjectiveDefinition(other.objective, objective))
                return false;
        }
        return true;
    }

    bool IsObjectiveCandidateCurrentLocked(
        AssignmentCandidate const& candidate,
        std::vector<AssignmentCandidate> const& candidates,
        std::uint32_t nowMs) const
    {
        EncounterObjectiveCandidate const& objective = candidate.objective;
        EncounterObjectiveIdentity const& identity = objective.identity;
        if (m_hasEncounterLifecycle &&
            (!m_currentEncounterActive || identity.encounter != m_currentEncounter))
            return false;
        if (!candidate.hasObjective || !candidate.slot.hasObjective ||
            !candidate.slot.IsValid() || !objective.IsValid() ||
            candidate.slot.objective != identity ||
            candidate.slot.subjectGuid != objective.subjectGuid ||
            (candidate.slot.responsibility != AssignmentResponsibility::EncounterMechanic &&
             candidate.slot.responsibility != AssignmentResponsibility::WorldInteraction) ||
            candidate.slot.discriminator >= objective.maximumActorCount ||
            identity.encounter.group != m_group ||
            !ObjectiveSubjectPartitionIsCurrentLocked(objective.subjectPartition) ||
            objective.sourceObservationEpoch != m_observation.epoch ||
            objective.IsExpired(nowMs) ||
            !ObjectiveBatchIsConsistent(candidates, objective))
            return false;

        std::uint64_t highestGeneration = 0;
        for (auto const& pair : m_records)
        {
            AssignmentRecord const& record = pair.second.lifecycle;
            if (!record.hasObjective ||
                !SameLogicalObjective(record.objective, identity))
                continue;
            highestGeneration = std::max(highestGeneration,
                                         record.objective.generation);
        }
        for (auto const& pair : m_objectiveEvidence)
            if (SameLogicalObjective(pair.first, identity))
                highestGeneration = std::max(
                    highestGeneration, pair.first.generation);
        return identity.generation >= highestGeneration;
    }

    bool ObjectiveDefinitionMatchesExistingLocked(
        EncounterObjectiveCandidate const& objective) const
    {
        for (auto const& pair : m_records)
        {
            AuthorizedAssignment const& assignment = pair.second;
            if (!assignment.lifecycle.hasObjective ||
                assignment.lifecycle.objective != objective.identity)
                continue;
            if (!assignment.hasObjective ||
                !assignment.slot.hasObjective ||
                assignment.slot.objective != objective.identity ||
                assignment.objective.identity != objective.identity ||
                !assignment.objective.IsValid() ||
                !SameEncounterObjectiveDefinition(
                    assignment.objective, objective))
                return false;
        }
        return true;
    }

    void RetireSupersededObjectiveAssignmentsLocked(
        EncounterObjectiveIdentity const& current)
    {
        for (auto& pair : m_records)
        {
            AuthorizedAssignment& assignment = pair.second;
            AssignmentRecord const& record = assignment.lifecycle;
            if (!record.hasObjective || !IsActiveAssignmentState(record.state) ||
                !SameLogicalObjective(record.objective, current) ||
                record.objective.generation >= current.generation)
                continue;
            CancelAssignmentLocked(assignment);
            m_slots.erase(assignment.slot);
        }
    }

    bool HasActiveObjectiveOwnerLocked(
        EncounterObjectiveIdentity const& objective, Guid ownerGuid) const
    {
        for (auto const& pair : m_records)
        {
            AuthorizedAssignment const& assignment = pair.second;
            if (assignment.lifecycle.hasObjective &&
                assignment.lifecycle.objective == objective &&
                assignment.lifecycle.ownerGuid == ownerGuid &&
                IsActiveAssignmentState(assignment.lifecycle.state))
                return true;
        }
        return false;
    }

    bool ObjectiveSeatAlreadySatisfiedLocked(AssignmentSlot const& slot) const
    {
        for (auto const& pair : m_records)
        {
            AuthorizedAssignment const& assignment = pair.second;
            if (assignment.lifecycle.hasObjective &&
                assignment.lifecycle.objective == slot.objective &&
                assignment.slot == slot &&
                assignment.lifecycle.state == AssignmentState::Satisfied)
                return true;
        }
        return false;
    }

    void CancelAssignmentLocked(AuthorizedAssignment& assignment)
    {
        AssignmentRecord& record = assignment.lifecycle;
        if (!IsActiveAssignmentState(record.state))
            return;
        AssignmentEvent cancel;
        cancel.kind = AssignmentEventKind::Cancel;
        cancel.group = record.group;
        cancel.membership = record.membership;
        cancel.hasEncounter = record.hasEncounter;
        cancel.encounter = record.encounter;
        cancel.hasObjective = record.hasObjective;
        cancel.objective = record.objective;
        cancel.id = record.id;
        cancel.generation = record.generation;
        ApplyAssignmentEvent(record, cancel);
    }

    bool ExpireAssignmentLocked(
        AuthorizedAssignment& assignment, std::uint32_t nowMs)
    {
        AssignmentRecord& record = assignment.lifecycle;
        if (!IsActiveAssignmentState(record.state) || !record.hasExpiry ||
            !AssignmentDeadlineReached(nowMs, record.expiresAtMs))
            return false;
        AssignmentEvent expire;
        expire.kind = AssignmentEventKind::Expire;
        expire.group = record.group;
        expire.membership = record.membership;
        expire.hasEncounter = record.hasEncounter;
        expire.encounter = record.encounter;
        expire.hasObjective = record.hasObjective;
        expire.objective = record.objective;
        expire.id = record.id;
        expire.generation = record.generation;
        expire.nowMs = nowMs;
        if (ApplyAssignmentEvent(record, expire) != AssignmentApplyResult::Applied)
            return false;
        m_slots.erase(assignment.slot);
        return true;
    }

    void ExpireAssignmentsLocked(std::uint32_t nowMs)
    {
        for (auto& pair : m_records)
            ExpireAssignmentLocked(pair.second, nowMs);
    }

    void CancelAllActiveLocked()
    {
        for (auto& pair : m_records)
            CancelAssignmentLocked(pair.second);
        m_slots.clear();
    }

    bool HealAssignmentMapScopeIsCurrentLocked(
        AuthorizedAssignment const& assignment) const
    {
        GroupRaidObservationMember const* owner = nullptr;
        GroupRaidObservationMember const* target = nullptr;
        for (GroupRaidObservationMember const& member : m_observation.members)
        {
            if (member.rosterMember.guid == assignment.lifecycle.ownerGuid)
                owner = &member;
            if (member.rosterMember.guid == assignment.slot.subjectGuid)
                target = &member;
        }
        return owner && target &&
            owner->completeness == ObservationCompleteness::Complete &&
            target->completeness == ObservationCompleteness::Complete &&
            owner->hasMapObservation && target->hasMapObservation &&
            owner->rosterMember.participantKind == GroupParticipantKind::Bot &&
            owner->partition.mapId == target->partition.mapId &&
            owner->partition.instanceId == target->partition.instanceId &&
            owner->partition.lifetimeGeneration ==
                target->partition.lifetimeGeneration;
    }

    void ReconcileAssignmentsLocked()
    {
        for (auto& pair : m_records) {
            AuthorizedAssignment& assignment = pair.second;
            AssignmentRecord& record = assignment.lifecycle;
            if (!IsActiveAssignmentState(record.state))
                continue;
            bool const staleMembership =
                record.membership != m_observation.membership;
            bool const staleOwnerBinding =
                !OwnerIsCurrentBot(record.ownerGuid, assignment.ownerBinding);
            bool const staleHealMapScope =
                assignment.slot.responsibility == AssignmentResponsibility::Healer &&
                !HealAssignmentMapScopeIsCurrentLocked(assignment);
            bool const objectiveOwnerDead =
                record.hasObjective && assignment.hasObjective &&
                ObjectiveOwnerIsKnownDeadLocked(
                    record.ownerGuid, assignment.ownerBinding);
            if (!staleMembership && !staleOwnerBinding &&
                !staleHealMapScope && !objectiveOwnerDead)
                continue;
            // Use the shared lifecycle contract rather than mutating state
            // behind it. A rebind requires reacquisition or transfer to a
            // different current Bot; the old actor binding is fenced. Explicit
            // death is also terminal for objective ownership; absent Combat
            // fields remain Unknown and do not reach this path.
            CancelAssignmentLocked(assignment);
            m_slots.erase(assignment.slot);
        }
    }

    GroupIdentity m_group;
    mutable std::mutex m_mutex;
    GroupRaidObservation m_observation;
    bool m_hasObservation = false;
    bool m_observationUsable = false;
    bool m_arbitratedCurrentObservation = false;
    bool m_retired = false;
    EncounterIdentity m_currentEncounter;
    bool m_hasEncounterLifecycle = false;
    bool m_currentEncounterActive = false;
    ObservationEpoch m_objectiveSubjectLifeEpoch;
    std::set<ObjectiveSubjectKey> m_knownDeadObjectiveSubjects;
    std::set<ObjectiveSubjectKey> m_knownRemovedObjectiveSubjects;
    std::vector<MapPartitionIdentity> m_removedSubjectHistoryTruncatedPartitions;
    std::uint64_t m_nextId = 1;
    std::map<std::uint64_t, AuthorizedAssignment> m_records;
    std::map<AssignmentSlot, std::uint64_t> m_slots;
    std::map<EncounterObjectiveIdentity, ObjectiveEvidenceProgress>
        m_objectiveEvidence;
};


// Process-wide owner registry: every consumer for a Core Group lifetime must
// obtain the same authority object. The key is the Core Group ID; generation
// changes fence and retire the previous lifetime before a successor is made.
class GroupRaidAssignmentAuthorityRegistry
{
public:
    static GroupRaidAssignmentAuthorityRegistry& Instance()
    {
        static GroupRaidAssignmentAuthorityRegistry registry;
        return registry;
    }

    std::shared_ptr<GroupRaidAssignmentAuthority> Acquire(GroupIdentity group)
    {
        if (!group.IsValid())
            return std::shared_ptr<GroupRaidAssignmentAuthority>();
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(group.coreGroupId);
        if (it == m_entries.end()) {
            Entry entry;
            entry.generation = group.generation;
            entry.authority.reset(new GroupRaidAssignmentAuthority(group));
            auto inserted = m_entries.emplace(group.coreGroupId, entry);
            return inserted.first->second.authority;
        }

        Entry& entry = it->second;
        if (group.generation < entry.generation)
            return std::shared_ptr<GroupRaidAssignmentAuthority>();
        if (group.generation == entry.generation)
            return entry.authority; // null means this lifetime was retired.

        if (entry.authority)
            entry.authority->Retire();
        entry.generation = group.generation;
        entry.authority.reset(new GroupRaidAssignmentAuthority(group));
        return entry.authority;
    }

    // Read-only lookup for event delivery. Unlike Acquire(), it never creates
    // an authority or advances the Group lifetime high-water mark.
    std::shared_ptr<GroupRaidAssignmentAuthority> GetExisting(GroupIdentity group)
    {
        if (!group.IsValid())
            return std::shared_ptr<GroupRaidAssignmentAuthority>();
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(group.coreGroupId);
        if (it == m_entries.end() || it->second.generation != group.generation)
            return std::shared_ptr<GroupRaidAssignmentAuthority>();
        return it->second.authority;
    }

    bool Retire(GroupIdentity group)
    {
        if (!group.IsValid())
            return false;
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_entries.find(group.coreGroupId);
        if (it == m_entries.end() || it->second.generation != group.generation ||
            !it->second.authority)
            return false;
        it->second.authority->Retire();
        it->second.authority.reset();
        return true;
    }

    std::size_t RetireAbsentGroups(std::vector<GroupIdentity> const& activeGroups)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::size_t retired = 0;
        for (auto itr = m_entries.begin(); itr != m_entries.end();)
        {
            bool active = false;
            for (GroupIdentity const& group : activeGroups)
                if (group.IsValid() && group.coreGroupId == itr->first &&
                    group.generation == itr->second.generation)
                {
                    active = true;
                    break;
                }
            if (active)
            {
                ++itr;
                continue;
            }
            if (itr->second.authority)
            {
                itr->second.authority->Retire();
                ++retired;
            }
            // Keep a lightweight generation tombstone. Dropping the authority
            // releases all assignments, while retaining the high-water mark
            // prevents a stale caller from reacquiring this exact Group lifetime.
            itr->second.authority.reset();
            ++itr;
        }
        return retired;
    }

private:
    struct Entry
    {
        std::uint64_t generation = 0;
        std::shared_ptr<GroupRaidAssignmentAuthority> authority;
    };

    GroupRaidAssignmentAuthorityRegistry() {}
    GroupRaidAssignmentAuthorityRegistry(
        GroupRaidAssignmentAuthorityRegistry const&) = delete;
    GroupRaidAssignmentAuthorityRegistry& operator=(
        GroupRaidAssignmentAuthorityRegistry const&) = delete;

    std::mutex m_mutex;
    std::map<std::uint32_t, Entry> m_entries;
};

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
