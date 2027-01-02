#include "GroupRaidEncounterObjectiveProviderCatalog.h"

#include <cstdlib>
#include <iostream>

using namespace PartyBotEngine::GroupRaid;

namespace {
int failures = 0;
void Check(bool value, char const* message)
{
    if (!value) { std::cerr << "FAIL: " << message << std::endl; ++failures; }
}

GroupRaidObservation MakeGroupObservation()
{
    GroupRaidObservation group;
    group.group.coreGroupId = 77u;
    group.group.generation = 9u;
    group.membership.value = 1u;
    group.epoch.value = 7u;
    group.sampledAtMs = 1000u;
    group.completeness = ObservationCompleteness::Complete;
    group.rosterType = GroupRosterType::Raid;
    GroupRaidObservationMember member;
    member.rosterMember.guid = 100u;
    member.rosterMember.participantKind = GroupParticipantKind::Bot;
    member.rosterMember.participantProvenance = GroupParticipantProvenance::PlayerBotRegistry;
    member.completeness = ObservationCompleteness::Complete;
    member.hasMapObservation = true;
    member.partition.mapId = 1u;
    member.partition.instanceId = 1u;
    member.partition.lifetimeGeneration = 1u;
    member.mapObservation.memberGuid = 100u;
    member.mapObservation.bindingGeneration.value = 1u;
    member.mapObservation.validFields = MemberFieldHealthResources;
    member.mapObservation.health = 100u;
    member.mapObservation.maxHealth = 100u;
    member.mapObservation.alive = true;
    group.members.push_back(member);
    GroupRaidObservationPartition partition;
    partition.partition = member.partition;
    partition.epoch.value = group.epoch.value;
    partition.sampledAtMs = group.sampledAtMs;
    partition.completeness = ObservationCompleteness::Complete;
    partition.memberCount = 1u;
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
    encounter.encounter.generation = 3u;
    encounter.epoch.value = 3u;
    encounter.sampledAtMs = 1000u;
    encounter.completeness = ObservationCompleteness::Complete;
    encounter.lifecycle = EncounterLifecycleState::Active;
    EncounterObservationPartition partition;
    partition.identity = group.partitions[0].partition;
    partition.epoch.value = 3u;
    partition.sampledAtMs = 1000u;
    partition.subjectCount = 1u;
    partition.completeness = ObservationCompleteness::Complete;
    partition.fresh = true;
    partition.usable = true;
    encounter.partitions.push_back(partition);
    EncounterSubjectObservation subject;
    subject.guid = 900u;
    subject.entry = 11382u;
    subject.kind = EncounterSubjectKind::Creature;
    subject.sourcePartition = partition.identity;
    encounter.subjects.push_back(subject);
    return encounter;
}

EncounterObjectiveProviderResult EmitOneObjective(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    std::uint32_t, std::vector<EncounterObjectiveCandidate>& output)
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
    objective.successEvidence.kind = EncounterObjectiveEvidenceKind::ObservedSpellAction;
    objective.successEvidence.spellId = 7001u;
    output.push_back(objective);
    return EncounterObjectiveProviderResult::Produced;
}

EncounterObjectiveProviderResult EmitStaleObjective(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    std::uint32_t nowMs, std::vector<EncounterObjectiveCandidate>& output)
{
    EncounterObjectiveProviderResult const result =
        EmitOneObjective(group, encounter, nowMs, output);
    if (!output.empty())
        output.front().sourceObservationEpoch.value++;
    return result;
}

EncounterObjectiveProviderResult EmitDuplicateLogicalObjective(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    std::uint32_t nowMs, std::vector<EncounterObjectiveCandidate>& output)
{
    EncounterObjectiveProviderResult const result =
        EmitOneObjective(group, encounter, nowMs, output);
    if (!output.empty())
        ++output.front().identity.generation;
    return result;
}

EncounterObjectiveProviderResult EmitNoCandidates(
    GroupRaidObservation const&, EncounterObservationFrame const&,
    std::uint32_t, std::vector<EncounterObjectiveCandidate>&)
{
    return EncounterObjectiveProviderResult::NoCandidates;
}

EncounterObjectiveProviderResult EmitNoCandidatesWithOutput(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    std::uint32_t nowMs, std::vector<EncounterObjectiveCandidate>& output)
{
    EmitOneObjective(group, encounter, nowMs, output);
    return EncounterObjectiveProviderResult::NoCandidates;
}

EncounterObjectiveProviderResult EmitProducedWithoutOutput(
    GroupRaidObservation const&, EncounterObservationFrame const&,
    std::uint32_t, std::vector<EncounterObjectiveCandidate>&)
{
    return EncounterObjectiveProviderResult::Produced;
}
}

void TestProviderCatalogBuildsExactGroupEncounterDefinitions()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidEncounterObjectiveProviderCatalog catalog;
    Check(catalog.RegisterProvider(1u, EmitOneObjective), "provider registration succeeds");
    Check(!catalog.RegisterProvider(1u, EmitOneObjective), "duplicate provider registration is rejected");
    std::vector<EncounterObjectiveCandidate> objectives;
    Check(catalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::Produced && objectives.size() == 1u,
          "registered provider emits one detached objective for the current encounter");
    Check(objectives[0].identity.encounter == encounter.encounter &&
              objectives[0].sourceObservationEpoch == group.epoch &&
              objectives[0].subjectGuid == 900u,
          "provider output is fenced to the current Group epoch, Encounter and observed subject");
}

void TestProviderCatalogRejectsStaleAndUnobservedProviderOutput()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidEncounterObjectiveProviderCatalog staleCatalog;
    Check(staleCatalog.RegisterProvider(1u, EmitStaleObjective), "stale test provider registers");
    std::vector<EncounterObjectiveCandidate> objectives;
    Check(staleCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation && objectives.empty(),
          "stale provider Group epoch is rejected atomically");

    GroupRaidEncounterObjectiveProviderCatalog unobservedCatalog;
    Check(unobservedCatalog.RegisterProvider(1u, EmitOneObjective), "subject test provider registers");
    encounter.subjects[0].guid = 901u;
    Check(unobservedCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation && objectives.empty(),
          "objective subject must be positively present in a fresh Encounter frame or Group roster");

    group.completeness = ObservationCompleteness::Partial;
    Check(unobservedCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::IncompleteObservation && objectives.empty(),
          "Partial Group frames never enter objective providers");
}

void TestProviderCatalogNoProviderMeansNoObjectiveStrategy()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidEncounterObjectiveProviderCatalog catalog;
    std::vector<EncounterObjectiveCandidate> objectives;
    Check(catalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::NoCandidates && objectives.empty(),
          "empty provider catalog does not invent a Boss objective or activate a strategy");
}

void TestProviderCatalogRejectsDuplicateLogicalObjectivesAcrossProviders()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidEncounterObjectiveProviderCatalog catalog;
    Check(catalog.RegisterProvider(1u, EmitOneObjective),
          "first objective provider registers");
    Check(catalog.RegisterProvider(2u, EmitDuplicateLogicalObjective),
          "second objective provider registers");

    std::vector<EncounterObjectiveCandidate> objectives;
    Check(catalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation &&
              objectives.empty(),
          "two providers cannot publish the same logical objective under different generations");
}

void TestProviderCatalogDoesNotPublishPartialOutputWhenLaterProviderFails()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    GroupRaidEncounterObjectiveProviderCatalog catalog;
    Check(catalog.RegisterProvider(1u, EmitOneObjective),
          "valid provider registers before failing provider");
    Check(catalog.RegisterProvider(2u, EmitStaleObjective),
          "stale provider registers after valid provider");

    std::vector<EncounterObjectiveCandidate> objectives(1u);
    Check(catalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation &&
              objectives.empty(),
          "later invalid provider output rejects the complete batch atomically");
}

void TestProviderCatalogHandlesNoCandidateAndMalformedProviderResults()
{
    GroupRaidObservation group = MakeGroupObservation();
    EncounterObservationFrame encounter = MakeEncounterObservation(group);
    std::vector<EncounterObjectiveCandidate> objectives;

    GroupRaidEncounterObjectiveProviderCatalog validCatalog;
    Check(validCatalog.RegisterProvider(1u, EmitOneObjective),
          "candidate provider registers");
    Check(validCatalog.RegisterProvider(2u, EmitNoCandidates),
          "empty provider registers beside candidate provider");
    Check(validCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::Produced &&
              objectives.size() == 1u,
          "NoCandidates with an empty payload does not discard another provider's valid objective");

    GroupRaidEncounterObjectiveProviderCatalog contradictoryCatalog;
    Check(contradictoryCatalog.RegisterProvider(1u, EmitOneObjective),
          "candidate provider registers before contradictory provider");
    Check(contradictoryCatalog.RegisterProvider(2u, EmitNoCandidatesWithOutput),
          "contradictory provider registers");
    Check(contradictoryCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation &&
              objectives.empty(),
          "NoCandidates cannot carry objective output and partial results stay private");

    GroupRaidEncounterObjectiveProviderCatalog emptyProducedCatalog;
    Check(emptyProducedCatalog.RegisterProvider(1u, EmitProducedWithoutOutput),
          "empty Produced provider registers");
    Check(emptyProducedCatalog.BuildCandidates(group, encounter, 1200u, objectives) ==
              EncounterObjectiveProviderResult::InvalidObservation &&
              objectives.empty(),
          "Produced requires a non-empty objective payload");
}

int main()
{
    TestProviderCatalogBuildsExactGroupEncounterDefinitions();
    TestProviderCatalogRejectsStaleAndUnobservedProviderOutput();
    TestProviderCatalogNoProviderMeansNoObjectiveStrategy();
    TestProviderCatalogRejectsDuplicateLogicalObjectivesAcrossProviders();
    TestProviderCatalogDoesNotPublishPartialOutputWhenLaterProviderFails();
    TestProviderCatalogHandlesNoCandidateAndMalformedProviderResults();
    if (failures) return EXIT_FAILURE;
    std::cout << "PASS: Group/Raid encounter objective provider catalog tests" << std::endl;
    return EXIT_SUCCESS;
}
