#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_POSITION_RELATION_FRAME_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_POSITION_RELATION_FRAME_H
#include "EncounterSpatialGeometryFrameContract.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

static std::size_t const MaxEncounterSpatialPositionRelations =
    MaxGroupRaidMembers * MaxEncounterSpatialGeometries;

enum class EncounterSpatialPositionRelationCoverage : std::uint8_t
{ NotConfigured = 0, Partial, Complete };

inline bool IsResolvedEncounterSpatialPointRelation(EncounterSpatialPointRelation r)
{
    return r == EncounterSpatialPointRelation::Inside ||
        r == EncounterSpatialPointRelation::Outside ||
        r == EncounterSpatialPointRelation::Boundary;
}
inline bool IsValidEncounterSpatialPositionRelationCoverage(
    EncounterSpatialPositionRelationCoverage c)
{
    return c == EncounterSpatialPositionRelationCoverage::NotConfigured ||
        c == EncounterSpatialPositionRelationCoverage::Partial ||
        c == EncounterSpatialPositionRelationCoverage::Complete;
}
inline bool IsValidEncounterSpatialPointRelation(EncounterSpatialPointRelation r)
{
    return static_cast<std::uint8_t>(r) <=
        static_cast<std::uint8_t>(EncounterSpatialPointRelation::StalePosition);
}

struct EncounterSpatialPositionRelation
{
    std::uint64_t actorGuid = 0;
    MemberBindingGeneration actorBinding;
    std::uint32_t geometryId = 0;
    std::uint32_t geometryGeneration = 0;
    MapPartitionIdentity sourcePartition;
    ObservationEpoch positionSourceEpoch;
    EncounterSpatialEpochDomain positionSourceEpochDomain =
        EncounterSpatialEpochDomain::Unknown;
    std::uint32_t positionSampledAtMs = 0;
    bool hasPosition = false;
    EncounterSpatialPoint position;
    EncounterSpatialPointRelation relation =
        EncounterSpatialPointRelation::InvalidPosition;
};

struct EncounterSpatialPositionRelationFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    ObservationEpoch groupRaidEpoch;
    ObservationEpoch encounterEpoch;
    std::uint32_t sampledAtMs = 0;
    std::uint32_t geometryFrameSampledAtMs = 0;
    EncounterSpatialPositionRelationCoverage coverage =
        EncounterSpatialPositionRelationCoverage::NotConfigured;
    std::vector<EncounterSpatialPositionRelation> relations;
    // Empty + Partial means the incomplete actor scope could not be isolated.
    std::vector<std::uint64_t> incompleteActorGuids;
};

enum class EncounterSpatialPositionRelationBuildResult : std::uint8_t
{
    BuiltNotConfigured, BuiltPartial, BuiltComplete,
    InvalidGeometryFrame, InvalidGroupObservation,
    InvalidEncounterObservation, TooManyRelations, TooManyIncompleteActors
};

inline GroupRaidObservationMember const* FindSpatialRosterMember(
    GroupRaidObservation const& group, std::uint64_t actor)
{
    for (GroupRaidObservationMember const& m : group.members)
        if (m.rosterMember.guid == actor) return &m;
    return nullptr;
}
inline EncounterSpatialGeometry const* FindSpatialGeometry(
    EncounterSpatialGeometryFrame const& frame, std::uint32_t id,
    std::uint32_t generation, MapPartitionIdentity const& partition)
{
    for (EncounterSpatialGeometry const& g : frame.geometries)
        if (g.geometryId == id && g.generation == generation &&
            g.sourcePartition == partition) return &g;
    return nullptr;
}
inline bool AddIncompleteSpatialActor(
    EncounterSpatialPositionRelationFrame& frame, std::uint64_t actor)
{
    if (!actor) return false;
    if (std::find(frame.incompleteActorGuids.begin(),
                  frame.incompleteActorGuids.end(), actor) !=
        frame.incompleteActorGuids.end()) return true;
    if (frame.incompleteActorGuids.size() >= MaxGroupRaidMembers) return false;
    frame.incompleteActorGuids.push_back(actor);
    return true;
}
inline bool SpatialRelationLess(
    EncounterSpatialPositionRelation const& a,
    EncounterSpatialPositionRelation const& b)
{
    if (a.actorGuid != b.actorGuid) return a.actorGuid < b.actorGuid;
    if (a.sourcePartition.mapId != b.sourcePartition.mapId)
        return a.sourcePartition.mapId < b.sourcePartition.mapId;
    if (a.sourcePartition.instanceId != b.sourcePartition.instanceId)
        return a.sourcePartition.instanceId < b.sourcePartition.instanceId;
    if (a.sourcePartition.lifetimeGeneration != b.sourcePartition.lifetimeGeneration)
        return a.sourcePartition.lifetimeGeneration < b.sourcePartition.lifetimeGeneration;
    if (a.geometryId != b.geometryId) return a.geometryId < b.geometryId;
    return a.geometryGeneration < b.geometryGeneration;
}

inline EncounterSpatialPositionRelationBuildResult
BuildEncounterSpatialPositionRelationFrame(
    GroupRaidObservation const& group,
    EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometryFrame,
    std::uint32_t nowMs,
    EncounterSpatialPositionRelationFrame& output,
    std::uint32_t maxFrameAgeMs = MaxEncounterSpatialFrameAgeMs,
    std::uint32_t maxPositionAgeMs = MaxEncounterSpatialObservationAgeMs,
    std::uint32_t maxCrossDomainSkewMs = DefaultEncounterSpatialCrossDomainSkewMs)
{
    output = EncounterSpatialPositionRelationFrame();
    if (maxFrameAgeMs >= 0x80000000u || maxPositionAgeMs == 0u ||
        maxPositionAgeMs > MaxEncounterSpatialObservationAgeMs ||
        maxCrossDomainSkewMs > MaxEncounterSpatialCrossDomainSkewMs ||
        maxCrossDomainSkewMs >= 0x80000000u)
        return EncounterSpatialPositionRelationBuildResult::InvalidGeometryFrame;

    auto const geometryValidation = ValidateEncounterSpatialGeometryFrame(
        geometryFrame, group, encounter, nowMs, maxFrameAgeMs);
    if (!IsAcceptedEncounterSpatialGeometryFrame(geometryValidation))
        return EncounterSpatialPositionRelationBuildResult::InvalidGeometryFrame;

    output.group = geometryFrame.group;
    output.membership = geometryFrame.membership;
    output.encounter = geometryFrame.encounter;
    output.groupRaidEpoch = geometryFrame.groupRaidEpoch;
    output.encounterEpoch = geometryFrame.encounterEpoch;
    output.sampledAtMs = nowMs;
    output.geometryFrameSampledAtMs = geometryFrame.sampledAtMs;

    if (geometryFrame.coverage == EncounterSpatialGeometryFrameCoverage::NotConfigured)
    {
        output.coverage = EncounterSpatialPositionRelationCoverage::NotConfigured;
        return EncounterSpatialPositionRelationBuildResult::BuiltNotConfigured;
    }
    if (geometryFrame.coverage == EncounterSpatialGeometryFrameCoverage::Partial)
    {
        output.coverage = EncounterSpatialPositionRelationCoverage::Partial;
        return EncounterSpatialPositionRelationBuildResult::BuiltPartial;
    }
    if (group.completeness != ObservationCompleteness::Complete ||
        group.members.empty() || group.members.size() > MaxGroupRaidMembers)
        return EncounterSpatialPositionRelationBuildResult::InvalidGroupObservation;
    if (encounter.lifecycle != EncounterLifecycleState::Active ||
        encounter.completeness != ObservationCompleteness::Complete)
        return EncounterSpatialPositionRelationBuildResult::InvalidEncounterObservation;

    output.coverage = EncounterSpatialPositionRelationCoverage::Complete;
    for (EncounterSpatialGeometry const& geometry : geometryFrame.geometries)
    {
        if (!geometry.IsActiveAt(nowMs)) continue;
        GroupRaidObservationPartition const* partition =
            FindSpatialGroupPartition(group, geometry.sourcePartition);
        if (!partition)
            return EncounterSpatialPositionRelationBuildResult::InvalidGroupObservation;

        for (GroupRaidObservationMember const& member : group.members)
        {
            if (member.partition != geometry.sourcePartition) continue;
            bool const bindingKnown = member.hasMapObservation &&
                member.mapObservation.bindingGeneration.IsValid();
            if (!bindingKnown)
            {
                if (!AddIncompleteSpatialActor(output, member.rosterMember.guid))
                    return EncounterSpatialPositionRelationBuildResult::TooManyIncompleteActors;
                continue;
            }
            if (output.relations.size() >= MaxEncounterSpatialPositionRelations)
                return EncounterSpatialPositionRelationBuildResult::TooManyRelations;

            EncounterSpatialPositionSample sample;
            sample.encounter = geometryFrame.encounter;
            sample.sourcePartition = member.partition;
            sample.sourceEpoch = partition->epoch;
            sample.sourceEpochDomain =
                EncounterSpatialEpochDomain::GroupRaidMapMemberPartition;
            sample.sampledAtMs = partition->sampledAtMs;
            if (member.completeness == ObservationCompleteness::Complete &&
                member.mapObservation.IsValid() &&
                member.mapObservation.memberGuid == member.rosterMember.guid &&
                (member.mapObservation.validFields & MemberFieldPosition))
            {
                sample.hasPosition = true;
                sample.position.x = member.mapObservation.x;
                sample.position.y = member.mapObservation.y;
                sample.position.z = member.mapObservation.z;
            }
            auto const relation = EvaluateEncounterSpatialGeometry(
                geometry, sample, nowMs, maxPositionAgeMs, maxCrossDomainSkewMs);

            EncounterSpatialPositionRelation row;
            row.actorGuid = member.rosterMember.guid;
            row.actorBinding = member.mapObservation.bindingGeneration;
            row.geometryId = geometry.geometryId;
            row.geometryGeneration = geometry.generation;
            row.sourcePartition = member.partition;
            row.positionSourceEpoch = sample.sourceEpoch;
            row.positionSourceEpochDomain = sample.sourceEpochDomain;
            row.positionSampledAtMs = sample.sampledAtMs;
            row.hasPosition = sample.hasPosition;
            row.position = sample.position;
            row.relation = relation;
            output.relations.push_back(row);
            if (!IsResolvedEncounterSpatialPointRelation(relation) &&
                !AddIncompleteSpatialActor(output, row.actorGuid))
                return EncounterSpatialPositionRelationBuildResult::TooManyIncompleteActors;
        }
    }
    std::sort(output.relations.begin(), output.relations.end(), SpatialRelationLess);
    std::sort(output.incompleteActorGuids.begin(), output.incompleteActorGuids.end());
    if (!output.incompleteActorGuids.empty())
    {
        output.coverage = EncounterSpatialPositionRelationCoverage::Partial;
        return EncounterSpatialPositionRelationBuildResult::BuiltPartial;
    }
    return EncounterSpatialPositionRelationBuildResult::BuiltComplete;
}


inline bool SameEncounterSpatialPositionRelationEvidence(
    EncounterSpatialPositionRelation const& a,
    EncounterSpatialPositionRelation const& b)
{
    return a.actorGuid == b.actorGuid &&
        a.actorBinding == b.actorBinding &&
        a.geometryId == b.geometryId &&
        a.geometryGeneration == b.geometryGeneration &&
        a.sourcePartition == b.sourcePartition &&
        a.positionSourceEpoch == b.positionSourceEpoch &&
        a.positionSourceEpochDomain == b.positionSourceEpochDomain &&
        a.positionSampledAtMs == b.positionSampledAtMs &&
        a.hasPosition == b.hasPosition &&
        a.position.x == b.position.x &&
        a.position.y == b.position.y &&
        a.position.z == b.position.z &&
        a.relation == b.relation;
}

inline bool MatchesRebuiltEncounterSpatialPositionRelationFrame(
    EncounterSpatialPositionRelationFrame const& frame,
    GroupRaidObservation const& group,
    EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometryFrame,
    std::uint32_t nowMs,
    std::uint32_t maxFrameAgeMs,
    std::uint32_t maxPositionAgeMs,
    std::uint32_t maxCrossDomainSkewMs)
{
    EncounterSpatialPositionRelationFrame expected;
    EncounterSpatialPositionRelationBuildResult const result =
        BuildEncounterSpatialPositionRelationFrame(
            group, encounter, geometryFrame, nowMs, expected,
            maxFrameAgeMs, maxPositionAgeMs, maxCrossDomainSkewMs);
    if (result != EncounterSpatialPositionRelationBuildResult::BuiltNotConfigured &&
        result != EncounterSpatialPositionRelationBuildResult::BuiltPartial &&
        result != EncounterSpatialPositionRelationBuildResult::BuiltComplete)
        return false;

    if (frame.group != expected.group ||
        frame.membership != expected.membership ||
        frame.encounter != expected.encounter ||
        frame.groupRaidEpoch != expected.groupRaidEpoch ||
        frame.encounterEpoch != expected.encounterEpoch ||
        frame.sampledAtMs != expected.sampledAtMs ||
        frame.geometryFrameSampledAtMs != expected.geometryFrameSampledAtMs ||
        frame.coverage != expected.coverage ||
        frame.incompleteActorGuids != expected.incompleteActorGuids ||
        frame.relations.size() != expected.relations.size())
        return false;

    for (std::size_t i = 0; i < frame.relations.size(); ++i)
        if (!SameEncounterSpatialPositionRelationEvidence(
                frame.relations[i], expected.relations[i]))
            return false;
    return true;
}

inline bool ValidateEncounterSpatialPositionRelationFrame(
    EncounterSpatialPositionRelationFrame const& frame,
    GroupRaidObservation const& group,
    EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometryFrame,
    std::uint32_t nowMs,
    std::uint32_t maxFrameAgeMs = MaxEncounterSpatialFrameAgeMs,
    std::uint32_t maxPositionAgeMs = MaxEncounterSpatialObservationAgeMs,
    std::uint32_t maxCrossDomainSkewMs = DefaultEncounterSpatialCrossDomainSkewMs)
{
    if (maxFrameAgeMs >= 0x80000000u || maxPositionAgeMs == 0u ||
        maxPositionAgeMs > MaxEncounterSpatialObservationAgeMs ||
        maxCrossDomainSkewMs > MaxEncounterSpatialCrossDomainSkewMs ||
        maxCrossDomainSkewMs >= 0x80000000u ||
        !frame.group.IsValid() || !frame.membership.IsValid() ||
        !frame.encounter.IsValid() || !frame.groupRaidEpoch.IsValid() ||
        !frame.encounterEpoch.IsValid() ||
        !IsValidEncounterSpatialPositionRelationCoverage(frame.coverage) ||
        frame.relations.size() > MaxEncounterSpatialPositionRelations ||
        frame.incompleteActorGuids.size() > MaxGroupRaidMembers)
        return false;
    if (frame.group != group.group || frame.membership != group.membership ||
        frame.encounter != encounter.encounter ||
        frame.groupRaidEpoch != group.epoch || frame.encounterEpoch != encounter.epoch ||
        frame.geometryFrameSampledAtMs != geometryFrame.sampledAtMs ||
        frame.group != encounter.group || frame.membership != encounter.membership ||
        !ObservationSampleIsNotOlder(nowMs, frame.sampledAtMs) ||
        !ObservationSampleIsNotOlder(frame.sampledAtMs, geometryFrame.sampledAtMs) ||
        static_cast<std::uint32_t>(nowMs - frame.sampledAtMs) > maxFrameAgeMs)
        return false;

    auto const geometryValidation = ValidateEncounterSpatialGeometryFrame(
        geometryFrame, group, encounter, nowMs, maxFrameAgeMs);
    if (!IsAcceptedEncounterSpatialGeometryFrame(geometryValidation)) return false;
    if (geometryFrame.coverage != EncounterSpatialGeometryFrameCoverage::Complete)
    {
        if (!frame.relations.empty() || !frame.incompleteActorGuids.empty() ||
            !((geometryFrame.coverage == EncounterSpatialGeometryFrameCoverage::NotConfigured &&
               frame.coverage == EncounterSpatialPositionRelationCoverage::NotConfigured) ||
              (geometryFrame.coverage == EncounterSpatialGeometryFrameCoverage::Partial &&
               frame.coverage == EncounterSpatialPositionRelationCoverage::Partial)))
            return false;
        return MatchesRebuiltEncounterSpatialPositionRelationFrame(
            frame, group, encounter, geometryFrame, nowMs,
            maxFrameAgeMs, maxPositionAgeMs, maxCrossDomainSkewMs);
    }
    if (frame.coverage == EncounterSpatialPositionRelationCoverage::NotConfigured ||
        group.completeness != ObservationCompleteness::Complete ||
        encounter.completeness != ObservationCompleteness::Complete)
        return false;

    for (std::size_t i=0;i<frame.incompleteActorGuids.size();++i)
    {
        std::uint64_t actor=frame.incompleteActorGuids[i];
        if (!actor || (i && frame.incompleteActorGuids[i-1] >= actor) ||
            !FindSpatialRosterMember(group,actor)) return false;
    }

    bool unresolved=false;
    for (std::size_t i=0;i<frame.relations.size();++i)
    {
        auto const& row=frame.relations[i];
        if (!row.actorGuid || !row.actorBinding.IsValid() ||
            !row.geometryId || !row.geometryGeneration ||
            !row.sourcePartition.IsValid() || !row.positionSourceEpoch.IsValid() ||
            row.positionSourceEpochDomain !=
                EncounterSpatialEpochDomain::GroupRaidMapMemberPartition ||
            !IsValidEncounterSpatialPointRelation(row.relation) ||
            (row.hasPosition ? !row.position.IsValid() : !row.position.IsEmpty()))
            return false;
        auto const* member=FindSpatialRosterMember(group,row.actorGuid);
        auto const* partition=FindSpatialGroupPartition(group,row.sourcePartition);
        auto const* geometry=FindSpatialGeometry(
            geometryFrame,row.geometryId,row.geometryGeneration,row.sourcePartition);
        if (!member || member->partition != row.sourcePartition ||
            member->mapObservation.bindingGeneration != row.actorBinding ||
            !partition || row.positionSourceEpoch != partition->epoch ||
            row.positionSampledAtMs != partition->sampledAtMs ||
            !geometry || !geometry->IsActiveAt(nowMs))
            return false;
        EncounterSpatialPositionSample sample;
        sample.encounter=frame.encounter; sample.sourcePartition=row.sourcePartition;
        sample.sourceEpoch=row.positionSourceEpoch;
        sample.sourceEpochDomain=row.positionSourceEpochDomain;
        sample.sampledAtMs=row.positionSampledAtMs;
        sample.hasPosition=row.hasPosition; sample.position=row.position;
        if (EvaluateEncounterSpatialGeometry(
                *geometry,sample,nowMs,maxPositionAgeMs,maxCrossDomainSkewMs) != row.relation)
            return false;
        if (!IsResolvedEncounterSpatialPointRelation(row.relation)) unresolved=true;
        if (i && !SpatialRelationLess(frame.relations[i-1],row)) return false;
    }
    for (std::uint64_t actor:frame.incompleteActorGuids)
    {
        bool hasRows=false, hasUnresolved=false;
        for (auto const& row:frame.relations) if (row.actorGuid==actor)
        { hasRows=true; if (!IsResolvedEncounterSpatialPointRelation(row.relation)) hasUnresolved=true; }
        if (hasRows && !hasUnresolved) return false;
    }
    if (unresolved)
    {
        if (frame.coverage != EncounterSpatialPositionRelationCoverage::Partial) return false;
        for (auto const& row:frame.relations)
            if (!IsResolvedEncounterSpatialPointRelation(row.relation) &&
                std::find(frame.incompleteActorGuids.begin(),
                          frame.incompleteActorGuids.end(),row.actorGuid)==
                    frame.incompleteActorGuids.end()) return false;
    }
    if (!unresolved && frame.incompleteActorGuids.empty() &&
        frame.coverage != EncounterSpatialPositionRelationCoverage::Complete)
        return false;
    if ((unresolved || !frame.incompleteActorGuids.empty()) &&
        frame.coverage != EncounterSpatialPositionRelationCoverage::Partial)
        return false;
    return MatchesRebuiltEncounterSpatialPositionRelationFrame(
        frame, group, encounter, geometryFrame, nowMs,
        maxFrameAgeMs, maxPositionAgeMs, maxCrossDomainSkewMs);
}

} } // namespace PartyBotEngine::GroupRaid
#endif
