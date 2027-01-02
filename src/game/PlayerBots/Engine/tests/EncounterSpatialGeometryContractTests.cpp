#include "EncounterSpatialGeometryContract.h"

#include <cmath>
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

EncounterSpatialGeometry MakeGeometry()
{
    EncounterSpatialGeometry geometry;
    geometry.encounter.group.coreGroupId = 77u;
    geometry.encounter.group.generation = 9u;
    geometry.encounter.encounterId = 101u;
    geometry.encounter.generation = 3u;
    geometry.sourcePartition.mapId = 309u;
    geometry.sourcePartition.instanceId = 44u;
    geometry.sourcePartition.lifetimeGeneration = 7u;
    geometry.sourceEpoch.value = 12u;
    geometry.sourceEpochDomain = EncounterSpatialEpochDomain::EncounterMapPartition;
    geometry.geometryId = 42u;
    geometry.generation = 2u;
    geometry.observedAtMs = 900u;
    geometry.validFromMs = 1000u;
    geometry.validUntilMs = 2000u;
    geometry.origin.x = 10.0f;
    geometry.origin.y = 20.0f;
    geometry.origin.z = 3.0f;
    geometry.radiusYards = 5.0f;
    return geometry;
}

void TestIdentityWindowAndFreshness()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    Check(geometry.IsValid(), "point-radius geometry has valid identity and time window");
    Check(!geometry.IsActiveAt(999u), "geometry is inactive before its start time");
    Check(geometry.IsActiveAt(1000u) && geometry.IsActiveAt(1999u),
          "active interval includes start and excludes end");
    Check(!geometry.IsActiveAt(2000u), "active interval is half-open");
    Check(geometry.IsFreshAt(1000u, 500u), "fresh sample is accepted");
    Check(!geometry.IsFreshAt(1400u, 500u), "sample at the age limit is stale");
    Check(geometry.IsUsableAt(1100u, 500u), "active fresh geometry is usable");
    Check(!geometry.IsUsableAt(1100u, 0u), "zero maximum age is rejected");
    Check(!geometry.IsUsableAt(2100u, 500u), "expired active window is not usable");

    geometry.geometryId = 0u;
    Check(!geometry.IsValid(), "geometry identity requires a nonzero ID");
    geometry = MakeGeometry();
    geometry.encounter.generation = 0u;
    Check(!geometry.IsValid(), "geometry carries exact encounter generation");
    geometry = MakeGeometry();
    geometry.sourcePartition.lifetimeGeneration = 0u;
    Check(!geometry.IsValid(), "geometry requires a live source Map partition lifetime");
    geometry = MakeGeometry();
    geometry.sourceEpoch.value = 0u;
    Check(!geometry.IsValid(), "geometry requires its source observation epoch");
    geometry = MakeGeometry();
    geometry.validUntilMs = geometry.validFromMs;
    Check(!geometry.IsValid(), "zero-length active interval is invalid");
    geometry = MakeGeometry();
    geometry.validUntilMs = geometry.validFromMs +
        MaxEncounterSpatialValidityWindowMs + 1u;
    Check(!geometry.IsValid(), "active interval has a bounded maximum duration");
}

void TestClockWrapAndFutureSamples()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    geometry.observedAtMs = 0xfffffff0u;
    geometry.validFromMs = 0xfffffff0u;
    geometry.validUntilMs = 0x00000020u;
    Check(geometry.IsValid(), "validity window may cross uint32 clock wrap");
    Check(geometry.IsActiveAt(0xfffffff5u) && geometry.IsActiveAt(0x10u),
          "active interval is wrap-safe");
    Check(!geometry.IsActiveAt(0x20u), "wrapped interval excludes its end");
    Check(geometry.IsFreshAt(0x10u, 64u),
          "sample age is wrap-safe across uint32 clock wrap");
    Check(!geometry.IsFreshAt(0xffffffe0u, 64u),
          "a future-dated sample is not treated as fresh");
}

void TestCircleAndConeGeometry()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    geometry.kind = EncounterSpatialGeometryKind::Circle;
    Check(geometry.IsValid(), "circle accepts a positive bounded radius");
    geometry.radiusYards = 0.0f;
    Check(!geometry.IsValid(), "circle requires positive radius");

    geometry = MakeGeometry();
    geometry.kind = EncounterSpatialGeometryKind::Cone;
    geometry.origin.orientation = 1.25f;
    geometry.halfAngleRadians = 0.75f;
    Check(geometry.IsValid(), "cone requires a finite heading and positive half-angle");
    geometry.origin.orientation = MaxEncounterSpatialAngleRadians;
    Check(!geometry.IsValid(), "cone heading must be normalized below one full turn");
    geometry.origin.orientation = 0.0f;
    geometry.halfAngleRadians = 0.0f;
    Check(!geometry.IsValid(), "cone rejects a zero half-angle");
    geometry.halfAngleRadians = MaxEncounterSpatialHalfAngleRadians;
    Check(geometry.IsValid(), "cone accepts its representable pi upper boundary");
    geometry.halfAngleRadians = std::nextafter(
        MaxEncounterSpatialHalfAngleRadians,
        std::numeric_limits<float>::infinity());
    Check(!geometry.IsValid(), "cone rejects an angle beyond its upper boundary");
}

void TestLineAndAreaGeometry()
{
    EncounterSpatialGeometry line = MakeGeometry();
    line.kind = EncounterSpatialGeometryKind::Line;
    line.radiusYards = 0.0f;
    line.end.x = 20.0f;
    line.end.y = 20.0f;
    line.end.z = 3.0f;
    line.halfWidthYards = 2.0f;
    Check(line.IsValid(), "line accepts distinct endpoints and bounded half-width");
    line.end.z += 1.0f;
    Check(!line.IsValid(), "line geometry must remain on one XY plane");
    line.end.z = line.origin.z;
    line.end.x = line.origin.x;
    line.end.y = line.origin.y;
    Check(!line.IsValid(), "line rejects coincident XY endpoints");

    EncounterSpatialGeometry area = MakeGeometry();
    area.kind = EncounterSpatialGeometryKind::Area;
    area.origin = EncounterPositionObservation{};
    area.radiusYards = 0.0f;
    area.vertexCount = 4u;
    area.vertices[0] = {0.0f, 0.0f, 0.0f};
    area.vertices[1] = {10.0f, 0.0f, 0.0f};
    area.vertices[2] = {10.0f, 10.0f, 0.0f};
    area.vertices[3] = {0.0f, 10.0f, 0.0f};
    Check(area.IsValid(), "simple bounded polygon is accepted");
    area.vertices[2].z = 1.0f;
    Check(!area.IsValid(), "area vertices must be coplanar");
    area.vertices[2].z = 0.0f;

    area.vertices[2] = {0.0f, 10.0f, 0.0f};
    area.vertices[3] = {10.0f, 10.0f, 0.0f};
    Check(!area.IsValid(), "self-intersecting polygon is rejected");

    area.vertices[2] = {10.0f, 10.0f, 0.0f};
    area.vertices[3] = {0.0f, 10.0f, 0.0f};
    area.vertexCount = static_cast<std::uint8_t>(
        MaxEncounterSpatialAreaVertices + 1u);
    Check(!area.IsValid(), "polygon vertex count is bounded");

    area.vertexCount = 4u;
    area.vertices[15] = {1.0f, 1.0f, 0.0f};
    Check(!area.IsValid(), "unused polygon slots must remain empty");
}


EncounterSpatialPositionSample MakePositionSample(
    EncounterSpatialGeometry const& geometry,
    float x, float y, float z,
    std::uint32_t sampledAtMs = 1050u,
    std::uint64_t epoch = 13u)
{
    EncounterSpatialPositionSample sample;
    sample.encounter = geometry.encounter;
    sample.sourcePartition = geometry.sourcePartition;
    sample.sourceEpoch.value = epoch;
    sample.sourceEpochDomain = geometry.sourceEpochDomain;
    sample.sampledAtMs = sampledAtMs;
    sample.hasPosition = true;
    sample.position = {x, y, z};
    return sample;
}

void TestSpatialPointRelationForPointRadiusAndCircle()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    EncounterSpatialPositionSample sample =
        MakePositionSample(geometry, 10.0f, 20.0f, 3.0f);
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "point-radius classifies its center as inside");
    sample.position.x = 15.0f;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Boundary,
          "point-radius classifies its radius edge as boundary");
    sample.position.x = 15.1f;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Outside,
          "point-radius classifies beyond its radius as outside");

    geometry.kind = EncounterSpatialGeometryKind::Circle;
    sample.position.x = 10.0f;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "circle classifies its center as inside");

    geometry.verticalToleranceYards = 2.0f;
    sample.position.z = 5.0f;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Boundary,
          "circle vertical tolerance edge is boundary");
    sample.position.z = 5.1f;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Outside,
          "circle beyond its vertical tolerance is outside");
}

void TestSpatialPointRelationForConeAndLine()
{
    EncounterSpatialGeometry cone = MakeGeometry();
    cone.kind = EncounterSpatialGeometryKind::Cone;
    cone.radiusYards = 8.0f;
    cone.origin.orientation = 0.0f;
    cone.halfAngleRadians = 0.5f;
    EncounterSpatialPositionSample sample =
        MakePositionSample(cone, 14.0f, 21.0f, 3.0f);
    Check(EvaluateEncounterSpatialGeometry(cone, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "cone accepts a point within radius and angle");
    sample.position.y = 24.0f;
    Check(EvaluateEncounterSpatialGeometry(cone, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Outside,
          "cone rejects a point outside its half-angle");
    cone.halfAngleRadians = 0.7853982f;
    sample.position.x = 14.0f;
    sample.position.y = 24.0f;
    Check(EvaluateEncounterSpatialGeometry(cone, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Boundary,
          "cone half-angle edge is boundary");

    EncounterSpatialGeometry line = MakeGeometry();
    line.kind = EncounterSpatialGeometryKind::Line;
    line.radiusYards = 0.0f;
    line.end.x = 20.0f;
    line.end.y = 20.0f;
    line.end.z = 3.0f;
    line.halfWidthYards = 2.0f;
    sample = MakePositionSample(line, 15.0f, 21.0f, 3.0f);
    Check(EvaluateEncounterSpatialGeometry(line, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "line corridor accepts a point within its half-width");
    sample.position.y = 22.0f;
    Check(EvaluateEncounterSpatialGeometry(line, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Boundary,
          "line corridor edge is boundary");
    sample.position.y = 22.1f;
    Check(EvaluateEncounterSpatialGeometry(line, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Outside,
          "line corridor rejects a point beyond its half-width");
}

void TestSpatialPointRelationForArea()
{
    EncounterSpatialGeometry area = MakeGeometry();
    area.kind = EncounterSpatialGeometryKind::Area;
    area.origin = EncounterPositionObservation{};
    area.radiusYards = 0.0f;
    area.vertexCount = 4u;
    area.vertices[0] = {0.0f, 0.0f, 0.0f};
    area.vertices[1] = {10.0f, 0.0f, 0.0f};
    area.vertices[2] = {10.0f, 10.0f, 0.0f};
    area.vertices[3] = {0.0f, 10.0f, 0.0f};
    EncounterSpatialPositionSample sample =
        MakePositionSample(area, 5.0f, 5.0f, 0.0f);
    Check(EvaluateEncounterSpatialGeometry(area, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "simple Area polygon classifies interior points");
    sample.position.x = 10.0f;
    Check(EvaluateEncounterSpatialGeometry(area, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Boundary,
          "simple Area polygon classifies edge points as boundary");
    sample.position.x = 11.0f;
    Check(EvaluateEncounterSpatialGeometry(area, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Outside,
          "simple Area polygon classifies exterior points");
}

void TestSpatialPointRelationRejectsStaleOrForeignInputs()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    EncounterSpatialPositionSample sample =
        MakePositionSample(geometry, 10.0f, 20.0f, 3.0f);
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::Inside,
          "matching encounter and source epoch permit evaluation");

    sample.encounter.generation++;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::WrongEncounter,
          "different encounter generation is rejected");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f);
    sample.sourcePartition.lifetimeGeneration++;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::DifferentMapLifetime,
          "same Map ID with a different lifetime is rejected");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f, 1050u,
                                geometry.sourceEpoch.value - 1u);
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::PositionEpochBeforeGeometry,
          "position from an older source epoch cannot evaluate newer geometry");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f, 500u);
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::StalePosition,
          "stale position sample is rejected");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f);
    geometry.observedAtMs = 500u;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::StaleGeometry,
          "stale geometry evidence is rejected");
    geometry = MakeGeometry();
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 2100u, 500u) ==
              EncounterSpatialPointRelation::InactiveGeometry,
          "expired geometry interval is rejected");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f, 1150u);
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::StalePosition,
          "future-dated position sample is rejected");
    sample = MakePositionSample(geometry, 10.0f, 20.0f, 3.0f);
    sample.position.x = std::numeric_limits<float>::quiet_NaN();
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::InvalidPosition,
          "non-finite position sample is rejected");
    sample = MakePositionSample(geometry, 0.0f, 0.0f, 0.0f);
    sample.hasPosition = false;
    Check(EvaluateEncounterSpatialGeometry(geometry, sample, 1100u, 500u) ==
              EncounterSpatialPointRelation::InvalidPosition,
          "default zero coordinates without an explicit position fact stay Unknown");
    geometry.verticalToleranceYards =
        MaxEncounterSpatialVerticalToleranceYards + 1.0f;
    Check(!geometry.IsValid(),
          "vertical tolerance is bounded like other spatial extents");
}

void TestSpatialCrossDomainEpochsUseTimestampSkew()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    EncounterSpatialPositionSample sample =
        MakePositionSample(geometry, 10.0f, 20.0f, 3.0f, 1050u, 1u);
    sample.sourceEpochDomain =
        EncounterSpatialEpochDomain::GroupRaidMapMemberPartition;

    // The Group/Raid store epoch (1) is numerically lower than the
    // Encounter Map store epoch (12). Different domains must not compare
    // those counters; the shared clock and exact Map lifetime are the fence.
    Check(EvaluateEncounterSpatialGeometry(
              geometry, sample, 1100u, 500u, 250u) ==
              EncounterSpatialPointRelation::Inside,
          "different epoch domains use the shared timestamp, not counter order");

    sample.sampledAtMs = 899u;
    Check(EvaluateEncounterSpatialGeometry(
              geometry, sample, 1100u, 500u, 250u) ==
              EncounterSpatialPointRelation::PositionSampleBeforeGeometry,
          "cross-domain position sampled before geometry is rejected");

    sample.sampledAtMs = 1151u;
    Check(EvaluateEncounterSpatialGeometry(
              geometry, sample, 1200u, 500u, 250u) ==
              EncounterSpatialPointRelation::SourceObservationSkewExceeded,
          "cross-domain sample skew above the configured bound is rejected");

    sample.sourceEpochDomain = geometry.sourceEpochDomain;
    sample.sourceEpoch.value = geometry.sourceEpoch.value - 1u;
    sample.sampledAtMs = 1060u;
    Check(EvaluateEncounterSpatialGeometry(
              geometry, sample, 1100u, 500u, 250u) ==
              EncounterSpatialPointRelation::PositionEpochBeforeGeometry,
          "same-domain epoch order remains authoritative");

    Check(EvaluateEncounterSpatialGeometry(
              geometry, sample, 1100u, 500u,
              MaxEncounterSpatialCrossDomainSkewMs + 1u) ==
              EncounterSpatialPointRelation::InvalidTimeWindow,
          "cross-domain skew configuration is bounded");

    geometry.sourceEpochDomain = EncounterSpatialEpochDomain::Unknown;
    Check(!geometry.IsValid(),
          "geometry cannot omit its epoch domain");
    sample.sourceEpochDomain = EncounterSpatialEpochDomain::Unknown;
    Check(!sample.IsValid(),
          "position sample cannot omit its epoch domain");
}

void TestMalformedCoordinatesAndShapeFields()
{
    EncounterSpatialGeometry geometry = MakeGeometry();
    geometry.origin.x = std::numeric_limits<float>::infinity();
    Check(!geometry.IsValid(), "non-finite coordinates are rejected");

    geometry = MakeGeometry();
    geometry.origin.y = MaxEncounterSpatialCoordinate + 1.0f;
    Check(!geometry.IsValid(), "out-of-world coordinates are rejected");

    geometry = MakeGeometry();
    geometry.radiusYards = MaxEncounterSpatialExtentYards + 1.0f;
    Check(!geometry.IsValid(), "unbounded radius is rejected");

    geometry = MakeGeometry();
    geometry.halfWidthYards = 1.0f;
    Check(!geometry.IsValid(), "shape-inapplicable fields must remain empty");
}
}

int main()
{
    TestIdentityWindowAndFreshness();
    TestClockWrapAndFutureSamples();
    TestCircleAndConeGeometry();
    TestLineAndAreaGeometry();
    TestMalformedCoordinatesAndShapeFields();
    TestSpatialPointRelationForPointRadiusAndCircle();
    TestSpatialPointRelationForConeAndLine();
    TestSpatialPointRelationForArea();
    TestSpatialPointRelationRejectsStaleOrForeignInputs();
    TestSpatialCrossDomainEpochsUseTimestampSkew();
    TestSpatialIntentCompilerAvoidAndStayWithin();
    TestSpatialIntentConflictsAndMultipleRegions();
    TestSpatialIntentPartialMapScopeAndUnsupportedShape();

    if (failures)
    {
        std::cerr << "Encounter spatial geometry/intent contract failures: "
                  << failures << std::endl;
        return EXIT_FAILURE;
    }

    std::cout << "Encounter spatial geometry/intent contract tests passed"
              << std::endl;
    return EXIT_SUCCESS;
}
