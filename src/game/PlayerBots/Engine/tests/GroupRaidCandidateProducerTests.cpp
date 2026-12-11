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
    if(failures) return EXIT_FAILURE;
    std::cout<<"PASS: Group/Raid candidate producer tests"<<std::endl;
    return EXIT_SUCCESS;
}
