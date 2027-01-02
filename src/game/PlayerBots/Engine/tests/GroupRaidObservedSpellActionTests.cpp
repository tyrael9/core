#include "GroupRaidObservedSpellAction.h"
#include "GroupRaidObservedSpellActionStore.h"

#include <cstdlib>
#include <iostream>

using namespace PartyBotEngine;
using namespace PartyBotEngine::GroupRaid;

namespace {
int failures = 0;
void Check(bool value, char const* message)
{
    if (!value) { std::cerr << "FAIL: " << message << std::endl; ++failures; }
}

GroupRaidObservation MakeGroupObservation(
    ObservationCompleteness completeness = ObservationCompleteness::Complete)
{
    GroupRaidObservation group;
    group.group.coreGroupId = 77u;
    group.group.generation = 9u;
    group.membership.value = 5u;
    group.epoch.value = 12u;
    group.sampledAtMs = 10000u;
    group.completeness = completeness;
    group.rosterType = GroupRosterType::Raid;

    GroupRaidObservationMember human;
    human.rosterMember.guid = 100u;
    human.rosterMember.participantKind = GroupParticipantKind::Human;
    human.rosterMember.participantProvenance = GroupParticipantProvenance::LiveWorldSession;
    human.completeness = ObservationCompleteness::Complete;
    human.hasMapObservation = true;
    human.partition.mapId = 249u;
    human.partition.instanceId = 7u;
    human.partition.lifetimeGeneration = 3u;
    human.mapObservation.memberGuid = 100u;
    human.mapObservation.bindingGeneration.value = 11u;
    human.mapObservation.validFields = MemberFieldHealthResources;
    human.mapObservation.health = 100u;
    human.mapObservation.maxHealth = 100u;
    human.mapObservation.alive = true;
    group.members.push_back(human);

    GroupRaidObservationMember bot;
    bot.rosterMember.guid = 200u;
    bot.rosterMember.participantKind = GroupParticipantKind::Bot;
    bot.rosterMember.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
    bot.completeness = ObservationCompleteness::Complete;
    bot.hasMapObservation = true;
    bot.partition = human.partition;
    bot.mapObservation.memberGuid = 200u;
    bot.mapObservation.bindingGeneration.value = 22u;
    bot.mapObservation.validFields = MemberFieldHealthResources;
    bot.mapObservation.health = 100u;
    bot.mapObservation.maxHealth = 100u;
    bot.mapObservation.alive = true;
    group.members.push_back(bot);

    GroupRaidObservationPartition partition;
    partition.partition = human.partition;
    partition.epoch.value = 7u;
    partition.sampledAtMs = 10000u;
    partition.completeness = ObservationCompleteness::Complete;
    partition.memberCount = 2u;
    partition.fresh = true;
    partition.usable = true;
    group.partitions.push_back(partition);
    return group;
}

EncounterObservationFrame MakeEncounterObservation(GroupRaidObservation const& group)
{
    EncounterObservationFrame encounter;
    encounter.group = group.group;
    encounter.membership = group.membership;
    encounter.encounter.group = group.group;
    encounter.encounter.encounterId = 4001u;
    encounter.encounter.generation = 2u;
    encounter.epoch.value = 8u;
    encounter.sampledAtMs = 10000u;
    encounter.completeness = ObservationCompleteness::Partial;
    encounter.lifecycle = EncounterLifecycleState::Active;
    return encounter;
}

GroupRaidSpellActionTerminalObservation MakeTerminal(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    Guid actorGuid, GroupParticipantKind actorKind, Guid targetGuid,
    std::uint64_t runtimeId, std::uint64_t bindingGeneration)
{
    GroupRaidSpellActionTerminalObservation event;
    event.encounter = encounter.encounter;
    event.membership = group.membership;
    event.actorPartition = group.partitions[0].partition;
    event.actorBindingGeneration.value = bindingGeneration;
    event.spellRuntimeId = runtimeId;
    event.actorGuid = actorGuid;
    event.targetGuid = targetGuid;
    event.spellId = 7001u;
    event.startedAtMs = 9900u;
    event.finishedAtMs = 10000u;
    event.castTimeMs = 100u;
    event.actorKind = actorKind;
    event.succeeded = true;
    event.targetProcessed = true;
    return event;
}

EncounterObjectiveCandidate MakeObjective(GroupRaidObservation const& group,
                                          EncounterObservationFrame const& encounter)
{
    EncounterObjectiveCandidate objective;
    objective.identity.encounter = encounter.encounter;
    objective.identity.objectiveId = 0x4d570001u;
    objective.identity.generation = 1u;
    objective.sourceObservationEpoch = group.epoch;
    objective.subjectGuid = 900u;
    objective.subjectPartition = encounter.subjects.front().sourcePartition;
    objective.requiredActorCount = 1u;
    objective.maximumActorCount = 1u;
    objective.assignmentKind = EncounterObjectiveAssignmentKind::EncounterMechanic;
    objective.successEvidence.kind =
        EncounterObjectiveEvidenceKind::ObservedSpellAction;
    objective.successEvidence.spellId = 7001u;
    return objective;
}

void TestHumanAndBotSharePositiveSpellActionEvidence()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 50u, 11u));
    events.push_back(MakeTerminal(group, encounter, 200u,
        GroupParticipantKind::Bot, 901u, 51u, 22u));

    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::Accepted,
          "fresh positive Human and Bot spell terminals are accepted");
    Check(frame.IsValid() && frame.actions.size() == 2u &&
              frame.actions[0].actorKind == GroupParticipantKind::Human &&
              frame.actions[1].actorKind == GroupParticipantKind::Bot,
          "Human and Bot contributions share one positive-only Group frame");
}

void TestFailedInterruptedMissReflectAndDeletedTargetsNeverContribute()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;

    GroupRaidSpellActionTerminalObservation failed =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 60u, 11u);
    failed.succeeded = false;
    events.push_back(failed);

    GroupRaidSpellActionTerminalObservation interrupted =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 61u, 11u);
    interrupted.interrupted = true;
    events.push_back(interrupted);

    GroupRaidSpellActionTerminalObservation missed =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 62u, 11u);
    missed.missCondition = 1u;
    events.push_back(missed);

    GroupRaidSpellActionTerminalObservation reflected =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 63u, 11u);
    reflected.reflectResult = 1u;
    events.push_back(reflected);

    GroupRaidSpellActionTerminalObservation deleted =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 64u, 11u);
    deleted.targetDeleted = true;
    events.push_back(deleted);

    GroupRaidSpellActionTerminalObservation unprocessed =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 65u, 11u);
    unprocessed.targetProcessed = false;
    events.push_back(unprocessed);

    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::NoPositiveActions &&
              frame.actions.empty() && frame.ignoredEventCount == events.size(),
          "failed, interrupted, missed, reflected, deleted and unprocessed targets never create contribution");
}

void TestPartialGroupRetainsOnlyFreshCompleteActorEvidence()
{
    GroupRaidObservation group = MakeGroupObservation(ObservationCompleteness::Partial);
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 70u, 11u));

    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::Accepted &&
              frame.actions.size() == 1u,
          "Partial Group coverage may retain a positive event from a Complete actor partition");

    group.members[0].completeness = ObservationCompleteness::Partial;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::NoPositiveActions &&
              frame.actions.empty(),
          "Partial actor binding evidence cannot authorize a contribution");
}

void TestStaleAndForeignBindingsAreRejected()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 80u, 99u));
    events.push_back(MakeTerminal(group, encounter, 200u,
        GroupParticipantKind::Bot, 901u, 81u, 22u));
    events[1].actorPartition.lifetimeGeneration++;

    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::NoPositiveActions &&
              frame.actions.empty(),
          "stale MemberBinding and foreign Map lifetime events are rejected");

    events.clear();
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 82u, 11u));
    events[0].membership.value++;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::NoPositiveActions &&
              frame.actions.empty(),
          "old Group membership generation cannot contribute");
}

void TestStaleEventsAndDuplicateSpellTargetsAreNotPublished()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    GroupRaidSpellActionTerminalObservation stale =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 90u, 11u);
    stale.finishedAtMs = 1u;
    events.push_back(stale);

    GroupRaidSpellActionTerminalObservation current =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 91u, 11u);
    events.push_back(current);
    events.push_back(current);

    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::Accepted &&
              frame.actions.size() == 1u && frame.ignoredEventCount == 2u,
          "stale terminal and duplicate SpellRuntime/target pair are not published twice");
}

void TestRosterPresenceAloneDoesNotCreateAContribution()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> noEvents;
    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, noEvents, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::NoPositiveActions &&
              frame.actions.empty(),
          "Group roster presence alone never creates spell contribution evidence");
}

void TestPositiveSpellActionMustMatchExactObjectiveIdentityAndTarget()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 100u, 11u));
    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::Accepted,
          "positive action frame builds");
    EncounterObjectiveCandidate objective = MakeObjective(group, encounter);
    Check(GroupRaidObservedSpellActionMatchesObjective(
              frame, frame.actions[0], objective),
          "positive spell action matches exact Group epoch, Encounter, subject and spell");

    objective.subjectGuid++;
    Check(!GroupRaidObservedSpellActionMatchesObjective(
              frame, frame.actions[0], objective),
          "action on a different subject cannot complete this objective");
    objective = MakeObjective(group, encounter);
    objective.successEvidence.actorGuid = 200u;
    Check(!GroupRaidObservedSpellActionMatchesObjective(
              frame, frame.actions[0], objective),
          "an objective requiring another actor cannot accept this contributor");
    objective = MakeObjective(group, encounter);
    ++objective.sourceObservationEpoch.value;
    Check(!GroupRaidObservedSpellActionMatchesObjective(
              frame, frame.actions[0], objective),
          "an action from an old Group epoch cannot settle a current objective");
    objective = MakeObjective(group, encounter);
    objective.successEvidence.kind = EncounterObjectiveEvidenceKind::AuraPresentOnSubject;
    Check(!GroupRaidObservedSpellActionMatchesObjective(
              frame, frame.actions[0], objective),
          "spell action evidence cannot settle a non-spell objective predicate");
}

void TestPublishedPositiveActionFrameIsCurrentGroupScopedAndBounded()
{
    GroupRaidObservedSpellActionStore& store =
        GroupRaidObservedSpellActionStore::Instance();
    store.ClearForTests();

    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<GroupRaidSpellActionTerminalObservation> events;
    events.push_back(MakeTerminal(group, encounter, 100u,
        GroupParticipantKind::Human, 900u, 110u, 11u));
    GroupRaidObservedSpellActionFrame frame;
    Check(BuildGroupRaidObservedSpellActionFrame(
              group, encounter, events, 10100u, 5000u, frame) ==
              GroupRaidObservedSpellActionBuildResult::Accepted,
          "positive action frame is built before publication");
    Check(store.Publish(frame), "valid positive action frame publishes");

    GroupRaidObservedSpellActionFrame copied;
    Check(store.CopyCurrent(group.group, group.membership, 10100u, 5000u, copied) &&
              copied.IsValid() && copied.actions.size() == 1u,
          "current frame is copied only for its exact Group and membership");

    MembershipGeneration staleMembership = group.membership;
    ++staleMembership.value;
    Check(!store.CopyCurrent(group.group, staleMembership, 10100u, 5000u, copied),
          "old membership generation cannot read the current contribution frame");
    Check(!store.CopyCurrent(group.group, group.membership, 16001u, 5000u, copied),
          "expired positive evidence frame is not exposed as current");

    std::vector<GroupIdentity> noActiveGroups;
    store.RetireAbsentGroups(noActiveGroups);
    Check(!store.CopyCurrent(group.group, group.membership, 10100u, 5000u, copied),
          "World-frame retirement removes groups no longer in the active roster");
    store.ClearForTests();
}


void TestEngineStoreQueuesDetachedTerminalValuesForWorldDrain()
{
    GroupRaidObservedSpellActionStore& store =
        GroupRaidObservedSpellActionStore::Instance();
    store.ClearForTests();

    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidSpellActionTerminalObservation first =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 900u, 120u, 11u);
    GroupRaidSpellActionTerminalObservation second =
        MakeTerminal(group, encounter, 100u, GroupParticipantKind::Human, 901u, 120u, 11u);
    Check(store.AppendTerminalObservation(first),
          "valid first terminal is accepted by the Engine-owned queue");
    Check(store.AppendTerminalObservation(second),
          "multi-target spell terminal can append an independent target row");
    Check(!store.AppendTerminalObservation(first),
          "the same SpellRuntimeId/target terminal cannot be queued twice");
    GroupRaidSpellActionTerminalObservation invalid = first;
    invalid.actorBindingGeneration.value = 0;
    Check(!store.AppendTerminalObservation(invalid),
          "malformed terminal identity is rejected before World drain");

    std::vector<GroupRaidSpellActionTerminalObservation> drained;
    Check(store.DrainTerminalObservations(drained) == 2u &&
              drained.size() == 2u && drained[0].targetGuid == 900u &&
              drained[1].targetGuid == 901u,
          "World drain receives the exact detached per-target terminal values");
    Check(store.DrainTerminalObservations(drained) == 0u && drained.empty(),
          "World drain consumes each terminal value exactly once");
    store.ClearForTests();
}

}

int main()
{
    TestHumanAndBotSharePositiveSpellActionEvidence();
    TestFailedInterruptedMissReflectAndDeletedTargetsNeverContribute();
    TestPartialGroupRetainsOnlyFreshCompleteActorEvidence();
    TestStaleAndForeignBindingsAreRejected();
    TestStaleEventsAndDuplicateSpellTargetsAreNotPublished();
    TestRosterPresenceAloneDoesNotCreateAContribution();
    TestPositiveSpellActionMustMatchExactObjectiveIdentityAndTarget();
    TestPublishedPositiveActionFrameIsCurrentGroupScopedAndBounded();
    TestEngineStoreQueuesDetachedTerminalValuesForWorldDrain();
    if (failures) return EXIT_FAILURE;
    std::cout << "PASS: Group/Raid observed spell action evidence tests" << std::endl;
    return EXIT_SUCCESS;
}
