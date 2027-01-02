#include "EncounterObservationContract.h"

#include <cstdlib>
#include <iostream>
#include <limits>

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

EncounterObservationFrame MakeFrame()
{
    EncounterObservationFrame frame;
    frame.group.coreGroupId = 17;
    frame.group.generation = 4;
    frame.membership.value = 3;
    frame.encounter.group = frame.group;
    frame.encounter.encounterId = 991;
    frame.encounter.generation = 2;
    frame.epoch.value = 7;
    frame.sampledAtMs = 1000;
    frame.completeness = ObservationCompleteness::Complete;
    frame.lifecycle = EncounterLifecycleState::Active;
    frame.phaseKnown = true;
    frame.phaseId = 1;

    EncounterObservationPartition partition;
    partition.identity.mapId = 309;
    partition.identity.instanceId = 41;
    partition.identity.lifetimeGeneration = 8;
    partition.epoch.value = 1;
    partition.sampledAtMs = 995;
    partition.completeness = ObservationCompleteness::Complete;
    frame.partitions.push_back(partition);

    EncounterSubjectObservation boss;
    boss.guid = 0xF130000000012345ULL;
    boss.entry = 14507;
    boss.kind = EncounterSubjectKind::Creature;
    boss.sourcePartition = partition.identity;
    boss.validFields = EncounterSubjectHasPosition |
        EncounterSubjectHasHealth | EncounterSubjectHasVictim |
        EncounterSubjectHasCast | EncounterSubjectHasAuras;
    boss.alive = EncounterFactState::True;
    boss.health = 7500;
    boss.maxHealth = 10000;
    boss.victim.state = EncounterGuidFactState::Present;
    boss.victim.value = 0x0000000000000101ULL;
    boss.position.x = 10.0f;
    boss.position.y = 20.0f;
    boss.position.z = 30.0f;
    boss.position.orientation = 1.5f;
    boss.hasCast = EncounterFactState::False;
    frame.subjects.push_back(boss);
    return frame;
}

void TestCompleteFrameAndUnknownSemantics()
{
    EncounterObservationFrame frame = MakeFrame();
    EncounterObservationValidationResult result =
        ValidateEncounterObservationFrame(frame, frame.group,
                                           frame.membership, 1010, 100);
    Check(result == EncounterObservationValidationResult::AcceptedComplete,
          "fresh complete encounter frame is accepted");

    frame.completeness = ObservationCompleteness::Unknown;
    frame.lifecycle = EncounterLifecycleState::Unknown;
    frame.phaseKnown = false;
    frame.phaseId = 0;
    frame.subjects.clear();
    result = ValidateEncounterObservationFrame(frame, frame.group,
                                                frame.membership, 1010, 100);
    Check(result == EncounterObservationValidationResult::AcceptedUnknown,
          "Unknown remains an accepted but explicitly Unknown frame");
    Check(!CanTreatMissingAsAbsent(frame.completeness),
          "Unknown frame cannot treat missing subjects as absent");

    frame.completeness = ObservationCompleteness::Partial;
    frame.partitions.front().completeness = ObservationCompleteness::Partial;
    result = ValidateEncounterObservationFrame(frame, frame.group,
                                                frame.membership, 1010, 100);
    Check(result == EncounterObservationValidationResult::AcceptedPartial,
          "Partial frame remains distinct from Complete");
    Check(!CanTreatMissingAsAbsent(frame.completeness),
          "Partial frame cannot treat missing subjects as absent");
}

void TestIdentityAndFreshnessFences()
{
    EncounterObservationFrame frame = MakeFrame();
    GroupIdentity other = frame.group;
    ++other.generation;
    Check(ValidateEncounterObservationFrame(frame, other, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::WrongGroup,
          "foreign Group identity is rejected");

    MembershipGeneration oldMembership = frame.membership;
    ++oldMembership.value;
    Check(ValidateEncounterObservationFrame(frame, frame.group, oldMembership,
                                            1010, 100) ==
              EncounterObservationValidationResult::StaleMembership,
          "stale membership generation is rejected");

    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1200, 50) ==
              EncounterObservationValidationResult::StaleSample,
          "old encounter sample is rejected");

    frame.sampledAtMs = 0xfffffff0u;
    frame.partitions.front().sampledAtMs = 0xfffffff0u;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            0x20u, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "freshness checks preserve uint32 millisecond clock wrap");

    frame.sampledAtMs = 0x30u;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            0x20u, 100) ==
              EncounterObservationValidationResult::FutureSample,
          "future sample is rejected");
}

void TestPartitionAndSubjectFences()
{
    EncounterObservationFrame frame = MakeFrame();
    frame.partitions.front().completeness = ObservationCompleteness::Partial;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::IncompletePartition,
          "Complete frame cannot contain a Partial source partition");

    frame = MakeFrame();
    frame.partitions.push_back(frame.partitions.front());
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::DuplicatePartition,
          "duplicate Map lifetime partition is rejected");

    frame = MakeFrame();
    frame.subjects.push_back(frame.subjects.front());
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::DuplicateSubject,
          "duplicate subject in the same Map lifetime is rejected");

    frame = MakeFrame();
    MapPartitionIdentity secondIdentity = frame.partitions.front().identity;
    secondIdentity.mapId = 310u;
    secondIdentity.instanceId = 42u;
    secondIdentity.lifetimeGeneration = 9u;
    EncounterObservationPartition secondPartition;
    secondPartition.identity = secondIdentity;
    secondPartition.epoch.value = 2u;
    secondPartition.sampledAtMs = 995u;
    secondPartition.completeness = ObservationCompleteness::Partial;
    frame.partitions.front().completeness = ObservationCompleteness::Partial;
    frame.partitions.push_back(secondPartition);
    EncounterSubjectObservation secondSubject = frame.subjects.front();
    secondSubject.sourcePartition = secondIdentity;
    frame.subjects.push_back(secondSubject);
    frame.completeness = ObservationCompleteness::Partial;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::AcceptedPartial,
          "equal Creature GUIDs in different Map lifetimes remain distinct subjects");

    frame = MakeFrame();
    frame.subjects.front().sourcePartition.lifetimeGeneration++;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::SubjectPartitionMissing,
          "subject from an unregistered Map lifetime is rejected");

    frame = MakeFrame();
    frame.subjects.front().kind = EncounterSubjectKind::Unknown;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::InvalidSubject,
          "unknown subject kind is rejected");
}

void TestInstanceSourcePartitionContract()
{
    EncounterObservationFrame frame = MakeFrame();
    EncounterObservationPartition& firstPartition = frame.partitions.front();
    firstPartition.fresh = true;
    firstPartition.usable = true;
    EncounterObservationInstanceSourcePartition first;
    first.partition = firstPartition.identity;
    first.snapshot.sourceSetId = 309;
    first.snapshot.schemaVersion = 1;
    first.snapshot.completeness = EncounterInstanceSourceCompleteness::Partial;
    first.snapshot.sources.push_back({1, EncounterInstanceSourceState::InProgress, 14507});
    first.snapshot.sources.front().phaseEvidenceAuraSpellId = 24190;
    first.snapshot.sources.front().positivePhaseId = 2;
    first.subjectBindings.push_back({1,
        EncounterInstanceSourceSubjectBindingState::Unique,
        frame.subjects.front().guid});
    frame.instanceSourcePartitions.push_back(first);
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "Partial script roster does not downgrade complete subject census");

    EncounterAuraObservation phaseAura;
    phaseAura.spellId = 24190;
    phaseAura.targetGuid = frame.subjects.front().guid;
    frame.subjects.front().auras.push_back(phaseAura);
    frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId = 2;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "positive phase ID is accepted only with the exact Unique subject's observed Aura");

    frame.subjects.front().auras.clear();
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch,
          "validator rejects phase evidence after the marker Aura disappears");
    frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId = 0;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "marker Aura absence leaves phase Unknown, not Phase 1");

    frame.subjects.front().validFields &= ~EncounterSubjectHasAuras;
    frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId = 2;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch,
          "validator rejects phase claims when Aura completeness is Unknown");
    frame.instanceSourcePartitions.front().subjectBindings.front().observedPhaseId = 0;
    frame.subjects.front().validFields |= EncounterSubjectHasAuras;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "Unknown Aura completeness remains an accepted Unknown phase");

    EncounterInstanceSourceSubjectBinding invalidAmbiguousPhase;
    invalidAmbiguousPhase.sourceId = 1;
    invalidAmbiguousPhase.state = EncounterInstanceSourceSubjectBindingState::Ambiguous;
    invalidAmbiguousPhase.observedPhaseId = 2;
    Check(!invalidAmbiguousPhase.IsValid(),
          "Ambiguous source binding cannot carry positive phase evidence");

    frame.instanceSourcePartitions.front().subjectBindings.front().subjectGuid++;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch,
          "Unique binding must point to the exact positively observed Creature GUID");
    frame.instanceSourcePartitions.front().subjectBindings.front().subjectGuid =
        frame.subjects.front().guid;

    EncounterSubjectObservation secondBoss = frame.subjects.front();
    secondBoss.guid++;
    frame.subjects.push_back(secondBoss);
    frame.instanceSourcePartitions.front().subjectBindings.front().state =
        EncounterInstanceSourceSubjectBindingState::Ambiguous;
    frame.instanceSourcePartitions.front().subjectBindings.front().subjectGuid = 0;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "Ambiguous binding with multiple same-entry observations is accepted without choosing a GUID");

    frame.instanceSourcePartitions.front().subjectBindings.front().state =
        EncounterInstanceSourceSubjectBindingState::Unknown;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InstanceSourceSubjectBindingMismatch,
          "Unknown binding cannot suppress an available positive match");

    frame.subjects.pop_back();
    frame.instanceSourcePartitions.front().subjectBindings.front().state =
        EncounterInstanceSourceSubjectBindingState::Unique;
    frame.instanceSourcePartitions.front().subjectBindings.front().subjectGuid =
        frame.subjects.front().guid;
    frame.instanceSourcePartitions.clear();
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::MissingInstanceSourcePartition,
          "usable Map partition cannot silently omit even an Unknown source snapshot");
    frame.instanceSourcePartitions.push_back(first);

    EncounterObservationInstanceSourcePartition duplicate = first;
    frame.instanceSourcePartitions.push_back(duplicate);
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::DuplicateInstanceSourcePartition,
          "duplicate source partition is rejected");

    frame.instanceSourcePartitions.pop_back();
    frame.instanceSourcePartitions.front().partition.lifetimeGeneration++;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InvalidInstanceSourcePartition,
          "source values from a different Map lifetime are rejected");

    frame.instanceSourcePartitions.front().partition = firstPartition.identity;
    EncounterObservationPartition secondPartition = firstPartition;
    secondPartition.identity.instanceId = 42;
    frame.partitions.push_back(secondPartition);
    EncounterObservationInstanceSourcePartition second = first;
    second.partition = secondPartition.identity;
    second.snapshot.schemaVersion = 2;
    frame.instanceSourcePartitions.push_back(second);
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership, 1010, 100) ==
              EncounterObservationValidationResult::InstanceSourceSchemaConflict,
          "same provider cannot mix schema versions across Map partitions");
}

void TestSubjectFactsAndGameObjectContract()
{
    EncounterObservationFrame frame = MakeFrame();
    frame.subjects.front().position.x =
        std::numeric_limits<float>::quiet_NaN();
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::InvalidSubject,
          "non-finite spatial observation is rejected");

    frame = MakeFrame();
    frame.subjects.front().health = frame.subjects.front().maxHealth + 1;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::InvalidSubject,
          "health greater than maximum is rejected");

    frame = MakeFrame();
    EncounterSubjectObservation& boss = frame.subjects.front();
    EncounterAuraObservation aura;
    aura.spellId = 24259;
    aura.casterGuid = boss.guid;
    aura.targetGuid = boss.guid + 1;
    boss.auras.push_back(aura);
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::InvalidSubject,
          "Aura target must match the observed subject");

    frame = MakeFrame();
    EncounterSubjectObservation object;
    object.guid = 0xF130000000067890ULL;
    object.entry = 180347;
    object.kind = EncounterSubjectKind::GameObject;
    object.sourcePartition = frame.partitions.front().identity;
    object.validFields = EncounterSubjectHasInteraction;
    object.interactionAvailable = EncounterFactState::True;
    frame.subjects.push_back(object);
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::AcceptedComplete,
          "GameObject interaction availability is represented as a detached fact");

    frame.subjects.back().interactionAvailable = EncounterFactState::Unknown;
    Check(ValidateEncounterObservationFrame(frame, frame.group, frame.membership,
                                            1010, 100) ==
              EncounterObservationValidationResult::InvalidSubject,
          "known interaction field cannot silently contain Unknown");
}
}

int main()
{
    TestCompleteFrameAndUnknownSemantics();
    TestIdentityAndFreshnessFences();
    TestPartitionAndSubjectFences();
    TestSubjectFactsAndGameObjectContract();
    TestInstanceSourcePartitionContract();

    if (failures)
    {
        std::cerr << "Encounter observation contract failures: "
                  << failures << std::endl;
        return EXIT_FAILURE;
    }

    std::cout << "Encounter observation contract tests passed" << std::endl;
    return EXIT_SUCCESS;
}
