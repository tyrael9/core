#include "GroupRaidWorldCoordinator.h"

#include "GroupRaidObservationStore.h"
#include "EncounterObservationStore.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidCandidateProducer.h"
#include "GroupRaidEncounterObjectiveProviderCatalog.h"
#include "GroupRaidObservedSpellActionStore.h"
#include "GroupRaidSpatialGeometryProviderCatalog.h"
#include "GroupRaidSpatialIntentProviderCatalog.h"
#include "EncounterSpatialIntentFrameStore.h"
#include "EncounterSpatialGeometryFrameStore.h"
#include "EncounterSpatialPositionRelationFrameStore.h"

#include <memory>
#include <vector>

namespace PartyBotEngine
{
namespace GroupRaid
{

void ProcessGroupRaidWorldFrame(
    std::uint32_t observationSampledAtMs,
    std::uint32_t arbitrationNowMs)
{
    // Map workers append only detached terminal values. The World thread
    // drains them after Map fan-out and joins them to current observations below.
    std::vector<GroupRaidSpellActionTerminalObservation> spellActionTerminals;
    GroupRaidObservedSpellActionStore::Instance().DrainTerminalObservations(
        spellActionTerminals);

    // The World thread is the single reduction/publication point after every
    // Map partition has finished its current observation tick.
    std::vector<GroupRosterCursor> currentGroupRosters;
    CopyAllCurrentCompleteGroupRosters(currentGroupRosters);
    BeginGroupRaidObservationFrame();
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        std::vector<MapMemberPartitionCursor> partitions;
        CopyMapMemberPartitionsForGroup(roster.group, partitions);
        ReduceAndPublishGroupRaidObservation(
            roster, partitions, observationSampledAtMs,
            GroupRaidObservationDefaultMaxSourceAgeMs(),
            GroupRaidObservationDefaultMaxSampleSkewMs());
    }
    EndGroupRaidObservationFrame();

    // Encounter source frames are reduced on the same World-thread barrier.
    // One Group-wide encounter view consumes all of its owning-Map partitions;
    // stale/missing/Partial sources never end an active encounter or imply
    // that a missing subject has despawned.
    std::vector<GroupIdentity> activeEncounterGroups;
    activeEncounterGroups.reserve(currentGroupRosters.size());
    BeginEncounterObservationWorldFrame();
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        activeEncounterGroups.push_back(roster.group);
        GroupRaidObservation observation;
        if (!CopyCurrentGroupRaidObservation(
                roster.group, roster.membership, observationSampledAtMs,
                GroupRaidObservationDefaultMaxSourceAgeMs(),
                observation))
            continue;

        ProcessEncounterObservationGroupFrame(
            observation, observationSampledAtMs,
            EncounterObservationDefaultMaxSourceAgeMs(),
            EncounterObservationDefaultMaxSampleSkewMs(),
            EncounterObservationDefaultSettleMs());
    }
    EndEncounterObservationWorldFrame(activeEncounterGroups);

    // Publish detached spatial Provider output beside the shared Encounter
    // frame. The Provider path consumes only current Group/Encounter values.
    std::vector<GroupIdentity> liveSpatialGroups;
    liveSpatialGroups.reserve(currentGroupRosters.size());
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        liveSpatialGroups.push_back(roster.group);
        GroupRaidObservation groupObservation;
        EncounterObservationFrame encounterObservation;
        if (!CopyCurrentGroupRaidObservation(
                roster.group, roster.membership, arbitrationNowMs,
                GroupRaidObservationDefaultMaxSourceAgeMs(), groupObservation) ||
            !CopyCurrentEncounterObservation(
                roster.group, roster.membership, arbitrationNowMs,
                EncounterObservationDefaultMaxSourceAgeMs(), encounterObservation) ||
            encounterObservation.lifecycle != EncounterLifecycleState::Active)
        {
            EncounterSpatialGeometryFrameStore::Instance().RetireGroup(roster.group);
            EncounterSpatialPositionRelationFrameStore::Instance().RetireGroup(roster.group);
            EncounterSpatialIntentFrameStore::Instance().RetireGroup(roster.group);
            continue;
        }

        EncounterSpatialGeometryFrame spatialFrame;
        EncounterSpatialGeometryCatalogResult const spatialResult =
            GroupRaidSpatialGeometryProviderCatalog::Instance().BuildFrame(
                groupObservation, encounterObservation, arbitrationNowMs, spatialFrame);
        if (spatialResult == EncounterSpatialGeometryCatalogResult::Produced ||
            spatialResult == EncounterSpatialGeometryCatalogResult::NoGeometry ||
            spatialResult == EncounterSpatialGeometryCatalogResult::NotConfigured ||
            spatialResult == EncounterSpatialGeometryCatalogResult::IncompleteObservation)
        {
            auto const published = EncounterSpatialGeometryFrameStore::Instance().Publish(
                spatialFrame, groupObservation, encounterObservation, arbitrationNowMs);
            if (!IsAcceptedEncounterSpatialGeometryFrame(published))
            {
                EncounterSpatialGeometryFrameStore::Instance().RetireGroup(roster.group);
                EncounterSpatialPositionRelationFrameStore::Instance().RetireGroup(roster.group);
                EncounterSpatialIntentFrameStore::Instance().RetireGroup(roster.group);
                continue;
            }

            EncounterSpatialPositionRelationFrame relationFrame;
            EncounterSpatialPositionRelationBuildResult const relationResult =
                BuildEncounterSpatialPositionRelationFrame(
                    groupObservation, encounterObservation, spatialFrame,
                    arbitrationNowMs, relationFrame);
            bool const relationBuilt =
                relationResult == EncounterSpatialPositionRelationBuildResult::BuiltNotConfigured ||
                relationResult == EncounterSpatialPositionRelationBuildResult::BuiltPartial ||
                relationResult == EncounterSpatialPositionRelationBuildResult::BuiltComplete;
            bool const relationPublished = relationBuilt &&
                EncounterSpatialPositionRelationFrameStore::Instance().Publish(
                    relationFrame, groupObservation, encounterObservation,
                    spatialFrame, arbitrationNowMs);
            if (!relationPublished)
            {
                EncounterSpatialGeometryFrameStore::Instance().RetireGroup(roster.group);
                EncounterSpatialPositionRelationFrameStore::Instance().RetireGroup(roster.group);
                EncounterSpatialIntentFrameStore::Instance().RetireGroup(roster.group);
                continue;
            }

            // Intent Providers receive only detached Group/Encounter/geometry/
            // relation frames. The World barrier is the sole publication point.
            EncounterSpatialIntentFrame intentFrame;
            EncounterSpatialIntentCatalogResult const intentResult =
                GroupRaidSpatialIntentProviderCatalog::Instance().BuildFrame(
                    groupObservation, encounterObservation, spatialFrame,
                    relationFrame, arbitrationNowMs, intentFrame);
            bool const intentBuilt =
                intentResult == EncounterSpatialIntentCatalogResult::Produced ||
                intentResult == EncounterSpatialIntentCatalogResult::NoIntent ||
                intentResult == EncounterSpatialIntentCatalogResult::NotConfigured ||
                intentResult == EncounterSpatialIntentCatalogResult::IncompleteObservation;
            if (!intentBuilt ||
                !EncounterSpatialIntentFrameStore::Instance().Publish(
                    intentFrame, groupObservation, encounterObservation,
                    spatialFrame, relationFrame, arbitrationNowMs))
                EncounterSpatialIntentFrameStore::Instance().RetireGroup(roster.group);
        }
        else
        {
            EncounterSpatialGeometryFrameStore::Instance().RetireGroup(roster.group);
            EncounterSpatialPositionRelationFrameStore::Instance().RetireGroup(roster.group);
            EncounterSpatialIntentFrameStore::Instance().RetireGroup(roster.group);
        }
    }
    EncounterSpatialGeometryFrameStore::Instance().RetireAbsentGroups(liveSpatialGroups);
    EncounterSpatialPositionRelationFrameStore::Instance().RetireAbsentGroups(
        liveSpatialGroups);
    EncounterSpatialIntentFrameStore::Instance().RetireAbsentGroups(liveSpatialGroups);

    // Positive spell evidence is an observation product, not an arbitration
    // permission. Publish it for a fresh Complete actor partition even when
    // another Group Map partition is Partial and the Authority closes its
    // assignment/candidate gate for this World frame.
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        GroupRaidObservation observation;
        EncounterObservationFrame encounterObservation;
        if (!CopyCurrentGroupRaidObservation(
                roster.group, roster.membership, arbitrationNowMs,
                GroupRaidObservationDefaultMaxSourceAgeMs(), observation) ||
            !CopyCurrentEncounterObservation(
                roster.group, roster.membership, arbitrationNowMs,
                EncounterObservationDefaultMaxSourceAgeMs(), encounterObservation))
        {
            GroupRaidObservedSpellActionStore::Instance().RetireGroup(
                roster.group);
            continue;
        }

        std::vector<GroupRaidSpellActionTerminalObservation> groupSpellTerminals;
        for (GroupRaidSpellActionTerminalObservation const& event :
             spellActionTerminals)
            if (event.encounter.group == roster.group &&
                event.encounter == encounterObservation.encounter)
                groupSpellTerminals.push_back(event);

        GroupRaidObservedSpellActionFrame spellActionFrame;
        GroupRaidObservedSpellActionBuildResult const spellActionResult =
            BuildGroupRaidObservedSpellActionFrame(
                observation, encounterObservation, groupSpellTerminals,
                arbitrationNowMs, GroupRaidObservedSpellActionDefaultMaxAgeMs,
                spellActionFrame);
        if ((spellActionResult ==
                 GroupRaidObservedSpellActionBuildResult::Accepted ||
             spellActionResult ==
                 GroupRaidObservedSpellActionBuildResult::NoPositiveActions) &&
            spellActionFrame.IsValid())
            GroupRaidObservedSpellActionStore::Instance().Publish(
                spellActionFrame);
        else
            GroupRaidObservedSpellActionStore::Instance().RetireGroup(
                roster.group);

        // Providers currently require Complete Group + Encounter views. Keep
        // only positive terminals whose own actor partition and binding remain
        // exact while unrelated Group/Encounter partitions are Partial; the
        // next World barrier re-stamps them with the then-current epochs.
        if (observation.completeness != ObservationCompleteness::Complete ||
            encounterObservation.completeness != ObservationCompleteness::Complete)
            for (GroupRaidSpellActionTerminalObservation const& event :
                 groupSpellTerminals)
                if (event.HasPositiveHitResult() &&
                    GroupRaidObservedSpellActionSourceIsCurrent(
                        observation, event, arbitrationNowMs,
                        GroupRaidObservedSpellActionDefaultMaxAgeMs))
                    GroupRaidObservedSpellActionStore::Instance().
                        AppendTerminalObservation(event);
    }

    // One World-thread producer builds one complete candidate batch from all
    // Map partitions and submits it once to the process-wide Group authority.
    // No Map or subgroup owns an independent planner or arbitration namespace.
    std::vector<GroupIdentity> activeGroupIdentities;
    activeGroupIdentities.reserve(currentGroupRosters.size());
    GroupRaidAssignmentAuthorityRegistry& assignmentRegistry =
        GroupRaidAssignmentAuthorityRegistry::Instance();
    for (GroupRosterCursor const& roster : currentGroupRosters)
    {
        activeGroupIdentities.push_back(roster.group);
        std::shared_ptr<GroupRaidAssignmentAuthority> authority =
            assignmentRegistry.Acquire(roster.group);
        if (!authority)
            continue;

        GroupRaidObservation observation;
        if (!CopyCurrentGroupRaidObservation(
                roster.group, roster.membership, arbitrationNowMs,
                GroupRaidObservationDefaultMaxSourceAgeMs(),
                observation))
            continue;

        AuthorityResult const published = authority->PublishObservation(observation);
        if (published != AuthorityResult::Accepted)
            continue; // Partial/Unknown closes and cancels the gate.

        GroupRaidCandidateBatch batch;
        CandidateProductionResult const produced =
            BuildGroupRaidCandidateBatch(
                observation, arbitrationNowMs, 5000u, batch);
        if (produced != CandidateProductionResult::Produced &&
            produced != CandidateProductionResult::NoCandidates)
            continue;

        // Include active Group-wide Heal reservations before deriving new
        // coverage. The same batch is arbitrated once across every Map.
        std::vector<AuthorizedAssignment> activeHealAssignments;
        if (!authority->CopyActiveHealAssignments(
                arbitrationNowMs, activeHealAssignments))
            continue;
        CandidateProductionResult const healProduced =
            AppendGroupRaidHealCandidates(
                observation, activeHealAssignments, arbitrationNowMs, 5000u, batch);
        if (healProduced != CandidateProductionResult::Produced &&
            healProduced != CandidateProductionResult::NoCandidates)
            continue;

        EncounterObservationFrame encounterObservation;
        std::vector<EncounterObjectiveCandidate> objectiveCandidates;
        if (CopyCurrentEncounterObservation(
                roster.group, roster.membership, arbitrationNowMs,
                EncounterObservationDefaultMaxSourceAgeMs(), encounterObservation))
        {
            // Only a complete current lifecycle frame can retire objective
            // responsibility. Missing, stale or Partial frames are unknown,
            // never evidence that an Encounter ended.
            if (encounterObservation.group == roster.group &&
                encounterObservation.membership == roster.membership &&
                encounterObservation.epoch.IsValid() &&
                encounterObservation.encounter.IsValid() &&
                encounterObservation.completeness == ObservationCompleteness::Complete &&
                (encounterObservation.lifecycle == EncounterLifecycleState::Active ||
                 encounterObservation.lifecycle == EncounterLifecycleState::Ended))
                authority->ReconcileEncounterLifecycle(
                    encounterObservation.encounter,
                    encounterObservation.lifecycle == EncounterLifecycleState::Active);

            // Positive subject-life facts may retire target-bound Objective
            // work even when the overall subject census is Partial. The
            // Authority itself fences the exact Encounter, Map lifetime and
            // freshness; missing/Unknown subjects remain non-events.
            authority->ReconcileObjectiveSubjectLife(
                encounterObservation, arbitrationNowMs,
                EncounterObservationDefaultMaxSourceAgeMs());

            EncounterObjectiveProviderResult const providerResult =
                GroupRaidEncounterObjectiveProviderCatalog::Instance().BuildCandidates(
                    observation, encounterObservation, arbitrationNowMs,
                    objectiveCandidates);
            if (providerResult == EncounterObjectiveProviderResult::Produced)
            {
                GroupRaidObservedSpellActionFrame currentSpellActions;
                if (GroupRaidObservedSpellActionStore::Instance().CopyCurrent(
                        roster.group, roster.membership, arbitrationNowMs,
                        GroupRaidObservedSpellActionDefaultMaxAgeMs,
                        currentSpellActions))
                {
                    std::vector<EncounterObjectiveCandidate> unsettledObjectives;
                    unsettledObjectives.reserve(objectiveCandidates.size());
                    for (EncounterObjectiveCandidate const& objective :
                         objectiveCandidates)
                    {
                        if (objective.successEvidence.kind !=
                            EncounterObjectiveEvidenceKind::ObservedSpellAction)
                        {
                            unsettledObjectives.push_back(objective);
                            continue;
                        }
                        std::uint8_t contributorCount = 0u;
                        bool objectiveSatisfied = false;
                        authority->SettleObservedSpellActionEvidence(
                            objective, encounterObservation, currentSpellActions,
                            arbitrationNowMs,
                            GroupRaidObservedSpellActionDefaultMaxAgeMs,
                            contributorCount, objectiveSatisfied);
                        if (!objectiveSatisfied)
                            unsettledObjectives.push_back(objective);
                    }
                    objectiveCandidates.swap(unsettledObjectives);
                }

                std::vector<AuthorizedAssignment> activeObjectiveAssignments;
                if (authority->CopyActiveObjectiveAssignments(
                        arbitrationNowMs, activeObjectiveAssignments) &&
                    !objectiveCandidates.empty())
                {
                    AppendGroupRaidObjectiveCandidates(
                        observation, objectiveCandidates, activeObjectiveAssignments,
                        arbitrationNowMs, 5000u, batch);
                }
            }
        }
        std::vector<AuthorizedAssignment> accepted;
        authority->Arbitrate(batch.candidates, arbitrationNowMs, accepted);
    }

    assignmentRegistry.RetireAbsentGroups(activeGroupIdentities);
    GroupRaidObservedSpellActionStore::Instance().RetireAbsentGroups(
        activeGroupIdentities);
}

} // namespace GroupRaid
} // namespace PartyBotEngine
