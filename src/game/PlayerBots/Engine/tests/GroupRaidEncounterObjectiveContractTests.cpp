#include "GroupRaidEncounterObjectiveContract.h"

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace PartyBotEngine;
using namespace PartyBotEngine::GroupRaid;

namespace {
int failures = 0;

void Check(bool ok, char const* name)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << name << std::endl;
        ++failures;
    }
}

EncounterObjectiveCandidate MakeCandidate()
{
    EncounterObjectiveCandidate candidate;
    candidate.identity.encounter.group.coreGroupId = 77;
    candidate.identity.encounter.group.generation = 9;
    candidate.identity.encounter.encounterId = 101;
    candidate.identity.encounter.generation = 3;
    candidate.identity.objectiveId = 0x4d570001u;
    candidate.identity.generation = 2;
    candidate.sourceObservationEpoch.value = 12;
    candidate.subjectGuid = 9001;
    candidate.subjectPartition = {1u, 1u, 1u};
    candidate.requiredActorCount = 1;
    candidate.maximumActorCount = 1;
    candidate.eligibleRoleMask = 0x3u;
    candidate.eligibleClassMask = 0x10u;
    candidate.requiredSpellIds = {7001u, 7002u};
    candidate.priority = 500u;
    candidate.successEvidence.kind =
        EncounterObjectiveEvidenceKind::ObservedSpellAction;
    candidate.successEvidence.actorGuid = 3001;
    candidate.successEvidence.spellId = 7001u;
    return candidate;
}

void TestObjectiveIdentityIsGroupAndEncounterScoped()
{
    EncounterObjectiveCandidate candidate = MakeCandidate();
    Check(candidate.IsValid(),
          "valid objective carries exact Group/encounter/objective generations");

    EncounterObjectiveIdentity same = candidate.identity;
    Check(same == candidate.identity && !(same != candidate.identity),
          "objective identity equality includes all generations");
    ++same.generation;
    Check(same != candidate.identity,
          "objective reactivation advances its own generation");

    candidate.identity.encounter.group.generation = 0;
    Check(!candidate.IsValid(),
          "objective rejects an invalid Group generation");
    candidate = MakeCandidate();
    candidate.identity.encounter.generation = 0;
    Check(!candidate.IsValid(),
          "objective rejects an invalid encounter generation");
    candidate = MakeCandidate();
    candidate.identity.objectiveId = 0;
    Check(!candidate.IsValid(),
          "objective rejects a missing content objective ID");
    candidate = MakeCandidate();
    candidate.identity.generation = 0;
    Check(!candidate.IsValid(),
          "objective rejects a missing objective generation");
    candidate = MakeCandidate();
    candidate.sourceObservationEpoch.value = 0;
    Check(!candidate.IsValid(),
          "objective rejects a missing source observation epoch");
    candidate = MakeCandidate();
    candidate.subjectGuid = 0;
    Check(!candidate.IsValid(),
          "subject-bound objective rejects a missing subject");
    candidate = MakeCandidate();
    candidate.subjectPartition.lifetimeGeneration = 0;
    Check(!candidate.IsValid(),
          "subject-bound objective rejects a missing Map lifetime identity");
}

void TestObjectiveActorCapacityAndEligibilityAreBounded()
{
    EncounterObjectiveCandidate candidate = MakeCandidate();
    // This is the generic multi-actor case; the MakeCandidate default pins
    // the Spell evidence to one actor and therefore must not be reused here.
    candidate.successEvidence.actorGuid = 0;
    candidate.requiredActorCount = 3;
    candidate.maximumActorCount = 5;
    Check(candidate.IsValid(),
          "multi-actor objective supports a bounded seat capacity");

    candidate.requiredActorCount = 0;
    Check(!candidate.IsValid(), "objective requires at least one actor");
    candidate = MakeCandidate();
    candidate.requiredActorCount = 4;
    candidate.maximumActorCount = 3;
    Check(!candidate.IsValid(),
          "objective rejects capacity below its required actor count");
    candidate = MakeCandidate();
    candidate.maximumActorCount =
        static_cast<std::uint8_t>(MaxEncounterObjectiveActors + 1u);
    Check(!candidate.IsValid(),
          "objective cannot require more actors than a 40-member Group");
    candidate = MakeCandidate();
    candidate.eligibleRoleMask = 0;
    candidate.eligibleClassMask = 0;
    Check(candidate.IsValid(),
          "zero role/class masks explicitly mean unrestricted eligibility");

    candidate = MakeCandidate();
    candidate.requiredSpellIds.clear();
    Check(candidate.IsValid(),
          "objective without ability requirements accepts any capability profile");
    candidate.requiredSpellIds.assign(
        MaxEncounterObjectiveRequiredSpellIds + 1u, 7001u);
    Check(!candidate.IsValid(),
          "objective ability requirements have a fixed upper bound");
    candidate = MakeCandidate();
    candidate.requiredSpellIds.push_back(7001u);
    Check(!candidate.IsValid(),
          "objective rejects duplicate required ability IDs");
    candidate = MakeCandidate();
    candidate.requiredSpellIds[0] = 0;
    Check(!candidate.IsValid(),
          "objective rejects zero required ability IDs");
}

void TestObjectiveSuccessEvidenceIsExplicitAndFailClosed()
{
    EncounterObjectiveCandidate candidate = MakeCandidate();
    candidate.successEvidence.kind =
        EncounterObjectiveEvidenceKind::AuraPresentOnSubject;
    candidate.successEvidence.actorGuid = 0;
    candidate.successEvidence.spellId = 7001u;
    candidate.successEvidence.requiresCompleteObservation = false;
    Check(candidate.IsValid(),
          "positive Aura observation is valid without complete coverage");

    candidate.successEvidence.kind =
        EncounterObjectiveEvidenceKind::AuraAbsentFromSubject;
    candidate.successEvidence.requiresCompleteObservation = false;
    Check(!candidate.IsValid(),
          "Aura absence cannot be a success predicate under Partial evidence");
    candidate.successEvidence.requiresCompleteObservation = true;
    Check(candidate.IsValid(),
          "Aura absence explicitly requires a complete Aura observation");

    candidate.successEvidence.kind =
        EncounterObjectiveEvidenceKind::SubjectStateEquals;
    candidate.successEvidence.spellId = 0;
    candidate.successEvidence.stateValue = 4;
    candidate.successEvidence.requiresCompleteObservation = true;
    Check(candidate.IsValid(),
          "exact observed subject state can be used as success evidence");

    candidate.successEvidence.kind =
        EncounterObjectiveEvidenceKind::ObservedSpellAction;
    candidate.successEvidence.actorGuid = 3001;
    candidate.successEvidence.spellId = 7001u;
    candidate.successEvidence.stateValue = 0;
    candidate.successEvidence.requiresCompleteObservation = false;
    Check(candidate.IsValid(),
          "an exact observed actor action is valid contribution evidence");

    candidate.successEvidence.actorGuid = 0;
    Check(candidate.IsValid(),
          "a positively observed action may be attributed to any contributor");
    candidate.successEvidence.requiresCompleteObservation = true;
    Check(!candidate.IsValid(),
          "positive action events do not require whole-roster completeness");

    candidate.successEvidence.kind =
        static_cast<EncounterObjectiveEvidenceKind>(255u);
    candidate.successEvidence.requiresCompleteObservation = false;
    Check(!candidate.IsValid(),
          "unknown evidence kinds fail closed");
}

void TestObjectiveAssignmentKindIsTypedAndImmutable()
{
    EncounterObjectiveCandidate x=MakeCandidate(); Check(x.IsValid(),"default kind is valid");
    EncounterObjectiveCandidate y=x; y.assignmentKind=EncounterObjectiveAssignmentKind::WorldInteraction;
    Check(!SameEncounterObjectiveDefinition(x,y),"assignment kind immutable within generation");
    y.assignmentKind=static_cast<EncounterObjectiveAssignmentKind>(255u);
    Check(!y.IsValid(),"unknown assignment kind rejected");
}
void TestObjectiveDeadlineUsesWrapSafeSerialArithmetic()
{
    EncounterObjectiveCandidate candidate = MakeCandidate();
    Check(!candidate.IsExpired(0u),
          "objective without a deadline never expires");
    candidate.hasDeadline = true;
    candidate.deadlineAtMs = 5u;
    Check(candidate.IsValid(), "deadline-bearing objective is valid");
    Check(!candidate.IsExpired(4u), "future deadline remains live");
    Check(candidate.IsExpired(5u), "objective expires at its deadline");
    Check(candidate.IsExpired(6u), "objective remains expired after deadline");

    candidate.deadlineAtMs = std::numeric_limits<std::uint32_t>::max() - 2u;
    Check(!candidate.IsExpired(std::numeric_limits<std::uint32_t>::max() - 3u),
          "deadline remains live immediately before uint32 wrap");
    Check(candidate.IsExpired(1u),
          "deadline expiry remains correct across uint32 wrap");

    candidate.hasDeadline = false;
    candidate.deadlineAtMs = 9u;
    Check(!candidate.IsValid(),
          "an absent deadline must not retain a stale deadline value");
}

} // namespace

int main()
{
    TestObjectiveIdentityIsGroupAndEncounterScoped();
    TestObjectiveActorCapacityAndEligibilityAreBounded();
    TestObjectiveSuccessEvidenceIsExplicitAndFailClosed();
    TestObjectiveAssignmentKindIsTypedAndImmutable();
    TestObjectiveDeadlineUsesWrapSafeSerialArithmetic();
    if (failures)
    {
        std::cerr << failures << " Group/Raid Encounter Objective contract test(s) failed."
                  << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "Group/Raid Encounter Objective contract tests passed." << std::endl;
    return EXIT_SUCCESS;
}
