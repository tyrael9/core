#include "GroupRaidSpatialGeometryProviderCatalog.h"
#include "EncounterSpatialGeometryFrameStore.h"
#include <cstdlib>
#include <iostream>

using namespace PartyBotEngine::GroupRaid;
namespace {
int failures = 0;
void Check(bool ok, char const* why)
{ if (!ok) { std::cerr << "FAIL: " << why << std::endl; ++failures; } }

GroupRaidObservation MakeGroup()
{
    GroupRaidObservation g;
    g.group.coreGroupId=77u; g.group.generation=9u;
    g.membership.value=1u; g.epoch.value=7u; g.sampledAtMs=1000u;
    g.completeness=ObservationCompleteness::Complete;
    g.rosterType=GroupRosterType::Raid;
    GroupRaidObservationMember m;
    m.rosterMember.guid=100u;
    m.rosterMember.participantKind=GroupParticipantKind::Bot;
    m.rosterMember.participantProvenance=GroupParticipantProvenance::PlayerBotRegistry;
    m.completeness=ObservationCompleteness::Complete; m.hasMapObservation=true;
    m.partition.mapId=1u; m.partition.instanceId=1u; m.partition.lifetimeGeneration=1u;
    m.mapObservation.memberGuid=100u; m.mapObservation.bindingGeneration.value=1u;
    m.mapObservation.validFields=MemberFieldHealthResources;
    m.mapObservation.health=100u; m.mapObservation.maxHealth=100u; m.mapObservation.alive=true;
    g.members.push_back(m);
    GroupRaidObservationPartition p;
    p.partition=m.partition; p.epoch.value=7u; p.sampledAtMs=1000u;
    p.completeness=ObservationCompleteness::Complete; p.memberCount=1u;
    p.fresh=true; p.usable=true; g.partitions.push_back(p);
    return g;
}
EncounterObservationFrame MakeEncounter(GroupRaidObservation const& g)
{
    EncounterObservationFrame e;
    e.group=g.group; e.membership=g.membership;
    e.encounter.group=g.group; e.encounter.encounterId=4001u; e.encounter.generation=3u;
    e.epoch.value=3u; e.sampledAtMs=1000u;
    e.completeness=ObservationCompleteness::Complete;
    e.lifecycle=EncounterLifecycleState::Active;
    EncounterObservationPartition p;
    p.identity=g.partitions[0].partition; p.epoch.value=12u; p.sampledAtMs=1000u;
    p.subjectCount=1u; p.completeness=ObservationCompleteness::Complete;
    p.fresh=true; p.usable=true; e.partitions.push_back(p);
    EncounterObservationInstanceSourcePartition source;
    source.partition=p.identity;
    source.snapshot.completeness=EncounterInstanceSourceCompleteness::Unknown;
    e.instanceSourcePartitions.push_back(source);
    EncounterSubjectObservation s;
    s.guid=900u; s.entry=11382u; s.kind=EncounterSubjectKind::Creature;
    s.sourcePartition=p.identity; e.subjects.push_back(s);
    return e;
}
EncounterSpatialGeometry MakeGeometry(
    EncounterObservationFrame const& e, std::uint32_t id,
    EncounterSpatialEpochDomain domain)
{
    EncounterSpatialGeometry g;
    g.encounter=e.encounter; g.sourcePartition=e.partitions[0].identity;
    g.sourceEpochDomain=domain;
    g.sourceEpoch=e.partitions[0].epoch;
    if (domain==EncounterSpatialEpochDomain::GroupRaidMapMemberPartition)
        g.sourceEpoch.value=7u;
    g.geometryId=id; g.generation=1u; g.observedAtMs=1000u;
    g.validFromMs=900u; g.validUntilMs=3000u;
    g.kind=EncounterSpatialGeometryKind::Circle;
    g.origin.x=10.0f; g.origin.y=20.0f; g.origin.z=3.0f;
    g.radiusYards=5.0f; g.verticalToleranceYards=2.0f;
    return g;
}
EncounterSpatialGeometryProviderResult EmitEncounter(
    GroupRaidObservation const&, EncounterObservationFrame const& e, std::uint32_t,
    std::vector<EncounterSpatialGeometry>& out)
{ out.push_back(MakeGeometry(e,11u,EncounterSpatialEpochDomain::EncounterMapPartition)); return EncounterSpatialGeometryProviderResult::Produced; }
EncounterSpatialGeometryProviderResult EmitMember(
    GroupRaidObservation const&, EncounterObservationFrame const& e, std::uint32_t,
    std::vector<EncounterSpatialGeometry>& out)
{ out.push_back(MakeGeometry(e,12u,EncounterSpatialEpochDomain::GroupRaidMapMemberPartition)); return EncounterSpatialGeometryProviderResult::Produced; }
EncounterSpatialGeometryProviderResult EmitNone(
    GroupRaidObservation const&, EncounterObservationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialGeometry>&)
{ return EncounterSpatialGeometryProviderResult::NoGeometry; }
EncounterSpatialGeometryProviderResult EmitBadNone(
    GroupRaidObservation const& g, EncounterObservationFrame const& e, std::uint32_t n,
    std::vector<EncounterSpatialGeometry>& out)
{ EmitEncounter(g,e,n,out); return EncounterSpatialGeometryProviderResult::NoGeometry; }
EncounterSpatialGeometryProviderResult EmitBadEpoch(
    GroupRaidObservation const& g, EncounterObservationFrame const& e, std::uint32_t n,
    std::vector<EncounterSpatialGeometry>& out)
{ EmitEncounter(g,e,n,out); ++out[0].sourceEpoch.value; return EncounterSpatialGeometryProviderResult::Produced; }
EncounterSpatialGeometryProviderResult EmitIncomplete(
    GroupRaidObservation const&, EncounterObservationFrame const&, std::uint32_t,
    std::vector<EncounterSpatialGeometry>&)
{ return EncounterSpatialGeometryProviderResult::IncompleteObservation; }

void TestProviderFrameAndIndependentEpochDomains()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g);
    GroupRaidSpatialGeometryProviderCatalog c;
    Check(c.RegisterProvider(1u,EmitEncounter),"Encounter Provider registers");
    Check(c.RegisterProvider(2u,EmitMember),"Group member Provider registers");
    Check(!c.RegisterProvider(1u,EmitEncounter),"duplicate Provider id rejected");
    EncounterSpatialGeometryFrame f;
    Check(c.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::Produced,
          "current Provider outputs build geometry frame");
    Check(f.coverage==EncounterSpatialGeometryFrameCoverage::Complete &&
          f.geometries.size()==2u,"both source domains preserved");
    Check(ValidateEncounterSpatialGeometryFrame(f,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::AcceptedComplete,
          "frame validates against exact Group/Encounter source epochs");
}
void TestNotConfiguredIsNotCompleteEmpty()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); EncounterSpatialGeometryFrame f;
    GroupRaidSpatialGeometryProviderCatalog noProviders;
    Check(noProviders.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::NotConfigured &&
          f.coverage==EncounterSpatialGeometryFrameCoverage::NotConfigured,
          "unconfigured catalog does not claim no hazards");
    GroupRaidSpatialGeometryProviderCatalog configured;
    configured.RegisterProvider(1u,EmitNone);
    Check(configured.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::NoGeometry &&
          f.coverage==EncounterSpatialGeometryFrameCoverage::Complete && f.geometries.empty(),
          "configured empty result is authoritative Complete-empty");
}
void TestProviderOutputFailsClosed()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); EncounterSpatialGeometryFrame f;
    GroupRaidSpatialGeometryProviderCatalog partial;
    partial.RegisterProvider(1u,EmitEncounter); partial.RegisterProvider(2u,EmitIncomplete);
    Check(partial.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::IncompleteObservation &&
          f.coverage==EncounterSpatialGeometryFrameCoverage::Partial && f.geometries.empty(),
          "incomplete Provider discards the combined batch");
    GroupRaidSpatialGeometryProviderCatalog malformed;
    malformed.RegisterProvider(1u,EmitBadNone);
    Check(malformed.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::InvalidObservation,
          "NoGeometry with output is malformed");
    GroupRaidSpatialGeometryProviderCatalog wrongEpoch;
    wrongEpoch.RegisterProvider(1u,EmitBadEpoch);
    Check(wrongEpoch.BuildFrame(g,e,1200u,f)==EncounterSpatialGeometryCatalogResult::InvalidObservation,
          "source epoch must equal its owning Store's exact epoch");
}
void TestFrameRejectsForeignStaleAndDuplicateGeometry()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g);
    EncounterSpatialGeometryFrame f;
    f.group=g.group; f.membership=g.membership; f.encounter=e.encounter;
    f.groupRaidEpoch=g.epoch; f.encounterEpoch=e.epoch; f.sampledAtMs=1200u;
    f.coverage=EncounterSpatialGeometryFrameCoverage::Complete;
    f.geometries.push_back(MakeGeometry(e,11u,EncounterSpatialEpochDomain::EncounterMapPartition));
    Check(ValidateEncounterSpatialGeometryFrame(f,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::AcceptedComplete,"baseline frame accepted");
    auto bad=f; ++bad.geometries[0].sourceEpoch.value;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::SourceEpochMismatch,"stale epoch rejected");
    bad=f; ++bad.geometries[0].encounter.generation;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::GeometryWrongEncounter,"foreign encounter rejected");
    bad=f; ++bad.geometries[0].sourcePartition.lifetimeGeneration;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::MissingSourcePartition,"replaced map lifetime rejected");
    bad=f; bad.geometries.push_back(bad.geometries[0]);
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::DuplicateGeometry,"duplicate geometry id rejected");
    bad=f; bad.geometries[0].observedAtMs=100u;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u,5000u,500u)==
          EncounterSpatialGeometryFrameValidationResult::StaleGeometry,"stale geometry rejected");
    bad=f; bad.sampledAtMs=1300u;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::FutureFrame,"future frame rejected");
    bad=f; bad.geometries[0].observedAtMs=1250u;
    Check(ValidateEncounterSpatialGeometryFrame(bad,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::GeometryAfterFrame,"geometry newer than frame rejected");
}
void TestPartialCoverageAndStoreRetirement()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g); EncounterSpatialGeometryFrame f;
    f.group=g.group; f.membership=g.membership; f.encounter=e.encounter;
    f.groupRaidEpoch=g.epoch; f.encounterEpoch=e.epoch; f.sampledAtMs=1200u;
    f.coverage=EncounterSpatialGeometryFrameCoverage::Partial;
    Check(ValidateEncounterSpatialGeometryFrame(f,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::AcceptedPartial,
          "Partial remains distinct from Complete-empty");
    auto& store=EncounterSpatialGeometryFrameStore::Instance(); store.ClearForTests();
    Check(store.Publish(f,g,e,1200u)==EncounterSpatialGeometryFrameValidationResult::AcceptedPartial,
          "store accepts current Partial frame for diagnostics");
    EncounterSpatialGeometryFrame copy;
    Check(store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,e.epoch,1200u,1000u,copy) &&
          copy.coverage==EncounterSpatialGeometryFrameCoverage::Partial,
          "copy does not upgrade Partial coverage");
    EncounterIdentity replacedEncounter=e.encounter;
    ++replacedEncounter.generation;
    Check(!store.CopyCurrent(g.group,g.membership,replacedEncounter,g.epoch,e.epoch,1200u,1000u,copy),
          "a prior Encounter generation cannot be read as current geometry");
    ObservationEpoch oldGroupEpoch=g.epoch; ++oldGroupEpoch.value;
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,oldGroupEpoch,e.epoch,1200u,1000u,copy),
          "a prior Group/Raid observation frame cannot be read");
    ObservationEpoch oldEncounterEpoch=e.epoch; ++oldEncounterEpoch.value;
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,oldEncounterEpoch,1200u,1000u,copy),
          "a prior Encounter observation frame cannot be read");
    store.RetireGroup(g.group);
    Check(!store.CopyCurrent(g.group,g.membership,e.encounter,g.epoch,e.epoch,1200u,1000u,copy),
          "retired Group cannot keep old geometry frame");
    store.ClearForTests();
}
void TestPartialSourceCannotPublishCompleteGeometry()
{
    auto g=MakeGroup(); auto e=MakeEncounter(g);
    g.partitions[0].completeness=ObservationCompleteness::Partial;
    EncounterSpatialGeometryFrame f;
    f.group=g.group; f.membership=g.membership; f.encounter=e.encounter;
    f.groupRaidEpoch=g.epoch; f.encounterEpoch=e.epoch; f.sampledAtMs=1200u;
    f.coverage=EncounterSpatialGeometryFrameCoverage::Complete;
    f.geometries.push_back(MakeGeometry(e,11u,EncounterSpatialEpochDomain::EncounterMapPartition));
    Check(ValidateEncounterSpatialGeometryFrame(f,g,e,1200u)==
          EncounterSpatialGeometryFrameValidationResult::InvalidSourcePartition,
          "Partial source cannot support Complete geometry frame");
}
}
int main()
{
    TestProviderFrameAndIndependentEpochDomains();
    TestNotConfiguredIsNotCompleteEmpty();
    TestProviderOutputFailsClosed();
    TestFrameRejectsForeignStaleAndDuplicateGeometry();
    TestPartialCoverageAndStoreRetirement();
    TestPartialSourceCannotPublishCompleteGeometry();
    if (failures) { std::cerr << "Encounter spatial frame failures: " << failures << std::endl; return EXIT_FAILURE; }
    std::cout << "PASS: Encounter spatial geometry frame and Provider catalog tests" << std::endl;
    return EXIT_SUCCESS;
}
