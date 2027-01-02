#include "EncounterSpatialPositionRelationFrameStore.h"
#include <cstdlib>
#include <iostream>
using namespace PartyBotEngine::GroupRaid;
namespace {
int failures=0;
void Check(bool ok,char const* why){if(!ok){std::cerr<<"FAIL: "<<why<<std::endl;++failures;}}
GroupRaidObservation MakeGroup(std::uint32_t sampledAt=1000u)
{
    GroupRaidObservation g;
    g.group.coreGroupId=91u; g.group.generation=4u;
    g.membership.value=2u; g.epoch.value=7u; g.sampledAtMs=sampledAt;
    g.completeness=ObservationCompleteness::Complete; g.rosterType=GroupRosterType::Raid;
    GroupRaidObservationMember m;
    m.rosterMember.guid=100u; m.rosterMember.participantKind=GroupParticipantKind::Bot;
    m.rosterMember.participantProvenance=GroupParticipantProvenance::PlayerBotRegistry;
    m.completeness=ObservationCompleteness::Complete; m.hasMapObservation=true;
    m.partition.mapId=1u; m.partition.instanceId=5u; m.partition.lifetimeGeneration=8u;
    m.mapObservation.memberGuid=100u; m.mapObservation.bindingGeneration.value=3u;
    m.mapObservation.validFields=MemberFieldHealthResources|MemberFieldPosition;
    m.mapObservation.health=100u; m.mapObservation.maxHealth=100u;
    m.mapObservation.x=11.0f; m.mapObservation.y=20.0f; m.mapObservation.z=3.0f;
    g.members.push_back(m);
    GroupRaidObservationPartition p;
    p.partition=m.partition; p.epoch.value=7u; p.sampledAtMs=sampledAt;
    p.completeness=ObservationCompleteness::Complete; p.memberCount=1u;
    p.fresh=true; p.usable=true; g.partitions.push_back(p);
    return g;
}
void AddMember(GroupRaidObservation& g,std::uint64_t guid,float x,
    std::uint64_t binding=4u,bool hasPosition=true,bool hasMapObservation=true)
{
    GroupRaidObservationMember m;
    m.rosterMember.guid=guid; m.rosterMember.participantKind=GroupParticipantKind::Bot;
    m.rosterMember.participantProvenance=GroupParticipantProvenance::PlayerBotRegistry;
    m.completeness=hasMapObservation?ObservationCompleteness::Complete:ObservationCompleteness::Partial;
    m.hasMapObservation=hasMapObservation; m.partition=g.members[0].partition;
    if(hasMapObservation){
        m.mapObservation.memberGuid=guid; m.mapObservation.bindingGeneration.value=binding;
        m.mapObservation.validFields=MemberFieldHealthResources;
        m.mapObservation.health=100u; m.mapObservation.maxHealth=100u;
        if(hasPosition){
            m.mapObservation.validFields|=MemberFieldPosition;
            m.mapObservation.x=x; m.mapObservation.y=20.0f; m.mapObservation.z=3.0f;
        }
    }
    g.members.push_back(m);
    g.partitions[0].memberCount=static_cast<std::uint32_t>(g.members.size());
}
EncounterObservationFrame MakeEncounter(GroupRaidObservation const& g,
    std::uint32_t sampledAt=1000u)
{
    EncounterObservationFrame e;
    e.group=g.group; e.membership=g.membership;
    e.encounter.group=g.group; e.encounter.encounterId=501u; e.encounter.generation=6u;
    e.epoch.value=12u; e.sampledAtMs=sampledAt;
    e.completeness=ObservationCompleteness::Complete; e.lifecycle=EncounterLifecycleState::Active;
    EncounterObservationPartition p;
    p.identity=g.partitions[0].partition; p.epoch.value=12u; p.sampledAtMs=sampledAt;
    p.subjectCount=1u; p.completeness=ObservationCompleteness::Complete;
    p.fresh=true; p.usable=true; e.partitions.push_back(p);
    EncounterObservationInstanceSourcePartition source;
    source.partition=p.identity;
    source.snapshot.completeness=EncounterInstanceSourceCompleteness::Unknown;
    e.instanceSourcePartitions.push_back(source);
    EncounterSubjectObservation s;
    s.guid=700u; s.entry=11382u; s.kind=EncounterSubjectKind::Creature;
    s.sourcePartition=p.identity; e.subjects.push_back(s);
    return e;
}
EncounterSpatialGeometryFrame MakeGeometryFrame(
    GroupRaidObservation const& g,EncounterObservationFrame const& e,
    EncounterSpatialGeometryFrameCoverage coverage=EncounterSpatialGeometryFrameCoverage::Complete,
    std::uint32_t observedAt=1000u,std::uint32_t sampledAt=1200u,
    EncounterSpatialEpochDomain domain=EncounterSpatialEpochDomain::EncounterMapPartition)
{
    EncounterSpatialGeometryFrame f;
    f.group=g.group; f.membership=g.membership; f.encounter=e.encounter;
    f.groupRaidEpoch=g.epoch; f.encounterEpoch=e.epoch;
    f.sampledAtMs=sampledAt; f.coverage=coverage;
    if(coverage==EncounterSpatialGeometryFrameCoverage::Complete){
        EncounterSpatialGeometry x;
        x.encounter=e.encounter; x.sourcePartition=g.partitions[0].partition;
        x.sourceEpochDomain=domain;
        x.sourceEpoch=domain==EncounterSpatialEpochDomain::EncounterMapPartition
            ? e.partitions[0].epoch : g.partitions[0].epoch;
        x.geometryId=41u; x.generation=2u; x.observedAtMs=observedAt;
        x.validFromMs=900u; x.validUntilMs=3000u;
        x.kind=EncounterSpatialGeometryKind::Circle;
        x.origin.x=10.0f; x.origin.y=20.0f; x.origin.z=3.0f;
        x.radiusYards=5.0f; x.verticalToleranceYards=2.0f;
        f.geometries.push_back(x);
    }
    return f;
}
void TestInsideOutsideBoundaryRelations()
{
    auto g=MakeGroup(); AddMember(g,101u,20.0f); AddMember(g,102u,15.0f);
    auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame f;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltComplete,
          "complete observations build Complete relation frame");
    Check(f.relations.size()==3u,"one relation per actor/geometry on same Map");
    Check(f.relations[0].actorGuid==100u && f.relations[0].relation==EncounterSpatialPointRelation::Inside,
          "Inside classification preserved");
    Check(f.relations[1].actorGuid==101u && f.relations[1].relation==EncounterSpatialPointRelation::Outside,
          "Outside classification preserved");
    Check(f.relations[2].actorGuid==102u && f.relations[2].relation==EncounterSpatialPointRelation::Boundary,
          "Boundary classification preserved");
    Check(ValidateEncounterSpatialPositionRelationFrame(f,g,e,geo,1200u),
          "Complete relation frame revalidates");
    EncounterSpatialPositionRelationFrame omitted=f;
    omitted.relations.erase(omitted.relations.begin());
    Check(!ValidateEncounterSpatialPositionRelationFrame(omitted,g,e,geo,1200u),
          "Complete frame cannot omit an applicable actor/geometry pair");
}
void TestCoverageNotPromoted()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); EncounterSpatialPositionRelationFrame f;
    auto none=MakeGeometryFrame(g,e,EncounterSpatialGeometryFrameCoverage::NotConfigured);
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,none,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltNotConfigured &&
          f.coverage==EncounterSpatialPositionRelationCoverage::NotConfigured,
          "NotConfigured is not Complete-empty");
    auto partial=MakeGeometryFrame(g,e,EncounterSpatialGeometryFrameCoverage::Partial);
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,partial,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltPartial &&
          f.coverage==EncounterSpatialPositionRelationCoverage::Partial && f.relations.empty(),
          "Partial geometry emits no conclusions");
    auto empty=MakeGeometryFrame(g,e); empty.geometries.clear();
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,empty,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltComplete &&
          f.coverage==EncounterSpatialPositionRelationCoverage::Complete && f.relations.empty(),
          "Complete-empty geometry is authoritative");
}
void TestMissingPositionIsPartial()
{
    auto g=MakeGroup(); AddMember(g,101u,20.0f,5u,false);
    auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame f;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "missing position makes coverage Partial");
    Check(f.incompleteActorGuids.size()==1u && f.incompleteActorGuids[0]==101u,
          "affected actor identified");
    Check(f.relations.size()==2u && f.relations[1].relation==EncounterSpatialPointRelation::InvalidPosition,
          "missing position retained as InvalidPosition evidence");
    Check(ValidateEncounterSpatialPositionRelationFrame(f,g,e,geo,1200u),
          "Partial position evidence validates");
    EncounterSpatialPositionRelationFrame invented=f;
    invented.incompleteActorGuids.clear();
    Check(!ValidateEncounterSpatialPositionRelationFrame(invented,g,e,geo,1200u),
          "Partial frame cannot suppress an affected actor");
}
void TestMissingBindingIsPartialWithoutInventingBinding()
{
    auto g=MakeGroup(); AddMember(g,101u,20.0f,0u,false,false);
    auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame f;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "actor without Map binding keeps coverage Partial");
    Check(f.incompleteActorGuids.size()==1u && f.incompleteActorGuids[0]==101u &&
          f.relations.size()==1u,"missing binding has no fabricated row");
    Check(ValidateEncounterSpatialPositionRelationFrame(f,g,e,geo,1200u),
          "Partial frame with unknown binding validates");
}
void TestCrossDomainSkewIsPartial()
{
    auto g=MakeGroup(1300u); auto e=MakeEncounter(g,1000u);
    g.partitions[0].sampledAtMs=1300u;
    auto geo=MakeGeometryFrame(g,e,EncounterSpatialGeometryFrameCoverage::Complete,
        1000u,1300u,EncounterSpatialEpochDomain::EncounterMapPartition);
    EncounterSpatialPositionRelationFrame f;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,geo,1400u,f)==
          EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "excessive cross-domain skew cannot be Complete");
    Check(f.relations.size()==1u &&
          f.relations[0].relation==EncounterSpatialPointRelation::SourceObservationSkewExceeded,
          "exact skew failure reason retained");
    Check(f.incompleteActorGuids.size()==1u && f.incompleteActorGuids[0]==100u,
          "skew issue attributed to actor");
}
void TestExactFrameStoreFences()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame f;
    BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,f);
    auto& store=EncounterSpatialPositionRelationFrameStore::Instance(); store.ClearForTests();
    Check(store.Publish(f,g,e,geo,1200u),"Store publishes validated relation frame");
    EncounterSpatialPositionRelationFrame copy;
    Check(store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,e.epoch,geo.sampledAtMs,1200u,1000u,copy),
          "Store returns exact current frame");
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,e.epoch,
                             geo.sampledAtMs+1u,1200u,1000u,copy),
          "Store rejects a relation frame tied to another geometry frame");
    ObservationEpoch oldGroup=g.epoch; ++oldGroup.value;
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,oldGroup,e.epoch,geo.sampledAtMs,1200u,1000u,copy),
          "Group/Raid epoch fences stale read");
    ObservationEpoch oldEncounter=e.epoch; ++oldEncounter.value;
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,oldEncounter,geo.sampledAtMs,1200u,1000u,copy),
          "Encounter epoch fences stale read");
    store.RetireGroup(g.group);
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,e.epoch,geo.sampledAtMs,1200u,1000u,copy),
          "retired Group has no relation frame");
    store.ClearForTests();
}
}
int main()
{
    TestInsideOutsideBoundaryRelations(); TestCoverageNotPromoted();
    TestMissingPositionIsPartial(); TestMissingBindingIsPartialWithoutInventingBinding();
    TestCrossDomainSkewIsPartial(); TestExactFrameStoreFences();
    if(failures){std::cerr<<"Spatial position relation failures: "<<failures<<std::endl;return EXIT_FAILURE;}
    std::cout<<"PASS: Encounter spatial position relation frame tests"<<std::endl;
    return EXIT_SUCCESS;
}
