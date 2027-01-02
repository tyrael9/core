#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_CONTRACT_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_CONTRACT_H

#include "EncounterObservationTypes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace PartyBotEngine {
namespace GroupRaid {

static std::size_t const MaxEncounterSpatialAreaVertices = 16u;
static std::uint32_t const MaxEncounterSpatialValidityWindowMs = 600000u;
static std::uint32_t const MaxEncounterSpatialObservationAgeMs = 60000u;
static std::uint32_t const MaxEncounterSpatialCrossDomainSkewMs = 1000u;
static std::uint32_t const DefaultEncounterSpatialCrossDomainSkewMs = 250u;
static float const MaxEncounterSpatialCoordinate = 100000.0f;
static float const MaxEncounterSpatialExtentYards = 500.0f;
static float const MaxEncounterSpatialVerticalToleranceYards = 100.0f;
static float const MaxEncounterSpatialAngleRadians = 6.28318530717958647692f;
static float const MaxEncounterSpatialHalfAngleRadians = 3.1415927f;
static double const EncounterSpatialGeometryEpsilon = 0.00001;

enum class EncounterSpatialEpochDomain : std::uint8_t
{
    Unknown = 0,
    EncounterMapPartition,
    GroupRaidMapMemberPartition
};

inline bool IsValidEncounterSpatialEpochDomain(
    EncounterSpatialEpochDomain domain)
{
    return domain == EncounterSpatialEpochDomain::EncounterMapPartition ||
        domain == EncounterSpatialEpochDomain::GroupRaidMapMemberPartition;
}

enum class EncounterSpatialGeometryKind : std::uint8_t
{
    PointRadius = 0,
    Circle,
    Cone,
    Line,
    Area
};

inline bool IsValidEncounterSpatialGeometryKind(
    EncounterSpatialGeometryKind kind)
{
    return kind == EncounterSpatialGeometryKind::PointRadius ||
        kind == EncounterSpatialGeometryKind::Circle ||
        kind == EncounterSpatialGeometryKind::Cone ||
        kind == EncounterSpatialGeometryKind::Line ||
        kind == EncounterSpatialGeometryKind::Area;
}

struct EncounterSpatialPoint
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    bool IsValid() const
    {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            std::fabs(x) <= MaxEncounterSpatialCoordinate &&
            std::fabs(y) <= MaxEncounterSpatialCoordinate &&
            std::fabs(z) <= MaxEncounterSpatialCoordinate;
    }

    bool IsEmpty() const
    {
        return x == 0.0f && y == 0.0f && z == 0.0f;
    }
};

inline EncounterSpatialPoint MakeEncounterSpatialPoint(
    EncounterPositionObservation const& position)
{
    EncounterSpatialPoint point;
    point.x = position.x;
    point.y = position.y;
    point.z = position.z;
    return point;
}

inline bool IsEncounterSpatialPointFinite(
    EncounterPositionObservation const& position)
{
    return std::isfinite(position.x) && std::isfinite(position.y) &&
        std::isfinite(position.z) &&
        std::fabs(position.x) <= MaxEncounterSpatialCoordinate &&
        std::fabs(position.y) <= MaxEncounterSpatialCoordinate &&
        std::fabs(position.z) <= MaxEncounterSpatialCoordinate;
}

inline double EncounterSpatialCross(
    EncounterSpatialPoint const& a,
    EncounterSpatialPoint const& b,
    EncounterSpatialPoint const& c)
{
    return (static_cast<double>(b.x) - a.x) *
               (static_cast<double>(c.y) - a.y) -
           (static_cast<double>(b.y) - a.y) *
               (static_cast<double>(c.x) - a.x);
}

inline bool EncounterSpatialPointOnSegment(
    EncounterSpatialPoint const& a,
    EncounterSpatialPoint const& b,
    EncounterSpatialPoint const& p)
{
    return std::fabs(EncounterSpatialCross(a, b, p)) <=
               EncounterSpatialGeometryEpsilon &&
        static_cast<double>(p.x) >=
            std::min(static_cast<double>(a.x), static_cast<double>(b.x)) -
                EncounterSpatialGeometryEpsilon &&
        static_cast<double>(p.x) <=
            std::max(static_cast<double>(a.x), static_cast<double>(b.x)) +
                EncounterSpatialGeometryEpsilon &&
        static_cast<double>(p.y) >=
            std::min(static_cast<double>(a.y), static_cast<double>(b.y)) -
                EncounterSpatialGeometryEpsilon &&
        static_cast<double>(p.y) <=
            std::max(static_cast<double>(a.y), static_cast<double>(b.y)) +
                EncounterSpatialGeometryEpsilon;
}

inline bool EncounterSpatialSegmentsIntersect(
    EncounterSpatialPoint const& a,
    EncounterSpatialPoint const& b,
    EncounterSpatialPoint const& c,
    EncounterSpatialPoint const& d)
{
    double const abC = EncounterSpatialCross(a, b, c);
    double const abD = EncounterSpatialCross(a, b, d);
    double const cdA = EncounterSpatialCross(c, d, a);
    double const cdB = EncounterSpatialCross(c, d, b);

    bool const oppositeAB =
        (abC > EncounterSpatialGeometryEpsilon &&
         abD < -EncounterSpatialGeometryEpsilon) ||
        (abC < -EncounterSpatialGeometryEpsilon &&
         abD > EncounterSpatialGeometryEpsilon);
    bool const oppositeCD =
        (cdA > EncounterSpatialGeometryEpsilon &&
         cdB < -EncounterSpatialGeometryEpsilon) ||
        (cdA < -EncounterSpatialGeometryEpsilon &&
         cdB > EncounterSpatialGeometryEpsilon);
    if (oppositeAB && oppositeCD)
        return true;

    return EncounterSpatialPointOnSegment(a, b, c) ||
        EncounterSpatialPointOnSegment(a, b, d) ||
        EncounterSpatialPointOnSegment(c, d, a) ||
        EncounterSpatialPointOnSegment(c, d, b);
}

inline bool IsEncounterSpatialSimplePolygon(
    std::array<EncounterSpatialPoint, MaxEncounterSpatialAreaVertices> const& vertices,
    std::uint8_t vertexCount)
{
    if (vertexCount < 3u ||
        vertexCount > MaxEncounterSpatialAreaVertices)
        return false;

    float const planeZ = vertices[0].z;
    double twiceArea = 0.0;
    for (std::size_t i = 0; i < vertexCount; ++i)
    {
        EncounterSpatialPoint const& current = vertices[i];
        EncounterSpatialPoint const& next = vertices[(i + 1u) % vertexCount];
        if (!current.IsValid() ||
            std::fabs(static_cast<double>(current.z) - planeZ) >
                EncounterSpatialGeometryEpsilon)
            return false;
        double const dx = static_cast<double>(next.x) - current.x;
        double const dy = static_cast<double>(next.y) - current.y;
        if (dx * dx + dy * dy <= EncounterSpatialGeometryEpsilon *
                                         EncounterSpatialGeometryEpsilon)
            return false;
        twiceArea += static_cast<double>(current.x) * next.y -
            static_cast<double>(next.x) * current.y;
    }
    if (std::fabs(twiceArea) <= EncounterSpatialGeometryEpsilon)
        return false;

    for (std::size_t i = 0; i < vertexCount; ++i)
    {
        std::size_t const iNext = (i + 1u) % vertexCount;
        for (std::size_t j = i + 1u; j < vertexCount; ++j)
        {
            std::size_t const jNext = (j + 1u) % vertexCount;
            if (i == j || iNext == j || jNext == i)
                continue;
            if (EncounterSpatialSegmentsIntersect(
                    vertices[i], vertices[iNext],
                    vertices[j], vertices[jNext]))
                return false;
        }
    }
    return true;
}

// A detached geometry value. It contains no Core object, Map pointer or
// encounter-script state. Providers may construct it only from shared,
// player-observable positions/hazards or versioned Encounter Knowledge.
struct EncounterSpatialGeometry
{
    EncounterIdentity encounter;
    MapPartitionIdentity sourcePartition;
    ObservationEpoch sourceEpoch;
    EncounterSpatialEpochDomain sourceEpochDomain =
        EncounterSpatialEpochDomain::Unknown;
    std::uint32_t geometryId = 0;
    std::uint32_t generation = 0;
    std::uint32_t observedAtMs = 0;
    // Active interval is half-open [validFromMs, validUntilMs); unsigned
    // serial arithmetic keeps intervals correct across the uint32 clock wrap.
    std::uint32_t validFromMs = 0;
    std::uint32_t validUntilMs = 0;
    EncounterSpatialGeometryKind kind =
        EncounterSpatialGeometryKind::PointRadius;

    EncounterPositionObservation origin;
    EncounterPositionObservation end;
    float radiusYards = 0.0f;
    float verticalToleranceYards = 0.0f;
    float halfWidthYards = 0.0f;
    float halfAngleRadians = 0.0f;
    std::array<EncounterSpatialPoint, MaxEncounterSpatialAreaVertices> vertices = {};
    std::uint8_t vertexCount = 0;

    bool HasValidIdentityAndWindow() const
    {
        std::uint32_t const windowMs =
            static_cast<std::uint32_t>(validUntilMs - validFromMs);
        return encounter.IsValid() && sourcePartition.IsValid() &&
            sourceEpoch.IsValid() && IsValidEncounterSpatialEpochDomain(sourceEpochDomain) &&
            geometryId != 0 && generation != 0 &&
            windowMs != 0 &&
            windowMs <= MaxEncounterSpatialValidityWindowMs;
    }

    bool HasEmptyEndAndPolygon() const
    {
        if (end.x != 0.0f || end.y != 0.0f || end.z != 0.0f ||
            end.orientation != 0.0f || vertexCount != 0u)
            return false;
        for (EncounterSpatialPoint const& vertex : vertices)
            if (!vertex.IsEmpty())
                return false;
        return true;
    }

    bool HasEmptyOrigin() const
    {
        return origin.x == 0.0f && origin.y == 0.0f &&
            origin.z == 0.0f && origin.orientation == 0.0f;
    }

    bool HasEmptyPolygon() const
    {
        if (vertexCount != 0u)
            return false;
        for (EncounterSpatialPoint const& vertex : vertices)
            if (!vertex.IsEmpty())
                return false;
        return true;
    }

    bool IsValid() const
    {
        if (!HasValidIdentityAndWindow() ||
            !IsValidEncounterSpatialGeometryKind(kind) ||
            !IsEncounterSpatialPointFinite(origin) ||
            !std::isfinite(origin.orientation) ||
            !std::isfinite(radiusYards) ||
            !std::isfinite(verticalToleranceYards) ||
            !std::isfinite(halfWidthYards) ||
            !std::isfinite(halfAngleRadians) ||
            radiusYards < 0.0f ||
            radiusYards > MaxEncounterSpatialExtentYards ||
            verticalToleranceYards < 0.0f ||
            verticalToleranceYards > MaxEncounterSpatialVerticalToleranceYards ||
            halfWidthYards < 0.0f ||
            halfWidthYards > MaxEncounterSpatialExtentYards ||
            halfAngleRadians < 0.0f ||
            halfAngleRadians > MaxEncounterSpatialHalfAngleRadians)
            return false;

        switch (kind)
        {
            case EncounterSpatialGeometryKind::PointRadius:
                return HasEmptyEndAndPolygon() &&
                    origin.orientation == 0.0f &&
                    halfWidthYards == 0.0f &&
                    halfAngleRadians == 0.0f;

            case EncounterSpatialGeometryKind::Circle:
                return radiusYards > 0.0f &&
                    HasEmptyEndAndPolygon() &&
                    origin.orientation == 0.0f &&
                    halfWidthYards == 0.0f &&
                    halfAngleRadians == 0.0f;

            case EncounterSpatialGeometryKind::Cone:
                return radiusYards > 0.0f &&
                    origin.orientation >= 0.0f &&
                    origin.orientation < MaxEncounterSpatialAngleRadians &&
                    HasEmptyEndAndPolygon() &&
                    halfWidthYards == 0.0f &&
                    halfAngleRadians > 0.0f;

            case EncounterSpatialGeometryKind::Line:
                return IsEncounterSpatialPointFinite(end) &&
                    (origin.x != end.x || origin.y != end.y) &&
                    std::fabs(static_cast<double>(origin.z) - end.z) <=
                        EncounterSpatialGeometryEpsilon &&
                    origin.orientation == 0.0f &&
                    end.orientation == 0.0f &&
                    radiusYards == 0.0f &&
                    halfWidthYards > 0.0f &&
                    halfAngleRadians == 0.0f &&
                    HasEmptyPolygon();

            case EncounterSpatialGeometryKind::Area:
                if (!HasEmptyOrigin() || end.x != 0.0f || end.y != 0.0f ||
                    end.z != 0.0f || end.orientation != 0.0f ||
                    radiusYards != 0.0f || halfWidthYards != 0.0f ||
                    halfAngleRadians != 0.0f)
                    return false;
                for (std::size_t i = vertexCount;
                     i < MaxEncounterSpatialAreaVertices; ++i)
                    if (!vertices[i].IsEmpty())
                        return false;
                return IsEncounterSpatialSimplePolygon(vertices, vertexCount);
        }
        return false;
    }

    bool IsFreshAt(std::uint32_t nowMs, std::uint32_t maxAgeMs) const
    {
        if (maxAgeMs == 0u ||
            maxAgeMs > MaxEncounterSpatialObservationAgeMs)
            return false;
        std::uint32_t const ageMs =
            static_cast<std::uint32_t>(nowMs - observedAtMs);
        return ageMs < maxAgeMs && ageMs < 0x80000000u;
    }

    bool IsActiveAt(std::uint32_t nowMs) const
    {
        if (!HasValidIdentityAndWindow())
            return false;
        std::uint32_t const elapsedMs =
            static_cast<std::uint32_t>(nowMs - validFromMs);
        std::uint32_t const windowMs =
            static_cast<std::uint32_t>(validUntilMs - validFromMs);
        return elapsedMs < windowMs;
    }

    bool IsUsableAt(std::uint32_t nowMs, std::uint32_t maxAgeMs) const
    {
        return IsValid() && IsFreshAt(nowMs, maxAgeMs) &&
            IsActiveAt(nowMs);
    }
};

// A position sample is bound to the exact Encounter, Map lifetime and source
// epoch. Map-local coordinates from another instance/lifetime are never
// compared, even when their numeric XYZ values happen to match.
struct EncounterSpatialPositionSample
{
    EncounterIdentity encounter;
    MapPartitionIdentity sourcePartition;
    ObservationEpoch sourceEpoch;
    EncounterSpatialEpochDomain sourceEpochDomain =
        EncounterSpatialEpochDomain::Unknown;
    std::uint32_t sampledAtMs = 0;
    bool hasPosition = false;
    EncounterSpatialPoint position;

    bool IsValid() const
    {
        return encounter.IsValid() && sourcePartition.IsValid() &&
            sourceEpoch.IsValid() && IsValidEncounterSpatialEpochDomain(sourceEpochDomain) &&
            hasPosition && position.IsValid();
    }

    bool IsFreshAt(std::uint32_t nowMs, std::uint32_t maxAgeMs) const
    {
        if (maxAgeMs == 0u ||
            maxAgeMs > MaxEncounterSpatialObservationAgeMs ||
            !ObservationSampleIsNotOlder(nowMs, sampledAtMs))
            return false;
        return static_cast<std::uint32_t>(nowMs - sampledAtMs) < maxAgeMs;
    }
};

enum class EncounterSpatialPointRelation : std::uint8_t
{
    Inside = 0,
    Outside,
    Boundary,
    InvalidGeometry,
    InvalidPosition,
    WrongEncounter,
    DifferentMapLifetime,
    PositionEpochBeforeGeometry,
    PositionSampleBeforeGeometry,
    SourceObservationSkewExceeded,
    InvalidTimeWindow,
    InactiveGeometry,
    StaleGeometry,
    StalePosition
};

inline EncounterSpatialPointRelation EvaluateEncounterSpatialGeometry(
    EncounterSpatialGeometry const& geometry,
    EncounterSpatialPositionSample const& sample,
    std::uint32_t nowMs,
    std::uint32_t maxAgeMs,
    std::uint32_t maxCrossDomainSkewMs =
        DefaultEncounterSpatialCrossDomainSkewMs)
{
    if (maxAgeMs == 0u ||
        maxAgeMs > MaxEncounterSpatialObservationAgeMs ||
        maxCrossDomainSkewMs > MaxEncounterSpatialCrossDomainSkewMs ||
        maxCrossDomainSkewMs >= 0x80000000u)
        return EncounterSpatialPointRelation::InvalidTimeWindow;
    if (!geometry.IsValid())
        return EncounterSpatialPointRelation::InvalidGeometry;
    if (!sample.IsValid())
        return EncounterSpatialPointRelation::InvalidPosition;
    if (sample.encounter != geometry.encounter)
        return EncounterSpatialPointRelation::WrongEncounter;
    if (sample.sourcePartition != geometry.sourcePartition)
        return EncounterSpatialPointRelation::DifferentMapLifetime;
    if (!geometry.IsActiveAt(nowMs))
        return EncounterSpatialPointRelation::InactiveGeometry;
    if (!geometry.IsFreshAt(nowMs, maxAgeMs))
        return EncounterSpatialPointRelation::StaleGeometry;
    if (!sample.IsFreshAt(nowMs, maxAgeMs))
        return EncounterSpatialPointRelation::StalePosition;

    if (sample.sourceEpochDomain == geometry.sourceEpochDomain)
    {
        if (sample.sourceEpoch.value < geometry.sourceEpoch.value)
            return EncounterSpatialPointRelation::PositionEpochBeforeGeometry;
        if (!ObservationSampleIsNotOlder(
                sample.sampledAtMs, geometry.observedAtMs))
            return EncounterSpatialPointRelation::PositionSampleBeforeGeometry;
    }
    else
    {
        // Epoch counters belong to separate Store namespaces. Never compare
        // their numeric values; use their shared monotonic Core millisecond
        // clock and a bounded cross-domain sample skew instead.
        if (!ObservationSampleIsNotOlder(
                sample.sampledAtMs, geometry.observedAtMs))
            return EncounterSpatialPointRelation::PositionSampleBeforeGeometry;
        std::uint32_t const sourceSkewMs =
            static_cast<std::uint32_t>(sample.sampledAtMs - geometry.observedAtMs);
        if (sourceSkewMs > maxCrossDomainSkewMs)
            return EncounterSpatialPointRelation::SourceObservationSkewExceeded;
    }

    double const x = sample.position.x;
    double const y = sample.position.y;
    double const dx = x - geometry.origin.x;
    double const dy = y - geometry.origin.y;
    double referenceZ = geometry.origin.z;
    if (geometry.kind == EncounterSpatialGeometryKind::Area)
        referenceZ = geometry.vertices[0].z;
    double const verticalDistance =
        std::fabs(static_cast<double>(sample.position.z) - referenceZ);
    if (verticalDistance >
        static_cast<double>(geometry.verticalToleranceYards) +
            EncounterSpatialGeometryEpsilon)
        return EncounterSpatialPointRelation::Outside;
    bool const verticalBoundary =
        geometry.verticalToleranceYards > 0.0f &&
        std::fabs(verticalDistance - geometry.verticalToleranceYards) <=
            EncounterSpatialGeometryEpsilon;

    EncounterSpatialPointRelation relation =
        EncounterSpatialPointRelation::Outside;
    switch (geometry.kind)
    {
        case EncounterSpatialGeometryKind::PointRadius:
        case EncounterSpatialGeometryKind::Circle:
        {
            double const distanceSquared = dx * dx + dy * dy;
            double const radiusSquared =
                static_cast<double>(geometry.radiusYards) *
                geometry.radiusYards;
            double const delta = distanceSquared - radiusSquared;
            if (delta > EncounterSpatialGeometryEpsilon)
                relation = EncounterSpatialPointRelation::Outside;
            else if (std::fabs(delta) <= EncounterSpatialGeometryEpsilon)
                relation = EncounterSpatialPointRelation::Boundary;
            else
                relation = EncounterSpatialPointRelation::Inside;
            break;
        }

        case EncounterSpatialGeometryKind::Cone:
        {
            double const distanceSquared = dx * dx + dy * dy;
            double const radiusSquared =
                static_cast<double>(geometry.radiusYards) *
                geometry.radiusYards;
            if (distanceSquared - radiusSquared >
                EncounterSpatialGeometryEpsilon)
            {
                relation = EncounterSpatialPointRelation::Outside;
                break;
            }
            bool radialBoundary =
                std::fabs(distanceSquared - radiusSquared) <=
                    EncounterSpatialGeometryEpsilon;
            bool angularBoundary = false;
            if (distanceSquared > EncounterSpatialGeometryEpsilon *
                                      EncounterSpatialGeometryEpsilon)
            {
                double const direction = std::atan2(dy, dx);
                double const heading = geometry.origin.orientation;
                double const angleDifference = std::fabs(std::atan2(
                    std::sin(direction - heading),
                    std::cos(direction - heading)));
                if (angleDifference - geometry.halfAngleRadians >
                    EncounterSpatialGeometryEpsilon)
                {
                    relation = EncounterSpatialPointRelation::Outside;
                    break;
                }
                angularBoundary =
                    std::fabs(angleDifference - geometry.halfAngleRadians) <=
                    EncounterSpatialGeometryEpsilon;
            }
            relation = (radialBoundary || angularBoundary)
                ? EncounterSpatialPointRelation::Boundary
                : EncounterSpatialPointRelation::Inside;
            break;
        }

        case EncounterSpatialGeometryKind::Line:
        {
            double const x1 = geometry.origin.x;
            double const y1 = geometry.origin.y;
            double const x2 = geometry.end.x;
            double const y2 = geometry.end.y;
            double const vx = x2 - x1;
            double const vy = y2 - y1;
            double const lengthSquared = vx * vx + vy * vy;
            double projection = ((x - x1) * vx + (y - y1) * vy) /
                lengthSquared;
            if (projection < 0.0)
                projection = 0.0;
            else if (projection > 1.0)
                projection = 1.0;
            double const nearestX = x1 + projection * vx;
            double const nearestY = y1 + projection * vy;
            double const distanceX = x - nearestX;
            double const distanceY = y - nearestY;
            double const distanceSquared =
                distanceX * distanceX + distanceY * distanceY;
            double const widthSquared =
                static_cast<double>(geometry.halfWidthYards) *
                geometry.halfWidthYards;
            double const delta = distanceSquared - widthSquared;
            if (delta > EncounterSpatialGeometryEpsilon)
                relation = EncounterSpatialPointRelation::Outside;
            else if (std::fabs(delta) <= EncounterSpatialGeometryEpsilon)
                relation = EncounterSpatialPointRelation::Boundary;
            else
                relation = EncounterSpatialPointRelation::Inside;
            break;
        }

        case EncounterSpatialGeometryKind::Area:
        {
            bool inside = false;
            for (std::size_t i = 0, j = geometry.vertexCount - 1u;
                 i < geometry.vertexCount; j = i++)
            {
                EncounterSpatialPoint const& a = geometry.vertices[j];
                EncounterSpatialPoint const& b = geometry.vertices[i];
                if (EncounterSpatialPointOnSegment(a, b, sample.position))
                {
                    relation = EncounterSpatialPointRelation::Boundary;
                    inside = false;
                    break;
                }
                bool const crosses = (a.y > y) != (b.y > y);
                if (crosses)
                {
                    double const crossingX =
                        static_cast<double>(b.x - a.x) *
                        (y - a.y) / static_cast<double>(b.y - a.y) + a.x;
                    if (x < crossingX)
                        inside = !inside;
                }
            }
            if (relation != EncounterSpatialPointRelation::Boundary)
                relation = inside ? EncounterSpatialPointRelation::Inside
                                  : EncounterSpatialPointRelation::Outside;
            break;
        }
    }

    if (verticalBoundary &&
        relation == EncounterSpatialPointRelation::Inside)
        return EncounterSpatialPointRelation::Boundary;
    return relation;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
