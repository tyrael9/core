#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidCandidateProducer.h"
#include <cstdlib>
#include <iostream>
#include <map>
using namespace PartyBotEngine::GroupRaid;
using PartyBotEngine::Guid;
namespace {
int failures = 0;
void Check(bool ok, char const* name)
{
    if (!ok) { std::cerr << "FAIL: " << name << std::endl; ++failures; }
}
GroupRaidObservation MakeObservation(std::uint64_t epoch, bool enabled = true)
{
    GroupRaidObservation o;
    o.group.coreGroupId=771; o.group.generation=19;
    o.membership.value=1; o.epoch.value=epoch; o.sampledAtMs=1000u;
    o.completeness=ObservationCompleteness::Complete;
    o.rosterType=GroupRosterType::Raid;
    for(std::uint32_t map=1;map<=4;++map)
    {
        GroupRaidObservationPartition p;
        p.partition.mapId=map; p.partition.instanceId=7;
        p.partition.lifetimeGeneration=3; p.epoch.value=epoch;
        p.sampledAtMs=1000u; p.completeness=ObservationCompleteness::Complete;
        p.memberCount=10; p.fresh=true; p.usable=true;
        o.partitions.push_back(p);
    }
    for(std::uint32_t i=0;i<40;++i)
    {
        bool const bot=((i/4u)%2u)==1u;
        GroupRaidObservationMember m;
        m.rosterMember.guid=1000u+i; m.rosterMember.name="raid-member";
        m.rosterMember.subgroup=static_cast<std::uint8_t>(i/5u);
        m.rosterMember.participantKind=bot?GroupParticipantKind::Bot:GroupParticipantKind::Human;
        m.rosterMember.participantProvenance=bot
            ?GroupParticipantProvenance::PlayerBotRegistry
            :GroupParticipantProvenance::CharacterCache;
        m.completeness=ObservationCompleteness::Complete; m.hasMapObservation=true;
        m.partition.mapId=(i%4u)+1u; m.partition.instanceId=7u;
        m.partition.lifetimeGeneration=3u;
        m.mapObservation.memberGuid=m.rosterMember.guid;
        m.mapObservation.bindingGeneration.value=1u;
        m.mapObservation.classId=1u;
        m.mapObservation.validFields=KnownMemberObservationFieldMask();
        // The full known-field mask includes an authoritative empty Aura list.
        m.mapObservation.auraCompleteness=ObservationCompleteness::Complete;
        m.mapObservation.health=m.mapObservation.maxHealth=100u;
        m.mapObservation.power=m.mapObservation.maxPower=100u;
        m.mapObservation.x=static_cast<float>(i); m.mapObservation.y=1.0f;
        m.mapObservation.z=2.0f; m.mapObservation.orientation=0.0f;
        m.mapObservation.alive=true; m.mapObservation.inCombat=enabled&&bot;
        m.mapObservation.victimGuid=enabled&&bot
            ?static_cast<Guid>(0xF000000000000000ULL)+
                static_cast<Guid>(((i/4u)-1u)/2u%4u):0u;
        o.members.push_back(m);
    }
    return o;
}
void TestScaleBatch()
{
    GroupRaidObservation o=MakeObservation(1);
    GroupRaidCandidateBatch batch;
    Check(BuildGroupRaidCandidateBatch(o,1100u,5000u,batch)==CandidateProductionResult::Produced,
          "40-member Group produces candidates");
    Check(batch.IsFor(o),"batch is fenced to source epoch");
    Check(batch.observedBotMembers==20u&&batch.eligibleBotMembers==20u,
          "all 20 Bots considered and eligible");
    Check(batch.candidates.size()==20u,"20 candidates collected");
    Check(batch.sourcePartitionCount==4u,"all four Maps contribute");
    Check(batch.uniqueSlotCount==4u,"four shared target slots derived");
    Check(batch.crossPartitionContentionSlots==4u,"every target is contested across Maps");
    GroupRaidAssignmentAuthority authority(o.group);
    Check(authority.PublishObservation(o)==AuthorityResult::Accepted,
          "authority accepts 40-member observation");
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate(batch.candidates,1100u,accepted)==AuthorityResult::Accepted,
          "one global candidate batch arbitrated");
    Check(accepted.size()==4u&&authority.ActiveCount()==4u,
          "one owner wins each global slot");
    std::map<AssignmentSlot,Guid> winners;
    for(AssignmentCandidate const& c:batch.candidates)
    {
        auto it=winners.find(c.slot);
        if(it==winners.end()||c.ownerGuid<it->second) winners[c.slot]=c.ownerGuid;
    }
    bool exact=accepted.size()==winners.size();
    for(AuthorizedAssignment const& a:accepted)
    {
        auto it=winners.find(a.slot);
        exact=exact&&it!=winners.end()&&a.lifecycle.ownerGuid==it->second;
    }
    Check(exact,"deterministic global owner tie-break");
}

void TestGroupWideHealCoverageSubtractsAllSupportedCredit()
{
    GroupRaidObservation first = MakeObservation(1);
    GroupRaidObservationMember& target = first.members[0];
    target.mapObservation.health = 200u;
    target.mapObservation.maxHealth = 1000u;
    target.mapObservation.periodicHealRemainingAmount = 50u;
    target.mapObservation.allSchoolAbsorbRemainingAmount = 50u;

    // A local human cast is independent incoming credit. The remote Map-3 cast
    // must not be counted against a Map-1 recipient (nor can it heal that unit).
    first.members[2].mapObservation.inFlightHealTargetGuid = 1000u;
    first.members[2].mapObservation.inFlightHealSpellId = 9001u;
    first.members[2].mapObservation.inFlightHealAmount = 500u;
    first.members[8].mapObservation.inFlightHealTargetGuid = 1000u;
    first.members[8].mapObservation.inFlightHealSpellId = 9002u;
    first.members[8].mapObservation.inFlightHealAmount = 100u;

    auto addHealer = [](GroupRaidObservationMember& member,
                        std::uint32_t spellId, std::uint32_t baseHealing)
    {
        member.mapObservation.isHealerBot = true;
        member.mapObservation.classId = 5u;
        MapMemberDirectHealSpellProfile profile;
        profile.spellId = spellId;
        profile.baseHealing = baseHealing;
        profile.manaCost = 20u;
        profile.castTimeMs = 1500u;
        profile.supportedSingleTargetDirect = true;
        member.mapObservation.directHealSpellProfiles.push_back(profile);
    };
    addHealer(first.members[4], 14000u, 400u); // Existing active assignment owner.
    addHealer(first.members[6], 14003u, 900u); // Map 3: cannot heal Map 1.
    addHealer(first.members[12], 14001u, 300u);
    addHealer(first.members[20], 14002u, 300u);
    addHealer(first.members[28], 14004u, 900u); // Paladin profile, no adapter yet.
    first.members[28].mapObservation.classId = 2u;

    // The first healer's Engine-owned current cast is covered by its assignment,
    // not credited again as an independent in-flight spell observation.
    first.members[4].mapObservation.inFlightHealTargetGuid = 1000u;
    first.members[4].mapObservation.inFlightHealSpellId = 14000u;
    first.members[4].mapObservation.inFlightHealAmount = 200u;
    first.members[4].mapObservation.inFlightHealActionId = 777u;
    first.members[4].mapObservation.inFlightHealEngineAction = true;
    // The Engine-owned cast already paid its Mana; its active reservation must
    // still count as incoming coverage until the Core Spell terminal arrives.
    first.members[4].mapObservation.power = 0u;

    GroupRaidAssignmentAuthority authority(first.group);
    Check(authority.PublishObservation(first) == AuthorityResult::Accepted,
          "Heal coverage accepts the complete 40-member Group observation");

    AssignmentCandidate active;
    active.slot.responsibility = AssignmentResponsibility::Healer;
    active.slot.subjectGuid = 1000u;
    active.slot.discriminator = 4u;
    active.ownerGuid = 1004u;
    active.ownerBinding.value = 1u;
    active.priority = 100u;
    active.hasExpiry = true;
    active.expiresAtMs = 6000u;
    active.healSpellId = 14000u;
    active.healCoverageAmount = 200u;
    active.healManaCost = 20u;
    active.healCastTimeMs = 1500u;
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate({active}, 1100u, accepted) ==
              AuthorityResult::Accepted && accepted.size() == 1u,
          "an active Group-wide Heal assignment is retained as coverage");

    AssignmentEvent start;
    start.kind = AssignmentEventKind::Start;
    start.group = accepted[0].lifecycle.group;
    start.membership = accepted[0].lifecycle.membership;
    start.id = accepted[0].lifecycle.id;
    start.generation = accepted[0].lifecycle.generation;
    start.actorGuid = 1004u;
    start.actorBinding.value = 1u;
    Check(authority.ApplyEvent(start) == AuthorityResult::Accepted,
          "the existing healer starts its exact assigned responsibility");
    AssignmentEvent bind;
    bind.kind = AssignmentEventKind::BindAction;
    bind.group = start.group;
    bind.membership = start.membership;
    bind.id = start.id;
    bind.generation = start.generation;
    bind.actorGuid = start.actorGuid;
    bind.actorBinding = start.actorBinding;
    bind.actionId = 777u;
    bind.actionTargetGuid = 1000u;
    bind.actionSpellId = 14000u;
    Check(authority.ApplyEvent(bind) == AuthorityResult::Accepted,
          "the active Heal reservation is bound to its real in-flight action");

    GroupRaidObservation current = first;
    current.epoch.value = 2u;
    current.sampledAtMs = 1100u;
    for (GroupRaidObservationPartition& partition : current.partitions)
    {
        partition.epoch.value = 2u;
        partition.sampledAtMs = 1100u;
    }
    Check(authority.PublishObservation(current) == AuthorityResult::Accepted,
          "next full four-Map observation advances the Group epoch");

    std::vector<AuthorizedAssignment> activeHealAssignments;
    Check(authority.CopyActiveHealAssignments(1200u, activeHealAssignments) &&
              activeHealAssignments.size() == 1u,
          "current active Heal coverage is copied as bounded values");

    GroupRaidCandidateBatch batch;
    Check(BuildGroupRaidCandidateBatch(
              current, 1200u, 5000u, batch) == CandidateProductionResult::Produced,
          "all Map partitions still contribute the ordinary Group batch");
    Check(AppendGroupRaidHealCandidates(
              current, activeHealAssignments, 1200u, 5000u, batch) ==
              CandidateProductionResult::Produced,
          "Heal coverage is appended to that same Group-wide batch");

    std::vector<AssignmentCandidate> healCandidates;
    for (AssignmentCandidate const& candidate : batch.candidates)
        if (candidate.slot.responsibility == AssignmentResponsibility::Healer)
            healCandidates.push_back(candidate);
    Check(healCandidates.size() == 2u && batch.healCandidateCount == 2u,
          "only the two uncovered same-Map healer Bots receive new work");
    Check(std::none_of(healCandidates.begin(), healCandidates.end(),
              [](AssignmentCandidate const& candidate)
              { return candidate.ownerGuid == 1006u; }),
          "a healer on another Map cannot receive a remote target assignment");
    Check(std::none_of(healCandidates.begin(), healCandidates.end(),
              [](AssignmentCandidate const& candidate)
              { return candidate.ownerGuid == 1028u; }),
          "a non-Priest profile without an audited execution adapter gets no assignment");
    Check(batch.uniqueHealTargetCount == 1u,
          "both healer assignments may address the same raid recipient");

    std::map<Guid, std::uint32_t> amountByOwner;
    for (AssignmentCandidate const& candidate : healCandidates)
    {
        Check(candidate.slot.subjectGuid == 1000u,
              "both coverage slots refer to the same target");
        amountByOwner[candidate.ownerGuid] = candidate.healCoverageAmount;
    }
    Check(amountByOwner[1012u] == 300u && amountByOwner[1020u] == 100u,
          "coverage subtracts HoT, absorb, local human cast and existing global Heal assignment");
    Check(amountByOwner[1012u] + amountByOwner[1020u] == 400u,
          "the remote Map-3 in-flight heal is not credited to the Map-1 target");
    Check(healCandidates[0].slot.discriminator !=
              healCandidates[1].slot.discriminator,
          "each healer owns a distinct stable roster-index coverage slot");

    Check(authority.Arbitrate(batch.candidates, 1200u, accepted) ==
              AuthorityResult::Accepted,
          "one complete batch arbitrates AddOwnership and Heal together");
    std::size_t acceptedHeals = 0;
    for (AuthorizedAssignment const& assignment : accepted)
        if (assignment.slot.responsibility == AssignmentResponsibility::Healer)
            ++acceptedHeals;
    Check(acceptedHeals == 2u,
          "the Group authority accepts two distinct Heal owners for one target");
}
void SetObjectiveCapabilities(GroupRaidObservationMember& m, std::uint32_t role, std::uint8_t cls,
                              std::vector<std::uint32_t> const& spells, ObservationCompleteness spellState)
{
    m.mapObservation.classId = cls;
    m.mapObservation.validFields |= MemberFieldClassIdentity | MemberFieldEncounterCapabilities;
    m.mapObservation.encounterCapabilities.roleMask = role;
    m.mapObservation.encounterCapabilities.roleCompleteness = ObservationCompleteness::Complete;
    m.mapObservation.encounterCapabilities.knownSpellIds = spells;
    m.mapObservation.encounterCapabilities.spellCompleteness = spellState;
}
EncounterObjectiveCandidate MakeObjective(GroupRaidObservation const& o)
{
    EncounterObjectiveCandidate x;
    x.identity.encounter.group = o.group; x.identity.encounter.encounterId = 55u;
    x.identity.encounter.generation = 2u; x.identity.objectiveId = 0x4d570010u; x.identity.generation = 1u;
    x.sourceObservationEpoch = o.epoch; x.assignmentKind = EncounterObjectiveAssignmentKind::WorldInteraction;
    x.subjectGuid = 0xF000000000000055ULL;
    x.subjectPartition = o.partitions.front().partition;
    x.requiredActorCount = 2u; x.maximumActorCount = 3u;
    x.eligibleRoleMask = GroupRaidRoleTank; x.eligibleClassMask = 1u; x.requiredSpellIds = {7001u,7002u};
    x.priority = 900u; x.successEvidence.kind = EncounterObjectiveEvidenceKind::ObservedSpellAction;
    x.successEvidence.spellId = 7001u; return x;
}
void TestObjectiveProducerMatchesSharedCapabilitiesAndFillsSeats()
{
    GroupRaidObservation o = MakeObservation(11u);
    SetObjectiveCapabilities(o.members[4],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Complete);
    SetObjectiveCapabilities(o.members[20],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Partial);
    SetObjectiveCapabilities(o.members[28],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Complete);
    SetObjectiveCapabilities(o.members[12],GroupRaidRoleTank,1u,{7001u},ObservationCompleteness::Partial);
    SetObjectiveCapabilities(o.members[36],GroupRaidRoleHealer,1u,{7001u,7002u},ObservationCompleteness::Complete);
    GroupRaidCandidateBatch batch;
    Check(BuildGroupRaidCandidateBatch(o,1200u,5000u,batch)==CandidateProductionResult::Produced,"base Group batch is built");
    EncounterObjectiveCandidate objective=MakeObjective(o); Check(objective.IsValid(),"objective fixture valid");
    Check(AppendGroupRaidObjectiveCandidates(o,{objective},{},1200u,5000u,batch)==CandidateProductionResult::Produced,"objective seats produced");
    std::vector<AssignmentCandidate> rows;
    for (AssignmentCandidate const& c : batch.candidates) if(c.hasObjective) rows.push_back(c);
    Check(rows.size()==3u && batch.objectiveCandidateCount==3u,"three eligible Bots fill maximum seats");
    Check(rows.size()<3u || (rows[0].ownerGuid==1004u && rows[1].ownerGuid==1020u && rows[2].ownerGuid==1028u),"owner order deterministic");
    for(std::size_t i=0;i<rows.size();++i)
    {
        Check(rows[i].slot.responsibility==AssignmentResponsibility::WorldInteraction && rows[i].slot.subjectGuid==objective.subjectGuid &&
              rows[i].slot.hasObjective && rows[i].slot.objective==objective.identity && rows[i].slot.discriminator==i,
              "slot carries exact objective identity and seat");
        Check(rows[i].objective.identity==objective.identity && rows[i].hasObjective,"full objective DTO preserved");
    }
}
void TestObjectiveRequiredActorCountIsAllOrNoneAndEpochFenced()
{
    GroupRaidObservation o=MakeObservation(12u);
    SetObjectiveCapabilities(o.members[4],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Complete);
    EncounterObjectiveCandidate objective=MakeObjective(o); GroupRaidCandidateBatch batch;
    Check(BuildGroupRaidCandidateBatch(o,1300u,5000u,batch)==CandidateProductionResult::Produced,"base batch exists");
    std::size_t const initial=batch.candidates.size();
    Check(AppendGroupRaidObjectiveCandidates(o,{objective},{},1300u,5000u,batch)==CandidateProductionResult::NoCandidates,"underfilled objective withheld");
    Check(batch.candidates.size()==initial && batch.objectiveCandidateCount==0u,"no partial seats emitted below minimum");
    objective.sourceObservationEpoch.value++;
    Check(AppendGroupRaidObjectiveCandidates(o,{objective},{},1300u,5000u,batch)==CandidateProductionResult::InvalidObservation,"stale objective epoch rejected");
    Check(batch.candidates.size()==initial && batch.objectiveCandidateCount==0u,"invalid objective leaves batch unchanged");
}
void TestObjectiveProducerContinuesAroundCurrentActiveSeats()
{
    GroupRaidObservation o = MakeObservation(13u);
    SetObjectiveCapabilities(o.members[4],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Complete);
    SetObjectiveCapabilities(o.members[20],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Partial);
    SetObjectiveCapabilities(o.members[28],GroupRaidRoleTank,1u,{7001u,7002u},ObservationCompleteness::Complete);
    EncounterObjectiveCandidate objective = MakeObjective(o);
    AuthorizedAssignment active;
    active.lifecycle.group=o.group; active.lifecycle.membership=o.membership;
    active.lifecycle.hasEncounter=true; active.lifecycle.encounter=objective.identity.encounter;
    active.lifecycle.hasObjective=true; active.lifecycle.objective=objective.identity;
    active.lifecycle.id.value=1u; active.lifecycle.generation.value=1u;
    active.lifecycle.sourceObservationEpoch=o.epoch; active.lifecycle.ownerGuid=1004u;
    active.lifecycle.state=AssignmentState::Assigned; active.lifecycle.hasExpiry=true;
    active.lifecycle.expiresAtMs=6000u;
    active.slot.responsibility=AssignmentResponsibility::WorldInteraction;
    active.slot.subjectGuid=objective.subjectGuid; active.slot.discriminator=0u;
    active.slot.hasObjective=true; active.slot.objective=objective.identity;
    active.ownerBinding=o.members[4].mapObservation.bindingGeneration;
    active.hasObjective=true; active.objective=objective;
    GroupRaidCandidateBatch batch;
    Check(BuildGroupRaidCandidateBatch(o,1400u,5000u,batch)==CandidateProductionResult::Produced,
          "active-seat continuity test builds the base Group batch");
    Check(AppendGroupRaidObjectiveCandidates(o,{objective},{active},1400u,5000u,batch)==
              CandidateProductionResult::Produced,
          "current active seat allows remaining objective seats to be proposed");
    std::vector<AssignmentCandidate> rows;
    for (AssignmentCandidate const& c : batch.candidates) if(c.hasObjective) rows.push_back(c);
    Check(rows.size()==2u && rows[0].ownerGuid==1020u && rows[0].slot.discriminator==1u &&
              rows[1].ownerGuid==1028u && rows[1].slot.discriminator==2u,
          "active owner/seat zero is preserved and remaining seats stay deterministic");
    active.ownerBinding.value=9u;
    GroupRaidCandidateBatch staleBatch;
    Check(BuildGroupRaidCandidateBatch(o,1400u,5000u,staleBatch)==CandidateProductionResult::Produced,
          "stale active binding test rebuilds a separate base batch");
    Check(AppendGroupRaidObjectiveCandidates(o,{objective},{active},1400u,5000u,staleBatch)==
              CandidateProductionResult::InvalidObservation && staleBatch.objectiveCandidateCount==0u,
          "stale active objective owner binding fails closed");
}
void TestPartialAndEmptyBatch()
{
    GroupRaidObservation complete=MakeObservation(1);
    GroupRaidAssignmentAuthority authority(complete.group);
    GroupRaidCandidateBatch batch;
    Check(authority.PublishObservation(complete)==AuthorityResult::Accepted,
          "complete observation opens gate");
    Check(BuildGroupRaidCandidateBatch(complete,100u,5000u,batch)==
          CandidateProductionResult::Produced,"initial producer output");
    std::vector<AuthorizedAssignment> accepted;
    Check(authority.Arbitrate(batch.candidates,100u,accepted)==AuthorityResult::Accepted&&
          accepted.size()==4u,"initial batch assigns shared slots");
    GroupRaidObservation partial=MakeObservation(2);
    partial.completeness=ObservationCompleteness::Partial;
    Check(authority.PublishObservation(partial)==AuthorityResult::IncompleteObservation,
          "Partial observation closes gate");
    Check(authority.ActiveCount()==0u,"Partial cancels active assignments");
    Check(BuildGroupRaidCandidateBatch(partial,200u,5000u,batch)==
          CandidateProductionResult::IncompleteObservation,"producer refuses Partial");
    Check(authority.Arbitrate({},200u,accepted)==AuthorityResult::IncompleteObservation,
          "Partial cannot arbitrate");
    GroupRaidObservation quiet=MakeObservation(3,false);
    Check(authority.PublishObservation(quiet)==AuthorityResult::Accepted,
          "fresh Complete observation reopens gate");
    Check(BuildGroupRaidCandidateBatch(quiet,300u,5000u,batch)==
          CandidateProductionResult::NoCandidates,"quiet frame produces empty batch");
    Check(authority.Arbitrate(batch.candidates,300u,accepted)==AuthorityResult::Accepted&&
          accepted.empty(),"empty batch is sealed for epoch");
}
}
int main()
{
    TestScaleBatch(); TestPartialAndEmptyBatch();
    TestGroupWideHealCoverageSubtractsAllSupportedCredit();
    TestObjectiveProducerMatchesSharedCapabilitiesAndFillsSeats();
    TestObjectiveRequiredActorCountIsAllOrNoneAndEpochFenced();
    TestObjectiveProducerContinuesAroundCurrentActiveSeats();
    if(failures) return EXIT_FAILURE;
    std::cout<<"PASS: Group/Raid candidate producer tests"<<std::endl;
    return EXIT_SUCCESS;
}
