#include "GroupRaidObservationRegistry.h"
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace PartyBotEngine::GroupRaid;
using PartyBotEngine::Guid;

namespace {
int failures = 0;

void Check(bool condition, char const* name)
{
    if (condition)
        return;
    std::cerr << "FAIL: " << name << std::endl;
    ++failures;
}

GroupRosterCursor MakeRoster(std::size_t count, std::uint32_t sampledAtMs = 1000)
{
    GroupRosterCursor roster;
    roster.group.coreGroupId = 77;
    roster.group.generation = 3;
    roster.membership.value = 1;
    roster.epoch.value = 1;
    roster.sampledAtMs = sampledAtMs;
    roster.completeness = ObservationCompleteness::Complete;
    roster.rosterType = GroupRosterType::Raid;
    roster.initialized = true;
    roster.hasCompleteRoster = true;
    for (std::size_t i = 0; i < count; ++i)
    {
        GroupRosterMember member;
        member.guid = static_cast<Guid>(100 + i);
        member.subgroup = static_cast<std::uint8_t>(i / 5);
        roster.members.push_back(member);
    }
    return roster;
}

MapMemberObservation MakeMember(Guid guid, std::uint64_t binding = 1)
{
    MapMemberObservation member;
    member.memberGuid = guid;
    member.bindingGeneration.value = binding;
    member.validFields = MemberFieldHealthResources |
        MemberFieldPosition | MemberFieldCombat | MemberFieldTarget;
    member.health = 800;
    member.maxHealth = 1000;
    member.x = static_cast<float>(guid % 17);
    member.y = 2.0f;
    member.z = 3.0f;
    member.orientation = 0.5f;
    member.alive = true;
    member.inCombat = true;
    return member;
}

MapMemberPartitionCursor MakePartition(
    GroupRosterCursor const& roster, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t lifetime,
    std::vector<Guid> const& guids, std::uint32_t sampledAtMs = 1000)
{
    MapMemberPartitionCursor partition;
    partition.group = roster.group;
    partition.membership = roster.membership;
    partition.partition.mapId = mapId;
    partition.partition.instanceId = instanceId;
    partition.partition.lifetimeGeneration = lifetime;
    partition.epoch.value = 1;
    partition.sampledAtMs = sampledAtMs;
    partition.completeness = ObservationCompleteness::Complete;
    partition.initialized = true;
    partition.hasCompleteObservation = true;
    for (Guid guid : guids)
        partition.members.push_back(MakeMember(guid));
    return partition;
}

void TestGroupHealValuesRemainBoundToTheirMemberAcrossMaps()
{
    GroupRosterCursor roster = MakeRoster(2);
    MapMemberPartitionCursor healerPartition =
        MakePartition(roster, 1, 11, 1, {100});
    MapMemberPartitionCursor targetPartition =
        MakePartition(roster, 2, 22, 2, {101});

    MapMemberObservation& healer = healerPartition.members.front();
    healer.validFields |= MemberFieldHealerIdentity | MemberFieldInFlightHeal |
        MemberFieldHealSpellProfiles;
    healer.classId = 5; // Vanilla Priest.
    MapMemberDirectHealSpellProfile lesserHeal;
    lesserHeal.spellId = 2050;
    lesserHeal.baseHealing = 48;
    lesserHeal.manaCost = 30;
    lesserHeal.castTimeMs = 2500;
    lesserHeal.supportedSingleTargetDirect = true;
    healer.directHealSpellProfiles.push_back(lesserHeal);
    healer.isHealerBot = true;
    healer.inFlightHealTargetGuid = 101;
    healer.inFlightHealSpellId = 2050;
    healer.inFlightHealAmount = 640;
    healer.inFlightHealRemainingCastMs = 1200;
    healer.inFlightHealActionId = 0xA55001u;
    healer.inFlightHealEngineAction = true;

    Check(healer.IsValid(),
          "healer identity and correlated in-flight Heal values are valid");

    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(healerPartition);
    partitions.push_back(targetPartition);
    GroupObservationCursor cursor;
    GroupRaidObservation observation;
    GroupRaidReductionResult const result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedComplete,
          "cross-Map Heal evidence reduces into one complete Group observation");

    GroupRaidObservationMember const* reducedHealer = nullptr;
    for (GroupRaidObservationMember const& member : observation.members)
        if (member.rosterMember.guid == 100)
            reducedHealer = &member;
    Check(reducedHealer && reducedHealer->hasMapObservation,
          "source healer observation remains attached to its roster member");
    if (reducedHealer && reducedHealer->hasMapObservation)
    {
        MapMemberObservation const& values = reducedHealer->mapObservation;
        Check(values.isHealerBot && values.classId == 5,
              "healer class/role identity survives Group reduction");
        Check(values.directHealSpellProfiles.size() == 1 &&
              values.directHealSpellProfiles.front().spellId == 2050 &&
              values.directHealSpellProfiles.front().baseHealing == 48 &&
              values.directHealSpellProfiles.front().manaCost == 30 &&
              values.directHealSpellProfiles.front().castTimeMs == 2500 &&
              values.directHealSpellProfiles.front().supportedSingleTargetDirect,
              "class-allowlisted direct-Heal profile survives Group reduction");
        Check(values.inFlightHealTargetGuid == 101 &&
              values.inFlightHealSpellId == 2050 &&
              values.inFlightHealAmount == 640 &&
              values.inFlightHealRemainingCastMs == 1200,
              "in-flight Heal target/spell/amount/timing remain value-only");
        Check(values.inFlightHealActionId == 0xA55001u &&
              values.inFlightHealEngineAction,
              "in-flight Heal keeps exact Engine action correlation");
    }

    MapMemberObservation& target = targetPartition.members.front();
    target.validFields |= MemberFieldIncomingHealCredit;
    target.periodicHealRemainingAmount = 480;
    target.allSchoolAbsorbRemainingAmount = 200;
    partitions.clear();
    partitions.push_back(healerPartition);
    partitions.push_back(targetPartition);
    GroupObservationCursor creditCursor;
    GroupRaidObservation creditObservation;
    Check(ReduceGroupRaidObservation(
              roster, partitions, 1000, 200, 100,
              creditCursor, creditObservation) ==
              GroupRaidReductionResult::AcceptedComplete,
          "incoming Heal credit reduces across the Group");
    GroupRaidObservationMember const* reducedTarget = nullptr;
    for (GroupRaidObservationMember const& member : creditObservation.members)
        if (member.rosterMember.guid == 101)
            reducedTarget = &member;
    Check(reducedTarget && reducedTarget->hasMapObservation &&
          reducedTarget->mapObservation.periodicHealRemainingAmount == 480 &&
          reducedTarget->mapObservation.allSchoolAbsorbRemainingAmount == 200,
          "guaranteed HoT and all-school absorb credit remain value-only on target");

    MapMemberObservation invalidHeal = MakeMember(100);
    invalidHeal.validFields |= MemberFieldInFlightHeal;
    invalidHeal.inFlightHealSpellId = 2050;
    invalidHeal.inFlightHealAmount = 640;
    Check(!invalidHeal.IsValid(),
          "in-flight Heal amount without a target is rejected");

    MapMemberObservation invalidIdentity = MakeMember(100);
    invalidIdentity.validFields |= MemberFieldHealerIdentity;
    invalidIdentity.isHealerBot = true;
    Check(!invalidIdentity.IsValid(),
          "healer identity without a class value is rejected");

    MapMemberObservation ordinaryUnknownClass = MakeMember(102);
    ordinaryUnknownClass.validFields |= MemberFieldHealerIdentity |
        MemberFieldHealSpellProfiles;
    ordinaryUnknownClass.classId = 0;
    ordinaryUnknownClass.isHealerBot = false;
    Check(ordinaryUnknownClass.IsValid(),
          "unknown-class non-healer Group member remains a valid Map observation");

    MapMemberObservation duplicateProfiles = MakeMember(100);
    duplicateProfiles.validFields |= MemberFieldHealerIdentity |
        MemberFieldHealSpellProfiles;
    duplicateProfiles.classId = 5;
    duplicateProfiles.isHealerBot = true;
    duplicateProfiles.directHealSpellProfiles.push_back(lesserHeal);
    duplicateProfiles.directHealSpellProfiles.push_back(lesserHeal);
    Check(!duplicateProfiles.IsValid(),
          "duplicate direct-Heal spell profiles are rejected");

    MapMemberObservation unownedProfiles = MakeMember(103);
    unownedProfiles.validFields |= MemberFieldHealerIdentity |
        MemberFieldHealSpellProfiles;
    unownedProfiles.classId = 5;
    unownedProfiles.isHealerBot = false;
    unownedProfiles.directHealSpellProfiles.push_back(lesserHeal);
    Check(!unownedProfiles.IsValid(),
          "spell capability profiles cannot be advertised by non-healer members");
}


void TestPlayerAuraListsAreBoundedAndPreserveCompleteness()
{
    GroupRosterCursor roster = MakeRoster(2);
    MapMemberPartitionCursor partition =
        MakePartition(roster, 1, 11, 1, {100, 101});

    MapMemberObservation& watched = partition.members.front();
    watched.validFields |= MemberFieldAuras;
    watched.auraCompleteness = ObservationCompleteness::Complete;
    MapMemberAuraObservation watchAura;
    watchAura.spellId = 24314; // Zul'Gurub Mandokir Watch.
    watchAura.casterGuid = 9000;
    watchAura.stackCount = 1;
    watchAura.stackCountKnown = true;
    watchAura.remainingMs = 5000;
    watchAura.remainingTimeKnown = true;
    watched.auras.push_back(watchAura);

    MapMemberAuraObservation fearAura = watchAura;
    fearAura.spellId = 19134; // Mandokir's Fear; Watch briefly permits movement.
    fearAura.casterGuid = 9001;
    fearAura.remainingMs = 250;
    watched.auras.push_back(fearAura);

    MapMemberObservation& partial = partition.members.back();
    partial.validFields |= MemberFieldAuras;
    partial.auraCompleteness = ObservationCompleteness::Partial;
    // An empty Partial list is deliberately not evidence of Aura absence.

    Check(watched.IsValid() && watched.HasCompleteAuraList(),
          "complete Player Aura list, including Watch/Fear, is valid");
    Check(partial.IsValid() && !partial.HasCompleteAuraList() &&
          partial.auras.empty(),
          "empty Partial Player Aura list never proves absence");
    Check(MakeMember(100).IsValid() &&
          !MakeMember(100).HasCompleteAuraList(),
          "unavailable Player Aura field remains Unknown");

    MapMemberObservation emptyComplete = MakeMember(100);
    emptyComplete.validFields |= MemberFieldAuras;
    emptyComplete.auraCompleteness = ObservationCompleteness::Complete;
    Check(emptyComplete.IsValid() && emptyComplete.HasCompleteAuraList() &&
          emptyComplete.auras.empty(),
          "Complete empty Player Aura list is an authoritative absence sample");

    MapMemberObservation orphanAura = MakeMember(100);
    orphanAura.auras.push_back(watchAura);
    Check(!orphanAura.IsValid(),
          "Player Aura payload without its field-validity bit is rejected");

    MapMemberObservation unknownCompleteness = MakeMember(100);
    unknownCompleteness.validFields |= MemberFieldAuras;
    Check(!unknownCompleteness.IsValid(),
          "Player Aura field cannot advertise Unknown completeness");

    MapMemberObservation invalidUnknownStack = MakeMember(100);
    invalidUnknownStack.validFields |= MemberFieldAuras;
    invalidUnknownStack.auraCompleteness = ObservationCompleteness::Complete;
    MapMemberAuraObservation invalidStack = watchAura;
    invalidStack.stackCountKnown = false;
    invalidStack.stackCount = 1;
    invalidUnknownStack.auras.push_back(invalidStack);
    Check(!invalidUnknownStack.IsValid(),
          "unknown Player Aura stack count cannot carry a guessed value");

    MapMemberObservation duplicateAuras = MakeMember(100);
    duplicateAuras.validFields |= MemberFieldAuras;
    duplicateAuras.auraCompleteness = ObservationCompleteness::Complete;
    duplicateAuras.auras.push_back(watchAura);
    duplicateAuras.auras.push_back(watchAura);
    Check(!duplicateAuras.IsValid(),
          "duplicate Player Aura spell/caster identities are rejected");

    MapMemberObservation sameSpellDifferentCasters = MakeMember(100);
    sameSpellDifferentCasters.validFields |= MemberFieldAuras;
    sameSpellDifferentCasters.auraCompleteness = ObservationCompleteness::Complete;
    sameSpellDifferentCasters.auras.push_back(watchAura);
    MapMemberAuraObservation secondCaster = watchAura;
    secondCaster.casterGuid = 9002;
    sameSpellDifferentCasters.auras.push_back(secondCaster);
    Check(sameSpellDifferentCasters.IsValid(),
          "same Player Aura spell from distinct casters remains representable");

    MapMemberObservation oversized = MakeMember(100);
    oversized.validFields |= MemberFieldAuras;
    oversized.auraCompleteness = ObservationCompleteness::Partial;
    for (std::size_t i = 0; i <= MaxMapMemberAuras; ++i)
    {
        MapMemberAuraObservation aura;
        aura.spellId = static_cast<std::uint32_t>(i + 1);
        aura.casterGuid = static_cast<Guid>(10000 + i);
        oversized.auras.push_back(aura);
    }
    Check(!oversized.IsValid(),
          "Player Aura observation is bounded by the DTO capacity");

    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(partition);
    GroupObservationCursor cursor;
    GroupRaidObservation reduced;
    Check(ReduceGroupRaidObservation(
              roster, partitions, 1000, 200, 100, cursor, reduced) ==
              GroupRaidReductionResult::AcceptedComplete,
          "Player Aura values reduce through the complete Group frame");
    GroupRaidObservationMember const* reducedWatched = nullptr;
    GroupRaidObservationMember const* reducedPartial = nullptr;
    for (GroupRaidObservationMember const& member : reduced.members)
    {
        if (member.rosterMember.guid == 100)
            reducedWatched = &member;
        else if (member.rosterMember.guid == 101)
            reducedPartial = &member;
    }
    Check(reducedWatched && reducedWatched->hasMapObservation &&
          reducedWatched->mapObservation.HasCompleteAuraList() &&
          reducedWatched->mapObservation.auras.size() == 2 &&
          reducedWatched->mapObservation.auras[0].spellId == 24314 &&
          reducedWatched->mapObservation.auras[1].spellId == 19134,
          "Watch and Fear Aura values survive Group-wide reduction");
    Check(reducedPartial && reducedPartial->hasMapObservation &&
          reducedPartial->mapObservation.auraCompleteness ==
              ObservationCompleteness::Partial &&
          !reducedPartial->mapObservation.HasCompleteAuraList() &&
          reducedPartial->mapObservation.auras.empty(),
          "Partial Aura completeness survives Group-wide reduction without absence inference");
}

bool HasMemberObservation(
    GroupRaidObservation const& observation, Guid guid)
{
    for (GroupRaidObservationMember const& member : observation.members)
        if (member.rosterMember.guid == guid)
            return member.hasMapObservation;
    return false;
}

void TestCompleteTwoMapReductionAndPublicationEpoch()
{
    GroupRosterCursor roster = MakeRoster(4);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100, 101}));
    partitions.push_back(MakePartition(roster, 2, 22, 2, {102, 103}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedComplete,
        "complete two-Map reduction accepted");
    Check(observation.completeness == ObservationCompleteness::Complete,
        "complete reduction has Complete state");
    Check(observation.members.size() == 4 && observation.partitions.size() == 2,
        "complete reduction retains roster and partition coverage");
    Check(HasMemberObservation(observation, 100) &&
        HasMemberObservation(observation, 103),
        "members from both Map partitions are present");
    Check(observation.epoch.value == 1 && cursor.epoch.value == 1,
        "first Group-wide publication starts at epoch one");

    roster.sampledAtMs = 1010;
    partitions[0].sampledAtMs = 1010;
    partitions[1].sampledAtMs = 1010;
    result = ReduceGroupRaidObservation(
        roster, partitions, 1010, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedComplete &&
        observation.epoch.value == 2 && cursor.epoch.value == 2,
        "Group-wide epoch advances monotonically");
}

void TestMissingMemberRemainsUnknownAndPartial()
{
    GroupRosterCursor roster = MakeRoster(3);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100, 101}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial,
        "missing member yields accepted Partial reduction");
    Check(HasGroupRaidObservationIssue(observation, GroupRaidIssueMissingMember),
        "missing member is diagnosed");
    Check(!HasMemberObservation(observation, 102),
        "missing roster member is not invented or marked empty");
    Check(observation.members.size() == 3,
        "missing member remains in the authoritative roster projection");
}

void TestPartialPartitionNeverContributesRetainedRows()
{
    GroupRosterCursor roster = MakeRoster(3);
    std::vector<MapMemberPartitionCursor> partitions;
    MapMemberPartitionCursor partial =
        MakePartition(roster, 1, 11, 1, {100, 101});
    partial.completeness = ObservationCompleteness::Partial;
    partial.hasCompleteObservation = false;
    partitions.push_back(partial);
    partitions.push_back(MakePartition(roster, 2, 22, 2, {102}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial,
        "Partial Map cursor makes Group view Partial");
    Check(HasGroupRaidObservationIssue(
        observation, GroupRaidIssueIncompletePartition),
        "incomplete partition issue is retained");
    Check(!HasMemberObservation(observation, 100) &&
        !HasMemberObservation(observation, 101),
        "historical rows in Partial cursor are never consumed");
    Check(HasMemberObservation(observation, 102),
        "independent complete partition remains observable");
}

void TestDuplicateMemberAcrossMapsIsAmbiguous()
{
    GroupRosterCursor roster = MakeRoster(3);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100, 101}));
    partitions.push_back(MakePartition(roster, 2, 22, 2, {101, 102}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial,
        "duplicate ownership makes Group view Partial");
    Check(HasGroupRaidObservationIssue(observation, GroupRaidIssueDuplicateMember),
        "duplicate member ownership is diagnosed");
    Check(!HasMemberObservation(observation, 101),
        "duplicate member observation is rejected, not arbitrarily selected");
    Check(HasMemberObservation(observation, 100) &&
        HasMemberObservation(observation, 102),
        "unambiguous members remain available");
}

void TestStalePartitionAndSampleSkewFailClosed()
{
    GroupRosterCursor roster = MakeRoster(4);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100, 101}, 1000));
    partitions.push_back(MakePartition(roster, 2, 22, 2, {102, 103}, 700));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 100, 50, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial,
        "stale partition still publishes a Partial Group epoch");
    Check(HasGroupRaidObservationIssue(observation, GroupRaidIssueStalePartition),
        "stale partition is diagnosed");
    Check(!HasMemberObservation(observation, 102) &&
        !HasMemberObservation(observation, 103),
        "stale partition rows are not consumed");

    partitions[1] = MakePartition(roster, 2, 22, 2, {102, 103}, 900);
    result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 50, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial,
        "excessive inter-Map sample skew publishes Partial");
    Check(HasGroupRaidObservationIssue(
        observation, GroupRaidIssueSampleSkewExceeded),
        "sample skew is explicit");
    Check(!HasMemberObservation(observation, 100) &&
        !HasMemberObservation(observation, 103),
        "incoherent cross-Map frame exposes no member rows");
}

void TestFourPartitionFortyMemberScale()
{
    GroupRosterCursor roster = MakeRoster(40);
    std::vector<MapMemberPartitionCursor> partitions;
    for (std::uint32_t p = 0; p < 4; ++p)
    {
        std::vector<Guid> guids;
        for (std::uint32_t i = 0; i < 10; ++i)
            guids.push_back(static_cast<Guid>(100 + p * 10 + i));
        partitions.push_back(MakePartition(
            roster, 200 + p, 300 + p, p + 1, guids));
    }
    GroupObservationCursor cursor;
    GroupRaidObservation observation;
    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedComplete,
        "40-member four-Map reduction accepted");
    Check(observation.members.size() == 40 && observation.partitions.size() == 4,
        "40-member reduction preserves complete cardinality");
    for (Guid guid = 100; guid < 140; ++guid)
        Check(HasMemberObservation(observation, guid),
            "every one of 40 members has exactly one observation");
}


void TestDuplicateWorldMapInstanceZero()
{
    GroupRosterCursor roster = MakeRoster(1);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 0, 0, 1, {100}));
    partitions.push_back(MakePartition(roster, 0, 0, 2, {100}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;

    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial &&
        HasGroupRaidObservationIssue(observation, GroupRaidIssueDuplicatePartition),
        "instance-zero Map lifetime collision is rejected as ambiguous");
}


void TestWorldRegistryPublishesOneCurrentGroupFrame()
{
    PartyBotEngine::GroupRaidObservationRegistry& registry =
        PartyBotEngine::GroupRaidObservationRegistry::Instance();
    registry.ClearForTests();

    GroupRosterCursor roster = MakeRoster(2, 1000);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100, 101}, 1000));

    registry.BeginFrame();
    GroupRaidReductionResult result = registry.ReduceAndPublish(
        roster, partitions, 1000, 500, 100);
    registry.EndFrame();
    Check(result == GroupRaidReductionResult::AcceptedComplete,
        "World registry accepts one complete Group observation");

    GroupRaidObservation copied;
    Check(registry.CopyCurrent(roster.group, roster.membership, 1000, 500, copied),
        "Map reader can copy current Group observation");
    Check(copied.epoch.value == 1 && copied.members.size() == 2 &&
        copied.completeness == ObservationCompleteness::Complete,
        "published Group frame is copied as one immutable value");

    roster.membership.value = 2;
    Check(!registry.CopyCurrent(roster.group, roster.membership, 1005, 500, copied),
        "old Group observation is hidden as soon as membership advances");
    roster.sampledAtMs = 1010;
    partitions[0].membership = roster.membership;
    partitions[0].sampledAtMs = 1010;
    registry.BeginFrame();
    result = registry.ReduceAndPublish(roster, partitions, 1010, 500, 100);
    registry.EndFrame();
    Check(result == GroupRaidReductionResult::AcceptedComplete,
        "new membership generation is accepted by global reducer");
    Check(registry.CopyCurrent(roster.group, roster.membership, 1010, 500, copied) &&
        copied.membership.value == 2 && copied.epoch.value == 2,
        "membership change advances one Group-wide observation epoch");

    Check(!registry.CopyCurrent(roster.group, roster.membership, 1600, 500, copied),
        "expired Group observation is not returned to a Map reader");

    registry.BeginFrame();
    registry.EndFrame();
    Check(!registry.CopyCurrent(roster.group, roster.membership, 1610, 500, copied),
        "Group absent from next World frame is retired");
    registry.ClearForTests();
}

void TestConflictingMapLifetimeAndInvalidWindow()
{
    GroupRosterCursor roster = MakeRoster(1);
    std::vector<MapMemberPartitionCursor> partitions;
    partitions.push_back(MakePartition(roster, 1, 11, 1, {100}));
    partitions.push_back(MakePartition(roster, 1, 11, 2, {100}));
    GroupObservationCursor cursor;
    GroupRaidObservation observation;
    GroupRaidReductionResult result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 200, 100, cursor, observation);
    Check(result == GroupRaidReductionResult::AcceptedPartial &&
        HasGroupRaidObservationIssue(observation, GroupRaidIssueDuplicatePartition),
        "two lifetimes for one Map/instance are rejected as ambiguous");

    result = ReduceGroupRaidObservation(
        roster, partitions, 1000, 0x80000000u, 0, cursor, observation);
    Check(result == GroupRaidReductionResult::InvalidTimeWindow,
        "serial-time window outside half range is rejected");
}
}

int main()
{
    TestCompleteTwoMapReductionAndPublicationEpoch();
    TestGroupHealValuesRemainBoundToTheirMemberAcrossMaps();
    TestPlayerAuraListsAreBoundedAndPreserveCompleteness();
    TestMissingMemberRemainsUnknownAndPartial();
    TestPartialPartitionNeverContributesRetainedRows();
    TestDuplicateMemberAcrossMapsIsAmbiguous();
    TestStalePartitionAndSampleSkewFailClosed();
    TestFourPartitionFortyMemberScale();
    TestConflictingMapLifetimeAndInvalidWindow();
    TestDuplicateWorldMapInstanceZero();
    TestWorldRegistryPublishesOneCurrentGroupFrame();

    if (failures)
    {
        std::cerr << failures << " Group/Raid observation reducer test(s) failed."
                  << std::endl;
        return EXIT_FAILURE;
    }
    std::cout << "PASS: Group/Raid observation reducer pure contract." << std::endl;
    return EXIT_SUCCESS;
}
