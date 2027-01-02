#include "EncounterSpatialPositionRelationFrameStore.h"
#include "EncounterSpatialIntentConstraintCompiler.h"
#include "GroupRaidSpatialIntentProviderCatalog.h"
#include "EncounterSpatialIntentFrameStore.h"
#include "HardActionConstraintSetMerge.h"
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

PartyBotEngine::PartySnapshot MakeSpatialSnapshot(GroupRaidObservation const& g)
{
    PartyBotEngine::PartySnapshot s;
    s.groupId=g.group.coreGroupId; s.mapId=1u; s.instanceId=5u;
    s.epoch=44u; s.capturedAtMs=1200u; s.groupIdentity=g.group;
    s.hasGroupRaidObservation=true; s.groupRaidObservation=g;
    return s;
}
EncounterSpatialIntentFrame MakeIntent(
    GroupRaidObservation const& g, EncounterObservationFrame const& e,
    EncounterSpatialGeometryFrame const& geo,
    EncounterSpatialPositionRelationFrame const& rel,
    EncounterSpatialIntentKind kind, std::uint32_t id=41u,
    std::uint32_t gen=2u, std::uint32_t intentId=1u,
    std::uint64_t actor=100u)
{
    EncounterSpatialIntentFrame f;
    f.group=g.group; f.membership=g.membership; f.encounter=e.encounter;
    f.groupRaidEpoch=g.epoch; f.encounterEpoch=e.epoch;
    f.geometryFrameSampledAtMs=geo.sampledAtMs;
    f.positionRelationFrameSampledAtMs=rel.sampledAtMs;
    f.sampledAtMs=1200u; f.coverage=EncounterSpatialIntentCoverage::Complete;
    auto const* m=FindSpatialRosterMember(g,actor);
    if(!m) return f;
    EncounterSpatialIntent row;
    row.encounter=e.encounter; row.intentId=intentId; row.generation=1u;
    row.actorGuid=actor; row.actorBinding=m->mapObservation.bindingGeneration;
    row.sourcePartition=m->partition; row.geometryId=id; row.geometryGeneration=gen;
    row.kind=kind; row.observedAtMs=1200u; row.validFromMs=900u; row.validUntilMs=2000u;
    f.intents.push_back(row);
    return f;
}
PartyBotEngine::ActionCandidate SpatialMove(float x,float y)
{
    PartyBotEngine::ActionCandidate c;
    c.actionName="spatial_move"; c.channel=PartyBotEngine::ActionChannel::Movement;
    c.hasDestination=true; c.destinationX=x; c.destinationY=y; return c;
}
PartyBotEngine::ThreatImpactEstimate SpatialNoThreat(
    PartyBotEngine::PartySnapshot const& s)
{
    PartyBotEngine::ThreatImpactEstimate e;
    e.completeness=PartyBotEngine::ThreatImpactCompleteness::NoThreat;
    e.snapshotEpoch=s.epoch; return e;
}
void TestSpatialIntentCompilerAvoidAndStayWithin()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame rel;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,rel)==
          EncounterSpatialPositionRelationBuildResult::BuiltComplete,"compiler relation evidence Complete");
    auto s=MakeSpatialSnapshot(g); auto noThreat=SpatialNoThreat(s);
    for(auto kind:{EncounterSpatialIntentKind::AvoidCircle,
                   EncounterSpatialIntentKind::StayWithinCircle})
    {
        auto intents=MakeIntent(g,e,geo,rel,kind);
        PartyBotEngine::HardActionConstraintSet set;
        Check(BuildMapLocalSpatialHardActionConstraints(s,e,geo,rel,intents,1200u,set)==
              EncounterSpatialConstraintBuildResult::BuiltComplete,"explicit circular intent compiles");
        auto expected=kind==EncounterSpatialIntentKind::AvoidCircle
            ? PartyBotEngine::HardActionConstraintKind::StayOutsideRadius2D
            : PartyBotEngine::HardActionConstraintKind::StayWithinRadius2D;
        Check(set.constraints.size()==1u && set.constraints[0].kind==expected &&
              set.constraints[0].anchorX==10.0f && set.constraints[0].anchorY==20.0f &&
              set.constraints[0].radiusYards==5.0f && set.constraints[0].lifetimeMs==800u,
              "intent preserves circle and expiry-bounded lease");
        auto inside=PartyBotEngine::EvaluateHardActionConstraints(
            set,s.epoch,e.encounter.encounterId,100u,SpatialMove(10.0f,20.0f),noThreat,1200u);
        auto boundary=PartyBotEngine::EvaluateHardActionConstraints(
            set,s.epoch,e.encounter.encounterId,100u,SpatialMove(15.0f,20.0f),noThreat,1200u);
        auto outside=PartyBotEngine::EvaluateHardActionConstraints(
            set,s.epoch,e.encounter.encounterId,100u,SpatialMove(16.0f,20.0f),noThreat,1200u);
        if(kind==EncounterSpatialIntentKind::AvoidCircle)
            Check(inside==PartyBotEngine::HardActionConstraintResult::MovementInsideForbiddenRadius &&
                  boundary==PartyBotEngine::HardActionConstraintResult::MovementInsideForbiddenRadius &&
                  outside==PartyBotEngine::HardActionConstraintResult::Allowed,
                  "Avoid denies interior and boundary but allows exterior");
        else
            Check(inside==PartyBotEngine::HardActionConstraintResult::Allowed &&
                  boundary==PartyBotEngine::HardActionConstraintResult::Allowed &&
                  outside==PartyBotEngine::HardActionConstraintResult::MovementOutsideAllowedRadius,
                  "StayWithin allows boundary/interior and denies exterior");
    }
}
void TestSpatialIntentConflictsAndMultipleRegions()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame rel;
    BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,rel);
    auto s=MakeSpatialSnapshot(g);
    auto avoid=MakeIntent(g,e,geo,rel,EncounterSpatialIntentKind::AvoidCircle);
    auto opposite=avoid.intents[0]; opposite.intentId=2u;
    opposite.kind=EncounterSpatialIntentKind::StayWithinCircle;
    avoid.intents.push_back(opposite);
    Check(ValidateEncounterSpatialIntentFrame(avoid,g,e,geo,rel,1200u)==
          EncounterSpatialIntentValidationResult::ConflictingIntent,
          "opposite intents for one actor/geometry are rejected");
    PartyBotEngine::HardActionConstraintSet rejected;
    Check(BuildMapLocalSpatialHardActionConstraints(s,e,geo,rel,avoid,1200u,rejected)==
          EncounterSpatialConstraintBuildResult::InvalidEvidence &&
          rejected.coverage==PartyBotEngine::HardActionConstraintCoverage::NotConfigured,
          "conflicting intent cannot publish constraints");

    auto manyGeo=geo; auto second=manyGeo.geometries[0];
    second.geometryId=42u; second.generation=1u; second.origin.x=30.0f;
    manyGeo.geometries.push_back(second);
    EncounterSpatialPositionRelationFrame manyRel;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,manyGeo,1200u,manyRel)==
          EncounterSpatialPositionRelationBuildResult::BuiltComplete,
          "multiple geometry rows build");
    auto many=MakeIntent(g,e,manyGeo,manyRel,EncounterSpatialIntentKind::AvoidCircle);
    auto row=many.intents[0]; row.intentId=2u; row.geometryId=42u; row.geometryGeneration=1u;
    many.intents.push_back(row);
    PartyBotEngine::HardActionConstraintSet set;
    Check(BuildMapLocalSpatialHardActionConstraints(s,e,manyGeo,manyRel,many,1200u,set)==
          EncounterSpatialConstraintBuildResult::BuiltComplete &&
          set.constraints.size()==2u && set.IsValidForSnapshot(s.epoch),
          "same actor may hold distinct circular Avoid constraints");
}
void TestSpatialIntentPartialMapScopeAndUnsupportedShape()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); auto geo=MakeGeometryFrame(g,e);
    EncounterSpatialPositionRelationFrame rel;
    BuildEncounterSpatialPositionRelationFrame(g,e,geo,1200u,rel);
    auto s=MakeSpatialSnapshot(g);
    auto notConfigured=MakeIntent(g,e,geo,rel,EncounterSpatialIntentKind::AvoidCircle);
    notConfigured.intents.clear(); notConfigured.coverage=EncounterSpatialIntentCoverage::NotConfigured;
    PartyBotEngine::HardActionConstraintSet set;
    Check(BuildMapLocalSpatialHardActionConstraints(s,e,geo,rel,notConfigured,1200u,set)==
          EncounterSpatialConstraintBuildResult::BuiltNotConfigured &&
          set.coverage==PartyBotEngine::HardActionConstraintCoverage::NotConfigured,
          "unregistered intent source preserves NotConfigured");
    auto avoid=MakeIntent(g,e,geo,rel,EncounterSpatialIntentKind::AvoidCircle);
    auto otherMap=MakeSpatialSnapshot(g); otherMap.mapId=2u;
    Check(BuildMapLocalSpatialHardActionConstraints(otherMap,e,geo,rel,avoid,1200u,set)==
          EncounterSpatialConstraintBuildResult::InvalidSnapshot,
          "a Map cannot consume another partition's coordinates");

    auto cone=geo; cone.geometries[0].kind=EncounterSpatialGeometryKind::Cone;
    cone.geometries[0].origin.orientation=0.0f;
    cone.geometries[0].radiusYards=20.0f; cone.geometries[0].halfAngleRadians=0.5f;
    EncounterSpatialPositionRelationFrame coneRel;
    Check(BuildEncounterSpatialPositionRelationFrame(g,e,cone,1200u,coneRel)==
          EncounterSpatialPositionRelationBuildResult::BuiltComplete,"Cone geometry facts remain classifiable");
    auto coneIntent=MakeIntent(g,e,cone,coneRel,EncounterSpatialIntentKind::AvoidCircle);
    Check(BuildMapLocalSpatialHardActionConstraints(s,e,cone,coneRel,coneIntent,1200u,set)==
          EncounterSpatialConstraintBuildResult::BuiltPartial &&
          set.coverage==PartyBotEngine::HardActionConstraintCoverage::Partial &&
          set.constraints.empty() && set.incompleteActorGuids.size()==1u,
          "unsupported shape is not guessed into Circle semantics");

    auto pg=MakeGroup(); AddMember(pg,101u,20.0f,5u,false);
    auto pe=MakeEncounter(pg); auto pgeo=MakeGeometryFrame(pg,pe);
    EncounterSpatialPositionRelationFrame prel;
    Check(BuildEncounterSpatialPositionRelationFrame(pg,pe,pgeo,1200u,prel)==
          EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "one missing actor position produces actor-scoped Partial");
    auto ps=MakeSpatialSnapshot(pg);
    auto known=MakeIntent(pg,pe,pgeo,prel,EncounterSpatialIntentKind::StayWithinCircle);
    known.coverage=EncounterSpatialIntentCoverage::Partial;
    known.incompleteActorGuids.push_back(101u);
    Check(BuildMapLocalSpatialHardActionConstraints(ps,pe,pgeo,prel,known,1200u,set)==
          EncounterSpatialConstraintBuildResult::BuiltPartial &&
          set.incompleteActorGuids.size()==1u && set.incompleteActorGuids[0]==101u &&
          set.incompleteActionChannels ==
              (1u << static_cast<std::uint8_t>(
                  PartyBotEngine::ActionChannel::Movement)) &&
          set.constraints.size()==1u,
          "unaffected actor keeps its local constraint while another actor is Partial");
    auto unresolved=MakeIntent(pg,pe,pgeo,prel,EncounterSpatialIntentKind::AvoidCircle,
                               41u,2u,2u,101u);
    unresolved.coverage=EncounterSpatialIntentCoverage::Partial;
    unresolved.incompleteActorGuids.push_back(101u);
    Check(ValidateEncounterSpatialIntentFrame(unresolved,pg,pe,pgeo,prel,1200u)==
          EncounterSpatialIntentValidationResult::AcceptedPartial,
          "known actor-scoped Partial position remains explicitly Partial");
    Check(BuildMapLocalSpatialHardActionConstraints(ps,pe,pgeo,prel,unresolved,1200u,set)==
          EncounterSpatialConstraintBuildResult::BuiltPartial && set.constraints.empty() &&
          set.incompleteActorGuids.size()==1u && set.incompleteActorGuids[0]==101u,
          "intent for unresolved actor emits no rule and remains fail-closed");
}


EncounterSpatialIntentProviderResult EmitNoSpatialIntent(
    GroupRaidObservation const&, EncounterObservationFrame const&,
    EncounterSpatialGeometryFrame const&,
    EncounterSpatialPositionRelationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialIntent>&,
    std::vector<std::uint64_t>&)
{
    return EncounterSpatialIntentProviderResult::NoIntent;
}

EncounterSpatialIntentProviderResult EmitSpatialIntent(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations, std::uint32_t,
    std::vector<EncounterSpatialIntent>& rows,
    std::vector<std::uint64_t>&)
{
    EncounterSpatialIntentFrame const frame = MakeIntent(
        group, encounter, geometry, relations, EncounterSpatialIntentKind::AvoidCircle);
    rows = frame.intents;
    return rows.empty() ? EncounterSpatialIntentProviderResult::InvalidObservation
                        : EncounterSpatialIntentProviderResult::Produced;
}

EncounterSpatialIntentProviderResult EmitPartialSpatialIntent(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations, std::uint32_t,
    std::vector<EncounterSpatialIntent>& rows,
    std::vector<std::uint64_t>& incompleteActors)
{
    EncounterSpatialIntentFrame const frame = MakeIntent(
        group, encounter, geometry, relations, EncounterSpatialIntentKind::AvoidCircle);
    rows = frame.intents;
    incompleteActors.push_back(101u);
    return EncounterSpatialIntentProviderResult::IncompleteObservation;
}

EncounterSpatialIntentProviderResult EmitGlobalPartialSpatialIntent(
    GroupRaidObservation const&, EncounterObservationFrame const&,
    EncounterSpatialGeometryFrame const&,
    EncounterSpatialPositionRelationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialIntent>&,
    std::vector<std::uint64_t>&)
{
    return EncounterSpatialIntentProviderResult::IncompleteObservation;
}

EncounterSpatialIntentProviderResult EmitMalformedNoSpatialIntent(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations, std::uint32_t,
    std::vector<EncounterSpatialIntent>& rows,
    std::vector<std::uint64_t>&)
{
    EncounterSpatialIntentFrame const frame = MakeIntent(
        group, encounter, geometry, relations, EncounterSpatialIntentKind::AvoidCircle);
    rows = frame.intents;
    return EncounterSpatialIntentProviderResult::NoIntent;
}

EncounterSpatialIntentProviderResult EmitDuplicateSpatialIntent(
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations, std::uint32_t,
    std::vector<EncounterSpatialIntent>& rows,
    std::vector<std::uint64_t>&)
{
    EncounterSpatialIntentFrame const frame = MakeIntent(
        group, encounter, geometry, relations, EncounterSpatialIntentKind::AvoidCircle);
    rows = frame.intents;
    if (!rows.empty()) rows.push_back(rows.front());
    return rows.empty() ? EncounterSpatialIntentProviderResult::InvalidObservation
                        : EncounterSpatialIntentProviderResult::Produced;
}

void TestCompleteIntentCannotHidePartialSources()
{
    auto group = MakeGroup();
    AddMember(group, 101u, 20.0f, 5u, false);
    auto encounter = MakeEncounter(group);
    auto geometry = MakeGeometryFrame(group, encounter);
    EncounterSpatialPositionRelationFrame relations;
    Check(BuildEncounterSpatialPositionRelationFrame(
              group, encounter, geometry, 1200u, relations) ==
              EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "partial position frame exists for complete-coverage rejection test");

    EncounterSpatialIntentFrame forged;
    forged.group=group.group; forged.membership=group.membership;
    forged.encounter=encounter.encounter; forged.groupRaidEpoch=group.epoch;
    forged.encounterEpoch=encounter.epoch;
    forged.geometryFrameSampledAtMs=geometry.sampledAtMs;
    forged.positionRelationFrameSampledAtMs=relations.sampledAtMs;
    forged.sampledAtMs=1200u;
    forged.coverage=EncounterSpatialIntentCoverage::Complete;
    Check(ValidateEncounterSpatialIntentFrame(
              forged, group, encounter, geometry, relations, 1200u) ==
              EncounterSpatialIntentValidationResult::InvalidCoverage,
          "Complete-empty intents cannot promote Partial position evidence");

    auto notConfiguredGeometry = MakeGeometryFrame(
        group, encounter, EncounterSpatialGeometryFrameCoverage::NotConfigured);
    EncounterSpatialPositionRelationFrame notConfiguredRelations;
    Check(BuildEncounterSpatialPositionRelationFrame(
              group, encounter, notConfiguredGeometry, 1200u,
              notConfiguredRelations) ==
              EncounterSpatialPositionRelationBuildResult::BuiltNotConfigured,
          "NotConfigured geometry has a matching NotConfigured relation frame");
    forged.geometryFrameSampledAtMs=notConfiguredGeometry.sampledAtMs;
    forged.positionRelationFrameSampledAtMs=notConfiguredRelations.sampledAtMs;
    Check(ValidateEncounterSpatialIntentFrame(
              forged, group, encounter, notConfiguredGeometry,
              notConfiguredRelations, 1200u) ==
              EncounterSpatialIntentValidationResult::InvalidCoverage,
          "Complete-empty intents cannot promote NotConfigured geometry");
}

void TestSpatialIntentProviderCatalogCoverageAndValidation()
{
    auto group = MakeGroup();
    auto encounter = MakeEncounter(group);
    auto geometry = MakeGeometryFrame(group, encounter);
    EncounterSpatialPositionRelationFrame relations;
    Check(BuildEncounterSpatialPositionRelationFrame(
              group, encounter, geometry, 1200u, relations) ==
              EncounterSpatialPositionRelationBuildResult::BuiltComplete,
          "complete relation input is prepared for intent catalog");

    EncounterSpatialIntentFrame frame;
    GroupRaidSpatialIntentProviderCatalog unconfigured;
    Check(unconfigured.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::NotConfigured &&
          frame.coverage == EncounterSpatialIntentCoverage::NotConfigured &&
          frame.intents.empty(),
          "unregistered intent catalog remains NotConfigured");

    GroupRaidSpatialIntentProviderCatalog empty;
    Check(empty.RegisterProvider(1u, EmitNoSpatialIntent),
          "empty-result intent Provider registers");
    Check(!empty.RegisterProvider(1u, EmitNoSpatialIntent),
          "duplicate intent Provider id is rejected");
    Check(empty.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::NoIntent &&
          frame.coverage == EncounterSpatialIntentCoverage::Complete &&
          frame.intents.empty(),
          "configured no-intent result is authoritative Complete-empty");

    GroupRaidSpatialIntentProviderCatalog produced;
    Check(produced.RegisterProvider(1u, EmitSpatialIntent),
          "positive intent Provider registers");
    Check(produced.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::Produced &&
          frame.coverage == EncounterSpatialIntentCoverage::Complete &&
          frame.intents.size() == 1u &&
          ValidateEncounterSpatialIntentFrame(
              frame, group, encounter, geometry, relations, 1200u) ==
              EncounterSpatialIntentValidationResult::AcceptedComplete,
          "positive Provider output becomes a validated Complete frame");

    GroupRaidSpatialIntentProviderCatalog malformed;
    malformed.RegisterProvider(1u, EmitMalformedNoSpatialIntent);
    Check(malformed.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::InvalidObservation,
          "NoIntent Provider cannot smuggle positive rows");

    GroupRaidSpatialIntentProviderCatalog duplicate;
    duplicate.RegisterProvider(1u, EmitDuplicateSpatialIntent);
    Check(duplicate.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::InvalidObservation,
          "duplicate intent rows fail catalog validation");
}

void TestSpatialIntentProviderPartialCoverageIsPreserved()
{
    auto group = MakeGroup();
    AddMember(group, 101u, 20.0f, 5u, false);
    auto encounter = MakeEncounter(group);
    auto geometry = MakeGeometryFrame(group, encounter);
    EncounterSpatialPositionRelationFrame relations;
    Check(BuildEncounterSpatialPositionRelationFrame(
              group, encounter, geometry, 1200u, relations) ==
              EncounterSpatialPositionRelationBuildResult::BuiltPartial,
          "partial relation input is available to intent Provider");

    GroupRaidSpatialIntentProviderCatalog noIntent;
    noIntent.RegisterProvider(1u, EmitNoSpatialIntent);
    EncounterSpatialIntentFrame frame;
    Check(noIntent.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::IncompleteObservation &&
          frame.coverage == EncounterSpatialIntentCoverage::Partial &&
          frame.intents.empty() &&
          frame.incompleteActorGuids.size() == 1u &&
          frame.incompleteActorGuids[0] == 101u,
          "partial position source cannot become authoritative Complete-empty");

    GroupRaidSpatialIntentProviderCatalog partial;
    partial.RegisterProvider(1u, EmitPartialSpatialIntent);
    auto completeRelations = MakeGroup();
    AddMember(completeRelations, 101u, 20.0f);
    auto completeEncounter = MakeEncounter(completeRelations);
    auto completeGeometry = MakeGeometryFrame(completeRelations, completeEncounter);
    EncounterSpatialPositionRelationFrame completeRelationFrame;
    BuildEncounterSpatialPositionRelationFrame(
        completeRelations, completeEncounter, completeGeometry,
        1200u, completeRelationFrame);
    Check(partial.BuildFrame(
              completeRelations, completeEncounter, completeGeometry,
              completeRelationFrame, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::IncompleteObservation &&
          frame.coverage == EncounterSpatialIntentCoverage::Partial &&
          frame.intents.size() == 1u &&
          frame.incompleteActorGuids.size() == 1u &&
          frame.incompleteActorGuids[0] == 101u,
          "known actor-scoped Partial Provider output retains independent positive intents");

    GroupRaidSpatialIntentProviderCatalog globalPartial;
    globalPartial.RegisterProvider(1u, EmitGlobalPartialSpatialIntent);
    Check(globalPartial.BuildFrame(
              completeRelations, completeEncounter, completeGeometry,
              completeRelationFrame, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::IncompleteObservation &&
          frame.coverage == EncounterSpatialIntentCoverage::Partial &&
          frame.incompleteActorGuids.empty(),
          "unscoped Provider uncertainty remains globally Partial");
}

void TestSpatialIntentFrameStoreExactSourceFencesAndRetirement()
{
    auto group = MakeGroup();
    auto encounter = MakeEncounter(group);
    auto geometry = MakeGeometryFrame(group, encounter);
    EncounterSpatialPositionRelationFrame relations;
    BuildEncounterSpatialPositionRelationFrame(
        group, encounter, geometry, 1200u, relations);

    GroupRaidSpatialIntentProviderCatalog catalog;
    catalog.RegisterProvider(1u, EmitSpatialIntent);
    EncounterSpatialIntentFrame frame;
    Check(catalog.BuildFrame(
              group, encounter, geometry, relations, 1200u, frame) ==
              EncounterSpatialIntentCatalogResult::Produced,
          "Store test obtains a positive intent frame");

    EncounterSpatialIntentFrameStore& store =
        EncounterSpatialIntentFrameStore::Instance();
    store.ClearForTests();
    Check(store.Publish(frame, group, encounter, geometry, relations, 1200u),
          "Store publishes a validated positive frame");

    EncounterSpatialIntentFrame copy;
    Check(store.CopyCurrent(
              group.group, group.membership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs,
              relations.sampledAtMs, 1200u, 1000u, copy) &&
          copy.intents.size() == 1u,
          "Store returns the exact current intent frame");

    Check(!store.CopyCurrent(
              group.group, group.membership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs + 1u,
              relations.sampledAtMs, 1200u, 1000u, copy),
          "Store rejects a different geometry-frame timestamp");
    Check(!store.CopyCurrent(
              group.group, group.membership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs,
              relations.sampledAtMs + 1u, 1200u, 1000u, copy),
          "Store rejects a different position-relation-frame timestamp");
    MembershipGeneration replacedMembership = group.membership;
    ++replacedMembership.value;
    Check(!store.CopyCurrent(
              group.group, replacedMembership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs,
              relations.sampledAtMs, 1200u, 1000u, copy),
          "Store rejects stale Group membership generation");
    Check(!store.CopyCurrent(
              group.group, group.membership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs,
              relations.sampledAtMs, 7000u, 1000u, copy),
          "Store rejects an expired intent frame");
    store.RetireGroup(group.group);
    Check(!store.CopyCurrent(
              group.group, group.membership, encounter.encounter,
              group.epoch, encounter.epoch, geometry.sampledAtMs,
              relations.sampledAtMs, 1200u, 1000u, copy),
          "Store retires the exact Group frame");
    store.ClearForTests();
}


void TestSpatialConstraintsUseLocalShardEncounterToken()
{
    auto group=MakeGroup();
    auto encounter=MakeEncounter(group);
    auto geometry=MakeGeometryFrame(group,encounter);
    EncounterSpatialPositionRelationFrame relations;
    Check(BuildEncounterSpatialPositionRelationFrame(
              group,encounter,geometry,1200u,relations)==
              EncounterSpatialPositionRelationBuildResult::BuiltComplete,
          "local encounter-token test has complete position relations");
    auto intents=MakeIntent(
        group,encounter,geometry,relations,EncounterSpatialIntentKind::AvoidCircle);
    auto snapshot=MakeSpatialSnapshot(group);
    PartyBotEngine::HardActionConstraintSet constraints;
    std::uint64_t const localShardEncounterId=9001u;
    Check(BuildMapLocalSpatialHardActionConstraints(
              snapshot,encounter,geometry,relations,intents,1200u,
              constraints,localShardEncounterId)==
              EncounterSpatialConstraintBuildResult::BuiltComplete &&
          constraints.constraints.size()==1u &&
          constraints.constraints[0].encounterId==localShardEncounterId &&
          intents.encounter.encounterId==encounter.encounter.encounterId &&
          intents.encounter.encounterId!=localShardEncounterId,
          "Group-wide frame identity stays exact while emitted rule uses local Coordinator encounter token");
}


void TestSpatialEncounterLifecycleDistinguishesInactiveFromUnknown()
{
    Check(IsAuthoritativelyInactiveSpatialEncounter(
              EncounterLifecycleState::Inactive),
          "a current Inactive Group-wide lifecycle is authoritative absence");
    Check(IsAuthoritativelyInactiveSpatialEncounter(
              EncounterLifecycleState::Ended),
          "a current Ended Group-wide lifecycle is authoritative absence");
    Check(!IsAuthoritativelyInactiveSpatialEncounter(
              EncounterLifecycleState::Active),
          "an Active Group-wide lifecycle still requires the spatial source chain");
    Check(!IsAuthoritativelyInactiveSpatialEncounter(
              EncounterLifecycleState::Unknown),
          "Unknown is not treated as absence and must fail closed");
}

void TestHardActionConstraintSetMergeCoverageAndConflicts()
{
    using namespace PartyBotEngine;

    HardActionConstraintSet notConfiguredA;
    HardActionConstraintSet notConfiguredB;
    HardActionConstraintSet merged;
    Check(MergeHardActionConstraintSets(
              notConfiguredA, notConfiguredB, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::NotConfigured &&
          merged.snapshotEpoch == 0u,
          "two NotConfigured sources remain neutral");

    HardActionConstraint within;
    within.actorGuid = 101u;
    within.encounterId = 501u;
    within.observedAtMs = 1200u;
    within.lifetimeMs = 2000u;
    within.kind = HardActionConstraintKind::StayWithinRadius2D;
    within.anchorX = 10.0f;
    within.anchorY = 20.0f;
    within.radiusYards = 5.0f;
    HardActionConstraintSet complete;
    complete.snapshotEpoch = 15u;
    complete.coverage = HardActionConstraintCoverage::Complete;
    complete.constraints.push_back(within);

    Check(MergeHardActionConstraintSets(
              notConfiguredA, complete, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Complete &&
          merged.snapshotEpoch == 15u && merged.constraints.size() == 1u,
          "NotConfigured is neutral when paired with Complete");

    HardActionConstraintSet actorPartial;
    actorPartial.snapshotEpoch = 15u;
    actorPartial.coverage = HardActionConstraintCoverage::Partial;
    actorPartial.incompleteActorGuids.push_back(102u);
    actorPartial.incompleteActionChannels =
        1u << static_cast<std::uint8_t>(ActionChannel::Movement);
    Check(MergeHardActionConstraintSets(
              complete, actorPartial, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.incompleteActorGuids.size() == 1u &&
          merged.incompleteActorGuids[0] == 102u &&
          merged.incompleteActionChannels ==
              (1u << static_cast<std::uint8_t>(ActionChannel::Movement)) &&
          merged.constraints.size() == 1u,
          "actor-scoped Partial survives composition with positive Complete evidence");

    HardActionConstraintSet globalPartial;
    globalPartial.snapshotEpoch = 15u;
    globalPartial.coverage = HardActionConstraintCoverage::Partial;
    Check(MergeHardActionConstraintSets(
              actorPartial, globalPartial, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.incompleteActorGuids.empty() &&
          merged.incompleteActionChannels == 0u,
          "any unscoped Partial source makes the merged result globally Partial");

    HardActionConstraint laterActor = within;
    laterActor.actorGuid = 103u;
    HardActionConstraintSet secondComplete;
    secondComplete.snapshotEpoch = 15u;
    secondComplete.coverage = HardActionConstraintCoverage::Complete;
    secondComplete.constraints.push_back(laterActor);
    Check(MergeHardActionConstraintSets(
              secondComplete, complete, 15u, merged) &&
          merged.constraints.size() == 2u &&
          merged.constraints[0].actorGuid == 101u &&
          merged.constraints[1].actorGuid == 103u,
          "merged constraints have deterministic actor ordering independent of source order");

    HardActionConstraintSet movementPartial;
    movementPartial.snapshotEpoch = 15u;
    movementPartial.coverage = HardActionConstraintCoverage::Partial;
    movementPartial.incompleteActionChannels =
        1u << static_cast<std::uint8_t>(ActionChannel::Movement);
    Check(MergeHardActionConstraintSets(
              complete, movementPartial, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.incompleteActionChannels ==
              (1u << static_cast<std::uint8_t>(ActionChannel::Movement)),
          "spatial Partial composes with Complete content evidence without widening to unrelated channels");

    HardActionConstraintSet stale = complete;
    stale.snapshotEpoch = 14u;
    Check(!MergeHardActionConstraintSets(
              stale, notConfiguredA, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.snapshotEpoch == 15u && merged.constraints.empty() &&
          merged.IsValidForSnapshot(15u),
          "stale source epochs fail closed to a publishable global Partial set");

    HardActionConstraintSet duplicate = complete;
    Check(!MergeHardActionConstraintSets(
              complete, duplicate, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.constraints.empty(),
          "duplicate constraints across sources reject composition");

    HardActionConstraint disjoint = within;
    disjoint.anchorX = 30.0f;
    HardActionConstraintSet disjointSet;
    disjointSet.snapshotEpoch = 15u;
    disjointSet.coverage = HardActionConstraintCoverage::Complete;
    disjointSet.constraints.push_back(disjoint);
    Check(!MergeHardActionConstraintSets(
              complete, disjointSet, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.constraints.empty(),
          "disjoint StayWithin regions for one actor reject contradictory composition");

    HardActionConstraint outside = within;
    outside.kind = HardActionConstraintKind::StayOutsideRadius2D;
    HardActionConstraintSet outsideSet;
    outsideSet.snapshotEpoch = 15u;
    outsideSet.coverage = HardActionConstraintCoverage::Complete;
    outsideSet.constraints.push_back(outside);
    Check(!MergeHardActionConstraintSets(
              complete, outsideSet, 15u, merged) &&
          merged.coverage == HardActionConstraintCoverage::Partial &&
          merged.constraints.empty(),
          "StayWithin wholly inside the same StayOutside region is rejected");
}

}
int main()
{
    TestInsideOutsideBoundaryRelations(); TestCoverageNotPromoted();
    TestMissingPositionIsPartial(); TestMissingBindingIsPartialWithoutInventingBinding();
    TestCrossDomainSkewIsPartial(); TestExactFrameStoreFences();

    // The intent compiler consumes these same detached Group/Encounter/Map
    // relations; keep its regressions in this executable, not the geometry DTO runner.
    TestSpatialIntentCompilerAvoidAndStayWithin();
    TestSpatialIntentConflictsAndMultipleRegions();
    TestSpatialIntentPartialMapScopeAndUnsupportedShape();
    TestCompleteIntentCannotHidePartialSources();
    TestSpatialIntentProviderCatalogCoverageAndValidation();
    TestSpatialIntentProviderPartialCoverageIsPreserved();
    TestSpatialIntentFrameStoreExactSourceFencesAndRetirement();
    TestSpatialConstraintsUseLocalShardEncounterToken();
    TestSpatialEncounterLifecycleDistinguishesInactiveFromUnknown();
    TestHardActionConstraintSetMergeCoverageAndConflicts();
    if(failures){std::cerr<<"Spatial position relation/intent failures: "<<failures<<std::endl;return EXIT_FAILURE;}
    std::cout<<"PASS: Encounter spatial position relation/intent frame tests"<<std::endl;
    return EXIT_SUCCESS;
}
