#include "EncounterObservationStore.h"
#include "EncounterObservationContract.h"

#include <cstdlib>
#include <iostream>
#include <vector>

using namespace PartyBotEngine::GroupRaid;

namespace {
int failures = 0;

void Check(bool condition, char const* name)
{
    if (condition)
        return;
    std::cerr << "FAIL: " << name << std::endl;
    ++failures;
}

GroupIdentity MakeGroup()
{
    GroupIdentity group;
    group.coreGroupId = 44;
    group.generation = 7;
    return group;
}

MembershipGeneration MakeMembership(std::uint64_t value = 3)
{
    MembershipGeneration membership;
    membership.value = value;
    return membership;
}

MapPartitionIdentity MakePartition(
    std::uint32_t mapId, std::uint32_t instanceId, std::uint64_t lifetime)
{
    MapPartitionIdentity identity;
    identity.mapId = mapId;
    identity.instanceId = instanceId;
    identity.lifetimeGeneration = lifetime;
    return identity;
}

EncounterSubjectObservation MakeCreature(
    PartyBotEngine::Guid guid, std::uint32_t entry, MapPartitionIdentity const& source)
{
    EncounterSubjectObservation subject;
    subject.guid = guid;
    subject.entry = entry;
    subject.kind = EncounterSubjectKind::Creature;
    subject.sourcePartition = source;
    subject.validFields = EncounterSubjectHasPosition |
        EncounterSubjectHasHealth | EncounterSubjectHasVictim |
        EncounterSubjectHasCast | EncounterSubjectHasAuras;
    subject.alive = EncounterFactState::True;
    subject.health = 500;
    subject.maxHealth = 1000;
    subject.victim.state = EncounterGuidFactState::None;
    subject.hasCast = EncounterFactState::False;
    subject.position.x = static_cast<float>(guid % 100);
    subject.position.y = 4.0f;
    subject.position.z = 5.0f;
    subject.position.orientation = 1.0f;
    return subject;
}

void TestGameObjectStateContract()
{
    MapPartitionIdentity const partition = MakePartition(309, 71, 8);
    EncounterSubjectObservation subject;
    subject.guid = 7002;
    subject.entry = 180100;
    subject.kind = EncounterSubjectKind::GameObject;
    subject.sourcePartition = partition;
    subject.validFields = EncounterSubjectHasGameObjectState;
    subject.gameObjectState.objectType = 3;
    subject.gameObjectState.state = 1;
    subject.gameObjectState.lootState = 1;
    subject.gameObjectState.flags = 0x2;
    subject.gameObjectState.dynamicFlags = 0x1;
    subject.gameObjectState.spawned = true;
    Check(IsValidEncounterSubjectObservation(subject),
          "detached GameObject raw state is accepted");
    Check(!(subject.validFields & EncounterSubjectHasInteraction) &&
          subject.interactionAvailable == EncounterFactState::Unknown,
          "raw GameObject flags do not imply interaction availability");

    EncounterSubjectObservation identityOnly = subject;
    identityOnly.validFields = 0;
    identityOnly.gameObjectState = EncounterGameObjectStateObservation();
    Check(IsValidEncounterSubjectObservation(identityOnly),
          "identity-only GameObject may omit unavailable state fields");

    EncounterSubjectObservation wrongKind = subject;
    wrongKind.kind = EncounterSubjectKind::Creature;
    Check(!IsValidEncounterSubjectObservation(wrongKind),
          "GameObject state field is rejected on Creature subjects");

    EncounterSubjectObservation invalidType = subject;
    invalidType.gameObjectState.objectType = 31;
    Check(!IsValidEncounterSubjectObservation(invalidType),
          "GameObject MAX type sentinel is rejected");

    EncounterSubjectObservation invalidState = subject;
    invalidState.gameObjectState.state = 3;
    Check(!IsValidEncounterSubjectObservation(invalidState),
          "GameObject state outside the three Core values is rejected");

    EncounterSubjectObservation invalidLootState = subject;
    invalidLootState.gameObjectState.lootState = 4;
    Check(!IsValidEncounterSubjectObservation(invalidLootState),
          "LootState outside the four Core values is rejected");

    EncounterSubjectObservation orphanPayload = subject;
    orphanPayload.validFields = 0;
    orphanPayload.gameObjectState.flags = 1;
    Check(!IsValidEncounterSubjectObservation(orphanPayload),
          "GameObject state payload without its field bit is rejected");
}

GroupRaidObservation MakeGroupObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::vector<MapPartitionIdentity> const& partitions,
    std::uint32_t sampledAtMs)
{
    GroupRaidObservation observation;
    observation.group = group;
    observation.membership = membership;
    observation.epoch.value = 10;
    observation.sampledAtMs = sampledAtMs;
    observation.completeness = ObservationCompleteness::Complete;
    observation.rosterType = GroupRosterType::Raid;
    for (MapPartitionIdentity const& identity : partitions)
    {
        GroupRaidObservationPartition stamp;
        stamp.partition = identity;
        stamp.epoch.value = 2;
        stamp.sampledAtMs = sampledAtMs;
        stamp.completeness = ObservationCompleteness::Complete;
        stamp.fresh = true;
        stamp.usable = true;
        stamp.memberCount = 5;
        observation.partitions.push_back(stamp);
    }
    return observation;
}

EncounterMapPartitionObservation MakeMapObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    MapPartitionIdentity const& partition, std::uint32_t sampledAtMs,
    EncounterMapActivityState activity,
    std::vector<EncounterSubjectObservation> subjects,
    bool activityAuthoritative = false)
{
    EncounterMapPartitionObservation observation;
    observation.group = group;
    observation.membership = membership;
    observation.partition = partition;
    observation.sampledAtMs = sampledAtMs;
    observation.completeness = ObservationCompleteness::Complete;
    observation.activity = activity;
    observation.activityAuthoritative = activityAuthoritative;
    observation.subjects.swap(subjects);
    return observation;
}

EncounterInstanceSourceSnapshot MakeInstanceSources(
    EncounterInstanceSourceCompleteness completeness =
        EncounterInstanceSourceCompleteness::Complete,
    std::uint32_t schemaVersion = 1)
{
    EncounterInstanceSourceSnapshot snapshot;
    snapshot.sourceSetId = 309; snapshot.schemaVersion = schemaVersion;
    snapshot.completeness = completeness;
    snapshot.sources.push_back({1, EncounterInstanceSourceState::Completed, 14507});
    snapshot.sources.push_back({2, EncounterInstanceSourceState::InProgress});
    return snapshot;
}

void TestInstanceSourceRosterValidationAndCursorCopy()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 41, 8);
    EncounterMapPartitionCursor cursor;
    EncounterMapPartitionObservation complete = MakeMapObservation(group, membership, partition, 1000, EncounterMapActivityState::Unknown, {});
    complete.epoch.value = 1; complete.instanceSources = MakeInstanceSources();
    Check(ApplyEncounterMapPartitionObservation(cursor, complete) == EncounterMapPartitionApplyResult::AcceptedComplete,
          "valid complete instance-source roster is accepted");
    Check(cursor.instanceSources.sourceSetId == 309 && cursor.instanceSources.schemaVersion == 1 && cursor.instanceSources.sources.size() == 2,
          "Map cursor stores detached provider/schema/source rows");

    EncounterMapPartitionObservation partial = MakeMapObservation(group, membership, partition, 1010, EncounterMapActivityState::Unknown, {});
    partial.epoch.value = 2; partial.instanceSources = MakeInstanceSources(EncounterInstanceSourceCompleteness::Partial);
    partial.instanceSources.sources.pop_back();
    Check(ApplyEncounterMapPartitionObservation(cursor, partial) == EncounterMapPartitionApplyResult::AcceptedComplete,
          "partial script roster does not downgrade complete subject frame");
    Check(cursor.hasCompleteObservation && cursor.instanceSources.completeness == EncounterInstanceSourceCompleteness::Partial && cursor.instanceSources.sources.size() == 1,
          "script roster completeness is independent from subject census");

    EncounterMapPartitionObservation duplicate = MakeMapObservation(group, membership, partition, 1020, EncounterMapActivityState::Unknown, {});
    duplicate.epoch.value = 3; duplicate.instanceSources = MakeInstanceSources();
    duplicate.instanceSources.sources.push_back(duplicate.instanceSources.sources.front());
    Check(ApplyEncounterMapPartitionObservation(cursor, duplicate) == EncounterMapPartitionApplyResult::InvalidInstanceSources && cursor.epoch.value == 2,
          "duplicate source IDs reject without mutating cursor");

    EncounterMapPartitionObservation oversized = MakeMapObservation(group, membership, partition, 1030, EncounterMapActivityState::Unknown, {});
    oversized.epoch.value = 3; oversized.instanceSources.sourceSetId = 309; oversized.instanceSources.schemaVersion = 1;
    oversized.instanceSources.completeness = EncounterInstanceSourceCompleteness::Complete;
    for (std::size_t i = 0; i <= MaxEncounterInstanceSourceRows; ++i)
        oversized.instanceSources.sources.push_back({static_cast<std::uint32_t>(i + 1), EncounterInstanceSourceState::NotStarted});
    Check(ApplyEncounterMapPartitionObservation(cursor, oversized) == EncounterMapPartitionApplyResult::InvalidInstanceSources && cursor.epoch.value == 2,
          "oversized source roster rejects before cursor mutation");

    EncounterMapPartitionObservation unknown = MakeMapObservation(group, membership, partition, 1040, EncounterMapActivityState::Unknown, {});
    unknown.epoch.value = 3;
    Check(ApplyEncounterMapPartitionObservation(cursor, unknown) == EncounterMapPartitionApplyResult::AcceptedComplete && cursor.instanceSources.completeness == EncounterInstanceSourceCompleteness::Unknown && cursor.instanceSources.sources.empty(),
          "unsupported scripts publish explicit Unknown knowledge");
}

EncounterSessionView MakeSession(GroupIdentity const& group)
{
    EncounterSessionView session;
    session.identity.group = group;
    session.identity.encounterId = 901;
    session.identity.generation = 12;
    session.lifecycle = EncounterLifecycleState::Active;
    session.hasIdentity = true;
    return session;
}

void TestMapCursorEpochAndPartialInvalidation()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 41, 8);
    EncounterMapPartitionCursor cursor;

    EncounterMapPartitionObservation first = MakeMapObservation(
        group, membership, partition, 1000,
        EncounterMapActivityState::Active,
        { MakeCreature(1001, 14507, partition) });
    first.epoch.value = 1;
    Check(ApplyEncounterMapPartitionObservation(cursor, first) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "first complete Map frame is accepted");
    Check(cursor.hasCompleteObservation && cursor.subjects.size() == 1 &&
          cursor.activity == EncounterMapActivityState::Active,
          "complete frame stores detached subjects and activity");

    EncounterMapPartitionObservation partial = MakeMapObservation(
        group, membership, partition, 1010,
        EncounterMapActivityState::Unknown, {});
    partial.completeness = ObservationCompleteness::Partial;
    partial.epoch.value = 2;
    Check(ApplyEncounterMapPartitionObservation(cursor, partial) ==
              EncounterMapPartitionApplyResult::AcceptedIncomplete,
          "Partial Map frame advances its cursor");
    Check(!cursor.hasCompleteObservation && cursor.subjects.empty() &&
          cursor.activity == EncounterMapActivityState::Unknown,
          "Partial frame discards historical subjects");

    EncounterMapPartitionObservation stale = MakeMapObservation(
        group, membership, partition, 1005,
        EncounterMapActivityState::Active,
        { MakeCreature(1002, 14507, partition) });
    stale.epoch.value = 3;
    Check(ApplyEncounterMapPartitionObservation(cursor, stale) ==
              EncounterMapPartitionApplyResult::StaleSampleTime,
          "older Map sample cannot overwrite a newer partial frame");

    EncounterMapPartitionObservation lowerMembership = MakeMapObservation(
        group, MakeMembership(2), partition, 1020,
        EncounterMapActivityState::Active, {});
    lowerMembership.epoch.value = 4;
    Check(ApplyEncounterMapPartitionObservation(cursor, lowerMembership) ==
              EncounterMapPartitionApplyResult::StaleMembership,
          "older Group membership generation is rejected");

    EncounterMapPartitionObservation rebound = MakeMapObservation(
        group, MakeMembership(4), partition, 1020,
        EncounterMapActivityState::Inactive, {});
    rebound.epoch.value = 4;
    Check(ApplyEncounterMapPartitionObservation(cursor, rebound) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "newer membership generation can establish a new complete source");
    Check(cursor.membership.value == 4 && cursor.subjects.empty(),
          "new membership does not inherit old subjects");

    EncounterMapPartitionObservation invalidActivity = MakeMapObservation(
        group, MakeMembership(4), partition, 1030,
        EncounterMapActivityState::Unknown, {}, true);
    invalidActivity.epoch.value = 5;
    Check(ApplyEncounterMapPartitionObservation(cursor, invalidActivity) ==
              EncounterMapPartitionApplyResult::InvalidActivity,
          "an Unknown activity cannot be marked authoritative");
}

void TestTwoMapEncounterReduction()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const mapA = MakePartition(309, 41, 8);
    MapPartitionIdentity const mapB = MakePartition(309, 42, 9);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {mapA, mapB}, 1000);

    EncounterMapPartitionCursor sourceA, sourceB;
    EncounterMapPartitionObservation inputA = MakeMapObservation(
        group, membership, mapA, 995, EncounterMapActivityState::Active,
        { MakeCreature(1101, 14507, mapA) });
    inputA.epoch.value = 1;
    inputA.instanceSources = MakeInstanceSources();
    inputA.instanceSources.sources[0].phaseEvidenceAuraSpellId = 24190;
    inputA.instanceSources.sources[0].positivePhaseId = 2;
    EncounterAuraObservation arlokkTransform;
    arlokkTransform.spellId = 24190;
    arlokkTransform.targetGuid = 1101;
    inputA.subjects.front().auras.push_back(arlokkTransform);
    EncounterMapPartitionObservation inputB = MakeMapObservation(
        group, membership, mapB, 990, EncounterMapActivityState::Active,
        { MakeCreature(1201, 14507, mapB) });
    inputB.epoch.value = 1;
    inputB.instanceSources = MakeInstanceSources();
    inputB.instanceSources.sources[0].state = EncounterInstanceSourceState::NotStarted;
    Check(ApplyEncounterMapPartitionObservation(sourceA, inputA) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Map A source accepted");
    Check(ApplyEncounterMapPartitionObservation(sourceB, inputB) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Map B source accepted");

    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    EncounterObservationReductionResult const result =
        ReduceEncounterObservation(
            groupObservation, MakeSession(group), {sourceA, sourceB},
            1010, 100, 50, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedComplete,
          "two current Map partitions reduce to one complete encounter frame");
    Check(frame.completeness == ObservationCompleteness::Complete &&
          frame.partitions.size() == 2 && frame.subjects.size() == 2,
          "raid frame contains both Map partitions and both subjects");
    Check(frame.subjects[0].guid == 1101 &&
          frame.subjects[1].guid == 1201,
          "cross-Map subject order is deterministic");
    Check(frame.encounter == MakeSession(group).identity,
          "reduced frame preserves Group-scoped encounter identity");
    Check(frame.instanceSourcePartitions.size() == 2 &&
          frame.instanceSourcePartitions[0].partition == mapA &&
          frame.instanceSourcePartitions[1].partition == mapB &&
          frame.instanceSourcePartitions[0].snapshot.sources[0].state ==
              EncounterInstanceSourceState::Completed &&
          frame.instanceSourcePartitions[1].snapshot.sources[0].state ==
              EncounterInstanceSourceState::NotStarted &&
          frame.instanceSourcePartitions[0].subjectBindings.size() == 2 &&
          frame.instanceSourcePartitions[0].subjectBindings[0].state ==
              EncounterInstanceSourceSubjectBindingState::Unique &&
          frame.instanceSourcePartitions[0].subjectBindings[0].subjectGuid == 1101 &&
          frame.instanceSourcePartitions[0].subjectBindings[0].observedPhaseId == 2 &&
          frame.instanceSourcePartitions[1].subjectBindings[0].observedPhaseId == 0 &&
          frame.instanceSourcePartitions[1].subjectBindings[0].state ==
              EncounterInstanceSourceSubjectBindingState::Unique &&
          frame.instanceSourcePartitions[1].subjectBindings[0].subjectGuid == 1201 &&
          frame.instanceSourcePartitions[0].subjectBindings[1].state ==
              EncounterInstanceSourceSubjectBindingState::Unknown,
          "Group reducer preserves each Map roster and binds only exact positive Creature matches");
    Check(ValidateEncounterObservationFrame(
              frame, group, membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "reduced frame passes the detached Encounter contract");

    inputA.epoch.value = 2;
    inputB.epoch.value = 2;
    inputB.instanceSources = MakeInstanceSources(
        EncounterInstanceSourceCompleteness::Complete, 2);
    Check(ApplyEncounterMapPartitionObservation(sourceA, inputA) ==
              EncounterMapPartitionApplyResult::AcceptedComplete &&
          ApplyEncounterMapPartitionObservation(sourceB, inputB) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "newer Map frames accept provider schema revisions for conflict testing");
    EncounterObservationCursor conflictCursor;
    EncounterObservationFrame conflictFrame;
    Check(ReduceEncounterObservation(
              groupObservation, MakeSession(group), {sourceA, sourceB},
              1015, 100, 50, conflictCursor, conflictFrame) ==
              EncounterObservationReductionResult::AcceptedComplete,
          "schema conflict does not change independent subject-census completeness");
    Check((conflictFrame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::InstanceSourceSchemaConflict)) != 0 &&
          conflictFrame.instanceSourcePartitions.size() == 2 &&
          conflictFrame.instanceSourcePartitions[0].snapshot.completeness ==
              EncounterInstanceSourceCompleteness::Unknown &&
          conflictFrame.instanceSourcePartitions[1].snapshot.completeness ==
              EncounterInstanceSourceCompleteness::Unknown &&
          conflictFrame.instanceSourcePartitions[0].subjectBindings.empty() &&
          conflictFrame.instanceSourcePartitions[1].subjectBindings.empty(),
          "schema disagreement hides the entire conflicting provider as Unknown");
    Check(ValidateEncounterObservationFrame(
              conflictFrame, group, membership, 1015, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "normalized schema conflict remains a valid detached frame");
}


void TestInstanceSourceSubjectBindingAmbiguityAndUnknown()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 49, 12);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {partition}, 1000);
    EncounterMapPartitionObservation input = MakeMapObservation(
        group, membership, partition, 995, EncounterMapActivityState::Active,
        { MakeCreature(1601, 14507, partition),
          MakeCreature(1602, 14507, partition) });
    input.epoch.value = 1;
    input.instanceSources = MakeInstanceSources();
    input.instanceSources.sources[0].phaseEvidenceAuraSpellId = 24190;
    input.instanceSources.sources[0].positivePhaseId = 2;
    input.subjects.front().auras.push_back(EncounterAuraObservation());
    input.subjects.front().auras.back().spellId = 24190;
    input.subjects.front().auras.back().targetGuid = 1601;
    EncounterMapPartitionCursor source;
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "ambiguous-source Map sample is accepted");
    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1010, 100, 50, cursor, frame) ==
              EncounterObservationReductionResult::AcceptedComplete,
          "ambiguous-source Group frame reduces normally");
    Check(frame.instanceSourcePartitions.size() == 1 &&
          frame.instanceSourcePartitions.front().subjectBindings.size() == 2 &&
          frame.instanceSourcePartitions.front().subjectBindings[0].state ==
              EncounterInstanceSourceSubjectBindingState::Ambiguous &&
          frame.instanceSourcePartitions.front().subjectBindings[0].subjectGuid == 0 &&
           frame.instanceSourcePartitions.front().subjectBindings[0].observedPhaseId == 0,
          "multiple same-entry Creatures produce an explicit Ambiguous binding without a GUID");

    input.epoch.value = 2;
    input.sampledAtMs = 1005;
    input.subjects.clear();
    input.subjects.push_back(MakeCreature(1603, 14508, partition));
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "newer Map sample with no source-entry match is accepted");
    EncounterObservationCursor missingCursor;
    EncounterObservationFrame missingFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1015, 100, 50, missingCursor, missingFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          missingFrame.instanceSourcePartitions.front().subjectBindings[0].state ==
              EncounterInstanceSourceSubjectBindingState::Unknown &&
          missingFrame.instanceSourcePartitions.front().subjectBindings[0].subjectGuid == 0,
          "missing source-entry match stays Unknown and never claims Boss absence");
}
void TestPositiveAuraPhaseEvidenceIsPositiveOnly()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 50, 13);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {partition}, 1000);
    EncounterMapPartitionObservation input = MakeMapObservation(
        group, membership, partition, 995, EncounterMapActivityState::Active,
        { MakeCreature(1701, 14507, partition) });
    input.epoch.value = 1;
    input.instanceSources = MakeInstanceSources();
    input.instanceSources.sources[0].phaseEvidenceAuraSpellId = 24190;
    input.instanceSources.sources[0].positivePhaseId = 2;
    EncounterAuraObservation transform;
    transform.spellId = 24190;
    transform.targetGuid = 1701;
    input.subjects.front().auras.push_back(transform);

    EncounterMapPartitionCursor source;
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "positive phase marker Map sample is accepted");
    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1010, 100, 50, cursor, frame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          frame.instanceSourcePartitions.front().subjectBindings.front().state ==
              EncounterInstanceSourceSubjectBindingState::Unique &&
          frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId == 2,
          "exact Unique Boss plus its observed transform Aura yields positive phase evidence");
    Check(ValidateEncounterObservationFrame(frame, group, membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "positive Aura phase evidence passes detached contract validation");

    input.epoch.value = 2;
    input.sampledAtMs = 1005;
    input.subjects.front().auras.clear();
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "newer complete Aura-list sample without marker is accepted");
    EncounterObservationCursor absentCursor;
    EncounterObservationFrame absentFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1015, 100, 50, absentCursor, absentFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          absentFrame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId == 0,
          "Aura absence leaves phase Unknown rather than inferring Phase 1");

    input.epoch.value = 3;
    input.sampledAtMs = 1010;
    input.subjects.front().validFields &= ~EncounterSubjectHasAuras;
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "unknown Aura-completeness sample is accepted");
    EncounterObservationCursor unknownCursor;
    EncounterObservationFrame unknownFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1020, 100, 50, unknownCursor, unknownFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          unknownFrame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId == 0,
          "unknown Aura completeness cannot claim any phase");
}


void TestInstanceSourceProgressGroupsAreMapScopedAndFailClosed()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 61, 22);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {partition}, 1000);
    EncounterMapPartitionObservation input = MakeMapObservation(
        group, membership, partition, 995, EncounterMapActivityState::Active,
        { MakeCreature(1900, 14834, partition) });
    input.epoch.value = 1;
    input.instanceSources.sourceSetId = 309;
    input.instanceSources.schemaVersion = 6;
    input.instanceSources.completeness = EncounterInstanceSourceCompleteness::Complete;
    input.instanceSources.sources.push_back(
        {1, EncounterInstanceSourceState::Completed, 0, 0, 0, 1});
    input.instanceSources.sources.push_back(
        {2, EncounterInstanceSourceState::Completed, 0, 0, 0, 1});
    input.instanceSources.sources.push_back(
        {3, EncounterInstanceSourceState::InProgress, 0, 0, 0, 1});
    input.instanceSources.sources.push_back(
        {4, EncounterInstanceSourceState::NotStarted, 0, 0, 0, 1});
    input.instanceSources.sources.push_back(
        {5, EncounterInstanceSourceState::Failed, 0, 0, 0, 1});
    input.instanceSources.sources.push_back(
        {6, EncounterInstanceSourceState::NotStarted, 14834, 0, 0, 0, 1, 24692});
    EncounterAuraObservation powerAura;
    powerAura.spellId = 24692;
    powerAura.targetGuid = 1900;
    powerAura.stackCount = 3;
    powerAura.stackCountKnown = true;
    input.subjects.front().auras.push_back(powerAura);

    EncounterMapPartitionCursor source;
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "complete High Priest source roster is accepted");
    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1010, 100, 50, cursor, frame) ==
              EncounterObservationReductionResult::AcceptedComplete,
          "progress-group source rows reduce with the Map partition");
    Check(frame.instanceSourcePartitions.size() == 1 &&
          frame.instanceSourcePartitions.front().progressGroups.size() == 1 &&
          frame.instanceSourcePartitions.front().progressGroups.front().progressGroupId == 1 &&
          frame.instanceSourcePartitions.front().progressGroups.front().observedSourceCount == 5 &&
          frame.instanceSourcePartitions.front().progressGroups.front().observedCompletedCount == 2 &&
          frame.instanceSourcePartitions.front().progressGroups.front().observedNotCompletedCount == 3 &&
          frame.instanceSourcePartitions.front().progressGroups.front().complete &&
          frame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          frame.instanceSourcePartitions.front().progressGroups.front().observerAuraStackCount == 3 &&
          frame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Matches,
          "complete known High Priest rows expose an exact five-member/two-completed progress fact");
    Check(ValidateEncounterObservationFrame(frame, group, membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "derived progress group passes independent detached validation");

    EncounterObservationFrame forged = frame;
    forged.instanceSourcePartitions.front().progressGroups.front().observedCompletedCount = 4;
    Check(!IsAcceptedEncounterObservation(
              ValidateEncounterObservationFrame(forged, group, membership, 1010, 100)),
          "detached validator rejects a forged progress count");


    input.epoch.value = 2;
    input.sampledAtMs = 1005;
    input.subjects.front().auras.front().stackCount = 4;
    EncounterMapPartitionCursor mismatchSource;
    Check(ApplyEncounterMapPartitionObservation(mismatchSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Hakkar Power Aura mismatch sample is accepted");
    EncounterObservationCursor mismatchCursor;
    EncounterObservationFrame mismatchFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {mismatchSource}, 1015, 100, 50, mismatchCursor, mismatchFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          mismatchFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraStackCount == 4 &&
          mismatchFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Mismatch &&
          ValidateEncounterObservationFrame(mismatchFrame, group, membership, 1015, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "Aura mismatch is retained as a valid read-only diagnostic");

    // A Partial provider roster reports only the observed lower-bound count.
    input.epoch.value = 3;
    input.sampledAtMs = 1010;
    input.instanceSources.completeness = EncounterInstanceSourceCompleteness::Partial;
    input.instanceSources.sources.resize(3);
    EncounterMapPartitionCursor partialSource;
    Check(ApplyEncounterMapPartitionObservation(partialSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Partial provider roster is retained independently of Map completeness");
    EncounterObservationCursor partialCursor;
    EncounterObservationFrame partialFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {partialSource}, 1015, 100, 50, partialCursor, partialFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          partialFrame.instanceSourcePartitions.front().progressGroups.size() == 1 &&
          partialFrame.instanceSourcePartitions.front().progressGroups.front().observedSourceCount == 3 &&
          partialFrame.instanceSourcePartitions.front().progressGroups.front().observedCompletedCount == 2 &&
          !partialFrame.instanceSourcePartitions.front().progressGroups.front().complete,
          "Partial source roster exposes observed count but never an exact total");

    // Even a Complete roster cannot be exact while any member state is Unknown.
    input.epoch.value = 4;
    input.sampledAtMs = 1020;
    input.instanceSources = source.instanceSources;
    input.instanceSources.sources[2].state = EncounterInstanceSourceState::Unknown;
    EncounterMapPartitionCursor unknownStateSource;
    Check(ApplyEncounterMapPartitionObservation(unknownStateSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Complete roster with an Unknown member state remains structurally valid");
    EncounterObservationCursor unknownStateCursor;
    EncounterObservationFrame unknownStateFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {unknownStateSource}, 1020, 100, 50, unknownStateCursor, unknownStateFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().observedSourceCount == 5 &&
          unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().observedCompletedCount == 2 &&
          unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().observedNotCompletedCount == 2 &&
          !unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().complete &&
          unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          unknownStateFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Unknown,
          "Unknown member state prevents an exact progress claim");

    input.epoch.value = 5;
    input.sampledAtMs = 1040;
    input.instanceSources = source.instanceSources;
    input.subjects.clear();
    EncounterMapPartitionCursor missingObserverSource;
    Check(ApplyEncounterMapPartitionObservation(missingObserverSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "missing Hakkar subject does not invalidate a valid source roster");
    EncounterObservationCursor missingObserverCursor;
    EncounterObservationFrame missingObserverFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {missingObserverSource}, 1050, 100, 50,
              missingObserverCursor, missingObserverFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          !missingObserverFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          missingObserverFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Unknown,
          "missing Hakkar subject leaves observer agreement Unknown");

    input.epoch.value = 6;
    input.sampledAtMs = 1045;
    input.subjects.push_back(MakeCreature(1900, 14834, partition));
    input.subjects.front().validFields &= ~EncounterSubjectHasAuras;
    EncounterMapPartitionCursor incompleteAuraSource;
    Check(ApplyEncounterMapPartitionObservation(incompleteAuraSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "incomplete Hakkar Aura list remains a structurally valid subject");
    EncounterObservationCursor incompleteAuraCursor;
    EncounterObservationFrame incompleteAuraFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {incompleteAuraSource}, 1050, 100, 50,
              incompleteAuraCursor, incompleteAuraFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          !incompleteAuraFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          incompleteAuraFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Unknown,
          "incomplete Hakkar Aura list cannot infer zero stacks");

    input.epoch.value = 7;
    input.sampledAtMs = 1048;
    input.subjects.front() = MakeCreature(1900, 14834, partition);
    for (std::size_t i = 0; i < 5; ++i)
        input.instanceSources.sources[i].state = EncounterInstanceSourceState::Completed;
    EncounterMapPartitionCursor zeroStackSource;
    Check(ApplyEncounterMapPartitionObservation(zeroStackSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Hakkar with no Power Aura and all five priests completed is accepted");
    EncounterObservationCursor zeroStackCursor;
    EncounterObservationFrame zeroStackFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {zeroStackSource}, 1055, 100, 50, zeroStackCursor, zeroStackFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          zeroStackFrame.instanceSourcePartitions.front().progressGroups.front().complete &&
          zeroStackFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          zeroStackFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraStackCount == 0 &&
          zeroStackFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Matches &&
          ValidateEncounterObservationFrame(zeroStackFrame, group, membership, 1055, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "complete Aura list without the spell represents zero Power stacks and agrees at zero");

    // The pinned instance script only refreshes Power stacks while Hakkar is
    // alive. A complete Aura list on a dead/unknown-life observer is not
    // evidence that its missing Aura represents zero stacks.
    input.epoch.value = 8;
    input.sampledAtMs = 1049;
    input.subjects.front().alive = EncounterFactState::False;
    EncounterMapPartitionCursor deadObserverSource;
    Check(ApplyEncounterMapPartitionObservation(deadObserverSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "dead Hakkar remains a valid observed subject");
    EncounterObservationCursor deadObserverCursor;
    EncounterObservationFrame deadObserverFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {deadObserverSource}, 1055, 100, 50,
              deadObserverCursor, deadObserverFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          !deadObserverFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          deadObserverFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraStackCount == 0 &&
          deadObserverFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Unknown &&
          ValidateEncounterObservationFrame(deadObserverFrame, group, membership, 1055, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "dead Hakkar cannot turn Aura absence into a known zero-stack observation");

    input.epoch.value = 9;
    input.sampledAtMs = 1050;
    input.subjects.front().alive = EncounterFactState::Unknown;
    EncounterMapPartitionCursor unknownAliveObserverSource;
    Check(ApplyEncounterMapPartitionObservation(unknownAliveObserverSource, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Hakkar with unknown life state remains a valid observed subject");
    EncounterObservationCursor unknownAliveObserverCursor;
    EncounterObservationFrame unknownAliveObserverFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {unknownAliveObserverSource}, 1056, 100, 50,
              unknownAliveObserverCursor, unknownAliveObserverFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          !unknownAliveObserverFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraKnown &&
          unknownAliveObserverFrame.instanceSourcePartitions.front().progressGroups.front().observerAuraStackCount == 0 &&
          unknownAliveObserverFrame.instanceSourcePartitions.front().progressGroups.front().auraAgreement ==
              EncounterInstanceSourceProgressAuraAgreement::Unknown &&
          ValidateEncounterObservationFrame(unknownAliveObserverFrame, group, membership, 1056, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "unknown Hakkar life state cannot turn Aura absence into a known zero-stack observation");

}

void TestJeklikBatFormIsPositivePhaseOneEvidence()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const partition = MakePartition(309, 51, 14);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {partition}, 1000);
    EncounterMapPartitionObservation input = MakeMapObservation(
        group, membership, partition, 995, EncounterMapActivityState::Active,
        { MakeCreature(1801, 14517, partition) });
    input.epoch.value = 1;
    input.instanceSources = MakeInstanceSources();
    input.instanceSources.sources[0].sourceId = 2;
    input.instanceSources.sources[0].subjectEntry = 14517;
    input.instanceSources.sources[1].sourceId = 3;
    input.instanceSources.sources[0].phaseEvidenceAuraSpellId = 23966;
    input.instanceSources.sources[0].positivePhaseId = 1;
    EncounterAuraObservation batForm;
    batForm.spellId = 23966;
    batForm.targetGuid = 1801;
    input.subjects.front().auras.push_back(batForm);

    EncounterMapPartitionCursor source;
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Jeklik Bat Form observation is accepted");
    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1010, 100, 50, cursor, frame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          frame.instanceSourcePartitions.front().subjectBindings.front().state ==
              EncounterInstanceSourceSubjectBindingState::Unique &&
          frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId == 1,
          "Unique same-Map Jeklik with complete Bat Form Aura list yields Phase 1");
    Check(ValidateEncounterObservationFrame(frame, group, membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "Jeklik Phase 1 evidence passes independent detached validation");

    // Jeklik removes Bat Form on transition; absence must not infer Phase 2.
    input.epoch.value = 2;
    input.sampledAtMs = 1005;
    input.subjects.front().auras.clear();
    Check(ApplyEncounterMapPartitionObservation(source, input) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "Jeklik transition sample without Bat Form is accepted");
    EncounterObservationCursor transitionCursor;
    EncounterObservationFrame transitionFrame;
    Check(ReduceEncounterObservation(groupObservation, MakeSession(group),
              {source}, 1015, 100, 50, transitionCursor, transitionFrame) ==
              EncounterObservationReductionResult::AcceptedComplete &&
          transitionFrame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId == 0,
          "Bat Form absence leaves phase Unknown instead of inferring Phase 2");
}

void TestMissingStaleAndIncompletePartitionsFailClosed()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const mapA = MakePartition(309, 41, 8);
    MapPartitionIdentity const mapB = MakePartition(309, 42, 9);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {mapA, mapB}, 1000);

    EncounterMapPartitionCursor sourceA;
    EncounterMapPartitionObservation inputA = MakeMapObservation(
        group, membership, mapA, 995, EncounterMapActivityState::Active,
        { MakeCreature(1101, 14507, mapA) });
    inputA.epoch.value = 1;
    inputA.instanceSources = MakeInstanceSources();
    ApplyEncounterMapPartitionObservation(sourceA, inputA);

    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    EncounterObservationReductionResult result = ReduceEncounterObservation(
        groupObservation, MakeSession(group), {sourceA},
        1010, 100, 50, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedPartial &&
          frame.completeness == ObservationCompleteness::Partial,
          "missing expected Map partition makes the raid frame Partial");
    Check(frame.subjects.size() == 1 &&
          !CanTreatMissingAsAbsent(frame.completeness),
          "known subjects survive Partial but absence cannot be inferred");
    Check(frame.instanceSourcePartitions.size() == 1 &&
          frame.instanceSourcePartitions.front().partition == mapA &&
          frame.instanceSourcePartitions.front().snapshot.sourceSetId == 309,
          "only the fresh Map contributes its current instance-source roster");
    Check((frame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::MissingPartition)) != 0,
          "missing partition is explicitly reported");

    EncounterMapPartitionCursor staleB;
    EncounterMapPartitionObservation oldB = MakeMapObservation(
        group, membership, mapB, 700, EncounterMapActivityState::Active,
        { MakeCreature(1201, 14507, mapB) });
    oldB.epoch.value = 1;
    ApplyEncounterMapPartitionObservation(staleB, oldB);
    result = ReduceEncounterObservation(
        groupObservation, MakeSession(group), {sourceA, staleB},
        1010, 100, 50, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedPartial &&
          (frame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::StalePartition)) != 0,
          "stale Map source cannot contribute to a current encounter frame");
    Check(frame.instanceSourcePartitions.size() == 1 &&
          frame.instanceSourcePartitions.front().partition == mapA,
          "stale Map source roster is not copied into the Group frame");

    EncounterMapPartitionCursor partialB;
    EncounterMapPartitionObservation partialInput = MakeMapObservation(
        group, membership, mapB, 1005, EncounterMapActivityState::Unknown,
        { MakeCreature(1202, 14507, mapB) });
    partialInput.completeness = ObservationCompleteness::Partial;
    partialInput.epoch.value = 1;
    ApplyEncounterMapPartitionObservation(partialB, partialInput);
    result = ReduceEncounterObservation(
        groupObservation, MakeSession(group), {sourceA, partialB},
        1010, 100, 50, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedPartial &&
          (frame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::IncompletePartition)) != 0,
          "fresh Partial Map frame is incomplete, not stale, and cannot certify absence");
    Check(frame.subjects.size() == 2 &&
          frame.subjects[0].guid == 1101 &&
          frame.subjects[1].guid == 1202,
          "fresh Partial Map frame contributes only its current positive subject facts");
}

void TestDuplicateSubjectsAndSampleSkew()
{
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const mapA = MakePartition(309, 41, 8);
    MapPartitionIdentity const mapB = MakePartition(309, 42, 9);
    GroupRaidObservation const groupObservation = MakeGroupObservation(
        group, membership, {mapA, mapB}, 1000);
    EncounterMapPartitionCursor sourceA, sourceB;

    EncounterMapPartitionObservation inputA = MakeMapObservation(
        group, membership, mapA, 995, EncounterMapActivityState::Active,
        { MakeCreature(1301, 14507, mapA) });
    inputA.epoch.value = 1;
    EncounterMapPartitionObservation inputB = MakeMapObservation(
        group, membership, mapB, 995, EncounterMapActivityState::Active,
        { MakeCreature(1301, 14507, mapB) });
    inputB.epoch.value = 1;
    ApplyEncounterMapPartitionObservation(sourceA, inputA);
    ApplyEncounterMapPartitionObservation(sourceB, inputB);

    EncounterObservationCursor cursor;
    EncounterObservationFrame frame;
    EncounterObservationReductionResult result = ReduceEncounterObservation(
        groupObservation, MakeSession(group), {sourceA, sourceB},
        1010, 100, 50, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedComplete &&
          frame.subjects.size() == 2u &&
          frame.subjects[0].guid == 1301u &&
          frame.subjects[1].guid == 1301u &&
          frame.subjects[0].sourcePartition != frame.subjects[1].sourcePartition,
          "the same Creature GUID remains distinct when observed in two exact Map lifetimes");
    Check((frame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::DuplicateSubject)) == 0,
          "Map-local subject identities do not create a false cross-Map duplicate");

    inputA.sampledAtMs = 1000;
    inputA.epoch.value = 2;
    inputB.sampledAtMs = 995;
    inputB.epoch.value = 2;
    Check(ApplyEncounterMapPartitionObservation(sourceA, inputA) ==
              EncounterMapPartitionApplyResult::AcceptedComplete &&
          ApplyEncounterMapPartitionObservation(sourceB, inputB) ==
              EncounterMapPartitionApplyResult::AcceptedComplete,
          "newer source samples are accepted before skew validation");
    result = ReduceEncounterObservation(
        groupObservation, MakeSession(group), {sourceA, sourceB},
        1010, 200, 2, cursor, frame);
    Check(result == EncounterObservationReductionResult::AcceptedPartial &&
          frame.subjects.empty(),
          "cross-Map samples outside the skew limit expose no mixed-time subjects");
    Check((frame.issues & EncounterObservationIssueMask(
              EncounterObservationIssue::SampleSkewExceeded)) != 0,
          "sample skew is explicitly reported");
}

void TestWorldStoreEncounterLifecycleAndMapLifetime()
{
    ClearEncounterObservationStoresForTests();
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    EncounterObservationFrame lookupFrame;
    Check(LookupCurrentEncounterObservation(
              group, membership, 1000, 500, lookupFrame) ==
              EncounterObservationLookupResult::NoActiveEncounter,
          "no Group-wide encounter session is distinct from an unavailable active session");
    Check(LookupCurrentEncounterSession(
              group, 1000, 500, lookupFrame) ==
              EncounterObservationLookupResult::NoActiveEncounter,
          "session-only lookup can establish absence before Group/Raid membership is available");
    MapPartitionIdentity const mapA = MakePartition(309, 41, 8);
    MapPartitionIdentity const mapB = MakePartition(309, 42, 9);
    std::vector<GroupIdentity> const activeGroups(1, group);

    std::vector<EncounterMapPartitionObservation> a(1);
    a[0] = MakeMapObservation(group, membership, mapA, 1000,
        EncounterMapActivityState::Active,
        { MakeCreature(1401, 14507, mapA) });
    a[0].instanceSources = MakeInstanceSources();
    std::vector<EncounterMapPartitionObservation> b(1);
    b[0] = MakeMapObservation(group, membership, mapB, 1000,
        EncounterMapActivityState::Active,
        { MakeCreature(1402, 14507, mapB) });
    Check(PublishEncounterMapPartitionObservationFrame(mapA, 1000, a) ==
              EncounterMapPartitionPublishResult::Accepted &&
          PublishEncounterMapPartitionObservationFrame(mapB, 1000, b) ==
              EncounterMapPartitionPublishResult::Accepted,
          "Map worker frames publish into separate Map lifetime partitions");
    std::vector<EncounterMapPartitionCursor> storedPartitions;
    Check(CopyEncounterMapPartitionsForGroup(group, storedPartitions) == 2 && storedPartitions.front().instanceSources.sourceSetId == 309 && storedPartitions.front().instanceSources.sources.size() == 2,
          "Engine partition registry retains the copied instance-source roster");

    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1000),
        1000, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);

    EncounterObservationFrame frame;
    Check(CopyCurrentEncounterObservation(
              group, membership, 1000, 500, frame),
          "World reducer publishes one current Group encounter frame");
    Check(LookupCurrentEncounterObservation(
              group, membership, 1000, 500, lookupFrame) ==
              EncounterObservationLookupResult::Current &&
          lookupFrame.lifecycle == EncounterLifecycleState::Active,
          "a current active Group-wide session has a Current lookup result");
    Check(LookupCurrentEncounterSession(
              group, 1000, 500, lookupFrame) ==
              EncounterObservationLookupResult::Current &&
          lookupFrame.membership == membership,
          "session-only lookup returns the current active Membership generation");
    Check(LookupCurrentEncounterObservation(
              group, membership, 1501, 500, lookupFrame) ==
              EncounterObservationLookupResult::ActiveButUnavailable,
          "an expired observation for a still-active session is not mistaken for no encounter");

    // A missed World frame clears the copied observation but preserves the
    // active session identity. The next lookup must still fail closed.
    BeginEncounterObservationWorldFrame();
    EndEncounterObservationWorldFrame(activeGroups);
    Check(LookupCurrentEncounterObservation(
              group, membership, 1010, 500, lookupFrame) ==
              EncounterObservationLookupResult::ActiveButUnavailable,
          "an active session with a missing current frame remains distinguishable from no session");
    Check(LookupCurrentEncounterSession(
              group, 1010, 500, lookupFrame) ==
              EncounterObservationLookupResult::ActiveButUnavailable,
          "session-only lookup retains active identity when its current frame disappears");

    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1010),
        1010, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(LookupCurrentEncounterObservation(
              group, membership, 1010, 500, lookupFrame) ==
              EncounterObservationLookupResult::Current,
          "a later current active frame recovers an unavailable active session");
    Check(frame.completeness == ObservationCompleteness::Complete &&
          frame.subjects.size() == 2 &&
          frame.lifecycle == EncounterLifecycleState::Active,
          "World frame combines Map subjects under one active encounter");
    Check(frame.instanceSourcePartitions.size() == 2 &&
          frame.instanceSourcePartitions[0].partition == mapA &&
          frame.instanceSourcePartitions[0].snapshot.sourceSetId == 309 &&
          frame.instanceSourcePartitions[1].partition == mapB &&
          frame.instanceSourcePartitions[1].snapshot.completeness ==
              EncounterInstanceSourceCompleteness::Unknown,
          "World Store exposes known and unsupported per-Map script rosters separately");
    std::uint64_t const firstEncounterId = frame.encounter.encounterId;

    a[0] = MakeMapObservation(group, membership, mapA, 1050,
        EncounterMapActivityState::Unknown,
        { MakeCreature(1403, 14507, mapA) });
    a[0].completeness = ObservationCompleteness::Partial;
    b[0] = MakeMapObservation(group, membership, mapB, 1050,
        EncounterMapActivityState::Unknown, {});
    b[0].completeness = ObservationCompleteness::Partial;
    Check(PublishEncounterMapPartitionObservationFrame(mapA, 1050, a) ==
              EncounterMapPartitionPublishResult::Accepted &&
          PublishEncounterMapPartitionObservationFrame(mapB, 1050, b) ==
              EncounterMapPartitionPublishResult::Accepted,
          "both Map partitions publish fresh Unknown/Partial observations");
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1050),
        1050, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 1050, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active &&
          frame.completeness == ObservationCompleteness::Partial &&
          frame.encounter.encounterId == firstEncounterId &&
          frame.subjects.size() == 1 && frame.subjects.front().guid == 1403,
          "Unknown Map samples preserve the active identity and current positive facts");
    Check(frame.instanceSourcePartitions.size() == 2 &&
          frame.instanceSourcePartitions.front().snapshot.completeness ==
              EncounterInstanceSourceCompleteness::Unknown,
          "a new Map sample replaces, rather than inherits, its prior script roster");

    a[0] = MakeMapObservation(group, membership, mapA, 1100,
        EncounterMapActivityState::Inactive, {}, true);
    b[0] = MakeMapObservation(group, membership, mapB, 1100,
        EncounterMapActivityState::Inactive, {}, true);
    Check(PublishEncounterMapPartitionObservationFrame(mapA, 1100, a) ==
              EncounterMapPartitionPublishResult::Accepted &&
          PublishEncounterMapPartitionObservationFrame(mapB, 1100, b) ==
              EncounterMapPartitionPublishResult::Accepted,
          "both Map partitions publish complete inactive evidence");

    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1100),
        1100, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 1100, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active,
          "encounter remains Active during its settle window");

    a[0] = MakeMapObservation(group, membership, mapA, 1600,
        EncounterMapActivityState::Inactive, {}, true);
    b[0] = MakeMapObservation(group, membership, mapB, 1600,
        EncounterMapActivityState::Inactive, {}, true);
    PublishEncounterMapPartitionObservationFrame(mapA, 1600, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 1600, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1600),
        1600, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 1600, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Ended &&
          frame.encounter.encounterId == firstEncounterId,
          "all-Map inactive evidence ends the same encounter after settle");
    Check(LookupCurrentEncounterObservation(
              group, membership, 1600, 500, lookupFrame) ==
              EncounterObservationLookupResult::NoActiveEncounter,
          "an ended Group-wide session is no longer an active spatial encounter");

    a[0] = MakeMapObservation(group, membership, mapA, 1700,
        EncounterMapActivityState::Active,
        { MakeCreature(1403, 14507, mapA) });
    b[0] = MakeMapObservation(group, membership, mapB, 1700,
        EncounterMapActivityState::Active, {});
    PublishEncounterMapPartitionObservationFrame(mapA, 1700, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 1700, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 1700),
        1700, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 1700, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active &&
          frame.encounter.encounterId != firstEncounterId,
          "a later combat creates a new Group-scoped encounter identity");
    Check(LookupCurrentEncounterObservation(
              group, membership, 1700, 500, lookupFrame) ==
              EncounterObservationLookupResult::Current,
          "a successor Group-wide session is visible as Current");

    Check(RetireEncounterMapPartition(mapA),
          "the exact current Map lifetime can be retired");
    Check(!RetireEncounterMapPartition(MakePartition(309, 41, 7)),
          "late destruction of an old Map lifetime cannot retire a replacement");
    std::vector<EncounterMapPartitionCursor> partitions;
    Check(CopyEncounterMapPartitionsForGroup(group, partitions) == 1 &&
          partitions.front().partition == mapB,
          "retired Map source is removed without disturbing peer Map");
    ClearEncounterObservationStoresForTests();
}


void TestEncounterMapObjectRosterLifecycleAndLifetime()
{
    ClearEncounterObservationStoresForTests();
    MapPartitionIdentity const first = MakePartition(309, 71, 8);
    MapPartitionIdentity const replacement = MakePartition(309, 71, 9);
    std::vector<EncounterMapObjectIdentity> objects;
    bool truncated = false;
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, true),
          "Map Creature create accepted into exact lifetime roster");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7002, 180100, EncounterSubjectKind::GameObject, true),
          "Map GameObject create accepted into exact lifetime roster");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, true),
          "duplicate create notification is idempotent");
    Check(CopyEncounterMapObjectRoster(first, objects, truncated) &&
          objects.size() == 2 && !truncated &&
          objects[0].guid == 7001 &&
          objects[0].kind == EncounterSubjectKind::Creature &&
          objects[1].guid == 7002 &&
          objects[1].kind == EncounterSubjectKind::GameObject,
          "Map object roster is deterministic and type-preserving");
    std::vector<EncounterMapObjectIdentity> removals;
    bool removalTruncated = false;
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, false,
              EncounterMapObjectRemovalKind::GridUnload) &&
          CopyEncounterMapObjectRoster(first, objects, truncated) &&
          objects.size() == 1 && objects.front().guid == 7002 &&
          CopyEncounterMapObjectRemovalRoster(first, removals, removalTruncated) &&
          removals.empty() && !removalTruncated,
          "Grid unload removes live roster membership without a terminal tombstone");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, true) &&
          CopyEncounterMapObjectRoster(first, objects, truncated) &&
          objects.size() == 2 && objects.front().guid == 7001,
          "reloaded Map object is positively re-added after grid eviction");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, false,
              EncounterMapObjectRemovalKind::Terminal) &&
          CopyEncounterMapObjectRoster(first, objects, truncated) &&
          objects.size() == 1 && objects.front().guid == 7002 &&
          CopyEncounterMapObjectRemovalRoster(first, removals, removalTruncated) &&
          removals.size() == 1 && !removalTruncated &&
          removals.front().guid == 7001 &&
          removals.front().kind == EncounterSubjectKind::Creature,
          "terminal removal retires live membership and records the exact GUID");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, true) &&
          CopyEncounterMapObjectRemovalRoster(first, removals, removalTruncated) &&
          removals.empty() &&
          CopyEncounterMapObjectRoster(first, objects, truncated) &&
          objects.size() == 2,
          "a positive reappearance clears only that GUID's terminal tombstone");
    Check(ObserveEncounterMapObjectLifecycle(
              first, 7001, 14507, EncounterSubjectKind::Creature, false) &&
          CopyEncounterMapObjectRemovalRoster(first, removals, removalTruncated) &&
          removals.size() == 1 && removals.front().guid == 7001,
          "the default removal kind remains terminal for existing callers");
    Check(ObserveEncounterMapObjectLifecycle(
              replacement, 8001, 14507, EncounterSubjectKind::Creature, true),
          "new Map lifetime replaces prior roster");
    Check(CopyEncounterMapObjectRemovalRoster(
              replacement, removals, removalTruncated) &&
          removals.empty() && !removalTruncated,
          "replacement Map lifetime inherits no terminal removal tombstones");
    Check(!ObserveEncounterMapObjectLifecycle(
              first, 7003, 14507, EncounterSubjectKind::Creature, true),
          "late old-lifetime object create is rejected");
    Check(CopyEncounterMapObjectRoster(replacement, objects, truncated) &&
          objects.size() == 1 && objects.front().guid == 8001,
          "replacement roster contains no prior-lifetime objects");
    Check(!RetireEncounterMapObjectRoster(first),
          "old Map destruction cannot retire replacement roster");
    Check(ObserveEncounterMapObjectLifecycle(
              replacement, 8001, 14507, EncounterSubjectKind::Creature, false) &&
          CopyEncounterMapObjectRemovalRoster(
              replacement, removals, removalTruncated) &&
          removals.size() == 1 && removals.front().guid == 8001,
          "replacement lifetime can record its own terminal removal");
    Check(RetireEncounterMapObjectRoster(replacement) &&
          !CopyEncounterMapObjectRoster(replacement, objects, truncated) &&
          !CopyEncounterMapObjectRemovalRoster(
              replacement, removals, removalTruncated),
          "exact Map destruction retires live roster and removal tombstones");
    Check(!ObserveEncounterMapObjectLifecycle(
              replacement, 8002, 14507, EncounterSubjectKind::Creature, true),
          "retired Map lifetime rejects late object creates");
    MapPartitionIdentity const nextReplacement = MakePartition(309, 71, 10);
    Check(ObserveEncounterMapObjectLifecycle(
              nextReplacement, 9001, 14507, EncounterSubjectKind::Creature, true) &&
          CopyEncounterMapObjectRoster(nextReplacement, objects, truncated) &&
          objects.size() == 1 && objects.front().guid == 9001,
          "strictly newer lifetime can initialize after retirement");
    ClearEncounterObservationStoresForTests();
}

void TestTerminalRemovalIsPublishedWithPartialSubjectCensus()
{
    ClearEncounterObservationStoresForTests();
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const map = MakePartition(309, 74, 25);
    std::vector<GroupIdentity> const activeGroups(1, group);

    Check(ObserveEncounterMapObjectLifecycle(
              map, 9901u, 14507u, EncounterSubjectKind::Creature, true),
          "source Creature Add is retained in the exact Map roster");
    Check(ObserveEncounterMapObjectLifecycle(
              map, 9901u, 14507u, EncounterSubjectKind::Creature, false,
              EncounterMapObjectRemovalKind::GridUnload),
          "GridUnload is recorded as a residency transition");
    std::vector<EncounterMapObjectIdentity> removals;
    bool removalsTruncated = false;
    Check(CopyEncounterMapObjectRemovalRoster(
              map, removals, removalsTruncated) &&
          removals.empty() && !removalsTruncated,
          "GridUnload does not create a terminal-removal fact");

    EncounterMapPartitionObservation observation = MakeMapObservation(
        group, membership, map, 3000u, EncounterMapActivityState::Active, {});
    observation.completeness = ObservationCompleteness::Partial;
    observation.removedObjects = removals;
    PublishEncounterMapPartitionObservationFrame(map, 3000u, {observation});
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {map}, 3000u),
        3000u, 500u, 100u, 500u);
    EndEncounterObservationWorldFrame(activeGroups);

    EncounterObservationFrame frame;
    Check(CopyCurrentEncounterObservation(
              group, membership, 3000u, 500u, frame) &&
          frame.completeness == ObservationCompleteness::Partial &&
          frame.removedSubjects.empty(),
          "a missing subject in a Partial census remains absence, not Despawn evidence");

    Check(ObserveEncounterMapObjectLifecycle(
              map, 9901u, 14507u, EncounterSubjectKind::Creature, true),
          "grid reload positively re-adds the Creature");
    Check(ObserveEncounterMapObjectLifecycle(
              map, 9901u, 14507u, EncounterSubjectKind::Creature, false,
              EncounterMapObjectRemovalKind::Terminal),
          "permanent world removal is recorded as a terminal event");
    Check(CopyEncounterMapObjectRemovalRoster(
              map, removals, removalsTruncated) &&
          removals.size() == 1u && !removalsTruncated &&
          removals.front().guid == 9901u,
          "exact terminal removal is retained in the Map lifetime ledger");

    observation = MakeMapObservation(
        group, membership, map, 3050u, EncounterMapActivityState::Active, {});
    observation.completeness = ObservationCompleteness::Partial;
    observation.removedObjects = removals;
    PublishEncounterMapPartitionObservationFrame(map, 3050u, {observation});
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {map}, 3050u),
        3050u, 500u, 100u, 500u);
    EndEncounterObservationWorldFrame(activeGroups);

    Check(CopyCurrentEncounterObservation(
              group, membership, 3050u, 500u, frame) &&
          frame.completeness == ObservationCompleteness::Partial &&
          frame.removedSubjects.size() == 1u &&
          frame.removedSubjects.front().guid == 9901u &&
          frame.removedSubjects.front().kind == EncounterSubjectKind::Creature &&
          frame.removedSubjects.front().sourcePartition == map,
          "terminal removal crosses into the detached Encounter frame under Partial census");
    Check(ValidateEncounterObservationFrame(
              frame, group, membership, 3050u, 500u) ==
              EncounterObservationValidationResult::AcceptedPartial,
          "an exact terminal-removal fact is contract-valid in a Partial Encounter frame");

    observation = MakeMapObservation(
        group, membership, map, 3100u, EncounterMapActivityState::Active, {});
    observation.completeness = ObservationCompleteness::Partial;
    observation.removedObjects = removals;
    observation.removedObjectsTruncated = true;
    PublishEncounterMapPartitionObservationFrame(map, 3100u, {observation});
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {map}, 3100u),
        3100u, 500u, 100u, 500u);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(
              group, membership, 3100u, 500u, frame) &&
          frame.removedSubjectPartitionsTruncated.size() == 1u &&
          frame.removedSubjectPartitionsTruncated.front() == map &&
          ValidateEncounterObservationFrame(
              frame, group, membership, 3100u, 500u) ==
              EncounterObservationValidationResult::AcceptedPartial,
          "removal-history overflow is explicit and scoped to the exact current Map lifetime");

    ClearEncounterObservationStoresForTests();
}

void TestTerminalRemovalAggregateCapacityIsBounded()
{
    ClearEncounterObservationStoresForTests();
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const mapA = MakePartition(309, 78, 30);
    MapPartitionIdentity const mapB = MakePartition(310, 79, 31);
    std::vector<GroupIdentity> const activeGroups(1, group);

    EncounterMapPartitionObservation sourceA = MakeMapObservation(
        group, membership, mapA, 4000u, EncounterMapActivityState::Active, {});
    EncounterMapPartitionObservation sourceB = MakeMapObservation(
        group, membership, mapB, 4000u, EncounterMapActivityState::Active, {});
    sourceA.completeness = ObservationCompleteness::Partial;
    sourceB.completeness = ObservationCompleteness::Partial;
    for (std::uint32_t i = 0; i < 300u; ++i)
    {
        EncounterMapObjectIdentity first;
        first.guid = 20000u + i;
        first.entry = 14507u;
        first.kind = EncounterSubjectKind::Creature;
        sourceA.removedObjects.push_back(first);

        EncounterMapObjectIdentity second;
        second.guid = 30000u + i;
        second.entry = 14507u;
        second.kind = EncounterSubjectKind::Creature;
        sourceB.removedObjects.push_back(second);
    }
    Check(PublishEncounterMapPartitionObservationFrame(
              mapA, 4000u, {sourceA}) ==
              EncounterMapPartitionPublishResult::Accepted &&
          PublishEncounterMapPartitionObservationFrame(
              mapB, 4000u, {sourceB}) ==
              EncounterMapPartitionPublishResult::Accepted,
          "each Map partition accepts its independently bounded removal ledger");

    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 4000u),
        4000u, 500u, 100u, 500u);
    EndEncounterObservationWorldFrame(activeGroups);

    EncounterObservationFrame frame;
    Check(CopyCurrentEncounterObservation(
              group, membership, 4000u, 500u, frame) &&
          frame.completeness == ObservationCompleteness::Partial,
          "bounded terminal-removal aggregation preserves the Partial encounter census");
    Check(frame.removedSubjects.size() == MaxEncounterObservationSubjects &&
          frame.removedSubjectPartitionsTruncated.size() == 1u &&
          frame.removedSubjectPartitionsTruncated.front() == mapB,
          "Group-wide removal values stay within 512 and identify the exact overflowing Map lifetime");
    Check(ValidateEncounterObservationFrame(
              frame, group, membership, 4000u, 500u) ==
              EncounterObservationValidationResult::AcceptedPartial,
          "bounded aggregate removal frame remains contract-valid");

    ClearEncounterObservationStoresForTests();
}

void TestAuthoritativeActivityIndependentFromPartialSubjectCensus()
{
    ClearEncounterObservationStoresForTests();
    GroupIdentity const group = MakeGroup();
    MembershipGeneration const membership = MakeMembership();
    MapPartitionIdentity const mapA = MakePartition(309, 51, 18);
    MapPartitionIdentity const mapB = MakePartition(309, 52, 19);
    std::vector<GroupIdentity> const activeGroups(1, group);
    std::vector<EncounterMapPartitionObservation> a(1);
    std::vector<EncounterMapPartitionObservation> b(1);

    a[0] = MakeMapObservation(group, membership, mapA, 2000,
        EncounterMapActivityState::Active,
        { MakeCreature(1501, 14507, mapA) });
    b[0] = MakeMapObservation(group, membership, mapB, 2000,
        EncounterMapActivityState::Active, {});
    a[0].completeness = ObservationCompleteness::Partial;
    b[0].completeness = ObservationCompleteness::Partial;
    PublishEncounterMapPartitionObservationFrame(mapA, 2000, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 2000, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 2000),
        2000, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);

    EncounterObservationFrame frame;
    Check(CopyCurrentEncounterObservation(group, membership, 2000, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active &&
          frame.completeness == ObservationCompleteness::Partial,
          "positive combat starts an encounter without a complete subject census");
    Check(IsCurrentEncounterLifecycleObservation(
              frame, group, membership, 2000, 500),
          "a fresh Active lifecycle is consumable despite Partial subject census");
    std::uint64_t const encounterId = frame.encounter.encounterId;

    a[0] = MakeMapObservation(group, membership, mapA, 2050,
        EncounterMapActivityState::Inactive, {});
    b[0] = MakeMapObservation(group, membership, mapB, 2050,
        EncounterMapActivityState::Inactive, {});
    a[0].completeness = ObservationCompleteness::Partial;
    b[0].completeness = ObservationCompleteness::Partial;
    PublishEncounterMapPartitionObservationFrame(mapA, 2050, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 2050, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 2050),
        2050, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 2050, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active &&
          frame.completeness == ObservationCompleteness::Partial,
          "untrusted Inactive claims on Partial sources normalize to Unknown");

    a[0] = MakeMapObservation(group, membership, mapA, 2100,
        EncounterMapActivityState::Inactive, {}, true);
    b[0] = MakeMapObservation(group, membership, mapB, 2100,
        EncounterMapActivityState::Inactive, {});
    a[0].completeness = ObservationCompleteness::Partial;
    b[0].completeness = ObservationCompleteness::Partial;
    PublishEncounterMapPartitionObservationFrame(mapA, 2100, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 2100, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 2100),
        2100, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 2100, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active,
          "one unsupported Map partition prevents Group-wide Inactive");

    a[0] = MakeMapObservation(group, membership, mapA, 2150,
        EncounterMapActivityState::Inactive, {}, true);
    b[0] = MakeMapObservation(group, membership, mapB, 2150,
        EncounterMapActivityState::Inactive, {}, true);
    a[0].completeness = ObservationCompleteness::Partial;
    b[0].completeness = ObservationCompleteness::Partial;
    PublishEncounterMapPartitionObservationFrame(mapA, 2150, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 2150, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 2150),
        2150, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 2150, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Active &&
          frame.completeness == ObservationCompleteness::Partial &&
          frame.encounter.encounterId == encounterId,
          "authoritative Inactive starts settle while the subject census stays Partial");

    a[0] = MakeMapObservation(group, membership, mapA, 2650,
        EncounterMapActivityState::Inactive, {}, true);
    b[0] = MakeMapObservation(group, membership, mapB, 2650,
        EncounterMapActivityState::Inactive, {}, true);
    a[0].completeness = ObservationCompleteness::Partial;
    b[0].completeness = ObservationCompleteness::Partial;
    PublishEncounterMapPartitionObservationFrame(mapA, 2650, a);
    PublishEncounterMapPartitionObservationFrame(mapB, 2650, b);
    BeginEncounterObservationWorldFrame();
    ProcessEncounterObservationGroupFrame(
        MakeGroupObservation(group, membership, {mapA, mapB}, 2650),
        2650, 500, 100, 500);
    EndEncounterObservationWorldFrame(activeGroups);
    Check(CopyCurrentEncounterObservation(group, membership, 2650, 500, frame) &&
          frame.lifecycle == EncounterLifecycleState::Ended &&
          frame.completeness == ObservationCompleteness::Partial &&
          frame.encounter.encounterId == encounterId,
          "authoritative lifecycle can end after settle without upgrading subject completeness");
    Check(IsCurrentEncounterLifecycleObservation(
              frame, group, membership, 2650, 500),
          "a fresh Ended lifecycle is consumable despite Partial subject census");

    EncounterObservationFrame unknown = frame;
    unknown.completeness = ObservationCompleteness::Unknown;
    Check(!IsCurrentEncounterLifecycleObservation(
              unknown, group, membership, 2650, 500),
          "Unknown subject census never authorizes lifecycle reconciliation");
    Check(!IsCurrentEncounterLifecycleObservation(
              frame, group, membership, 3151, 500),
          "stale lifecycle frame cannot retire objective work");
    MembershipGeneration wrongMembership = membership;
    ++wrongMembership.value;
    Check(!IsCurrentEncounterLifecycleObservation(
              frame, group, wrongMembership, 2650, 500),
          "lifecycle frame from an older Group membership cannot be consumed");
    GroupIdentity wrongGroup = group;
    ++wrongGroup.generation;
    Check(!IsCurrentEncounterLifecycleObservation(
              frame, wrongGroup, membership, 2650, 500),
          "lifecycle frame from a different Group lifetime cannot be consumed");

    ClearEncounterObservationStoresForTests();
}

} // namespace

int main()
{
    TestGameObjectStateContract();
    TestInstanceSourceRosterValidationAndCursorCopy();
    TestMapCursorEpochAndPartialInvalidation();
    TestTwoMapEncounterReduction();
    TestInstanceSourceSubjectBindingAmbiguityAndUnknown();
    TestPositiveAuraPhaseEvidenceIsPositiveOnly();
    TestJeklikBatFormIsPositivePhaseOneEvidence();
    TestInstanceSourceProgressGroupsAreMapScopedAndFailClosed();
    TestMissingStaleAndIncompletePartitionsFailClosed();
    TestDuplicateSubjectsAndSampleSkew();
    TestWorldStoreEncounterLifecycleAndMapLifetime();
    TestAuthoritativeActivityIndependentFromPartialSubjectCensus();
    TestEncounterMapObjectRosterLifecycleAndLifetime();
    TestTerminalRemovalIsPublishedWithPartialSubjectCensus();
    TestTerminalRemovalAggregateCapacityIsBounded();

    if (failures)
    {
        std::cerr << "Encounter observation pipeline failures: "
                  << failures << std::endl;
        return EXIT_FAILURE;
    }

    std::cout << "Encounter observation pipeline tests passed" << std::endl;
    return EXIT_SUCCESS;
}
