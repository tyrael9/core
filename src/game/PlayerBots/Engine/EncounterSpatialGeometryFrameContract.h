#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_FRAME_CONTRACT_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_GEOMETRY_FRAME_CONTRACT_H
#include "EncounterObservationContract.h"
#include "EncounterSpatialGeometryContract.h"
#include "GroupRaidObservationTypes.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

static std::size_t const MaxEncounterSpatialGeometries = 512u;
static std::uint32_t const MaxEncounterSpatialFrameAgeMs = 5000u;

enum class EncounterSpatialGeometryFrameCoverage : std::uint8_t
{
    NotConfigured = 0, Partial, Complete
};
inline bool IsValidEncounterSpatialGeometryFrameCoverage(
    EncounterSpatialGeometryFrameCoverage value)
{
    return value == EncounterSpatialGeometryFrameCoverage::NotConfigured ||
        value == EncounterSpatialGeometryFrameCoverage::Partial ||
        value == EncounterSpatialGeometryFrameCoverage::Complete;
}

// Companion to EncounterObservationFrame, built on the same World barrier.
// Each geometry row names the exact Map lifetime and the Store whose epoch
// namespace produced its source facts.
struct EncounterSpatialGeometryFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    ObservationEpoch groupRaidEpoch;
    ObservationEpoch encounterEpoch;
    std::uint32_t sampledAtMs = 0;
    EncounterSpatialGeometryFrameCoverage coverage =
        EncounterSpatialGeometryFrameCoverage::NotConfigured;
    std::vector<EncounterSpatialGeometry> geometries;
};

enum class EncounterSpatialGeometryFrameValidationResult : std::uint8_t
{
    AcceptedNotConfigured, AcceptedPartial, AcceptedComplete,
    InvalidIdentity, WrongGroup, StaleMembership, WrongEncounter,
    InvalidEpoch, InvalidCoverage, InvalidTimeWindow, FutureFrame, StaleFrame,
    IncompleteObservation, GroupEpochMismatch, EncounterEpochMismatch,
    MissingSourcePartition, InvalidSourcePartition, SourceEpochMismatch,
    InvalidGeometry, GeometryWrongEncounter, GeometryBeforeSource,
    GeometryAfterFrame, StaleGeometry, TooManyGeometries, DuplicateGeometry,
    StoreCapacityExceeded
};

inline GroupRaidObservationPartition const* FindSpatialGroupPartition(
    GroupRaidObservation const& observation, MapPartitionIdentity const& id)
{
    for (GroupRaidObservationPartition const& row : observation.partitions)
        if (row.partition == id) return &row;
    return nullptr;
}
inline EncounterObservationPartition const* FindSpatialEncounterPartition(
    EncounterObservationFrame const& observation, MapPartitionIdentity const& id)
{
    for (EncounterObservationPartition const& row : observation.partitions)
        if (SameEncounterPartitionIdentity(row.identity, id)) return &row;
    return nullptr;
}
inline bool IsSpatialSourcePartitionCurrent(
    GroupRaidObservationPartition const* groupPart,
    EncounterObservationPartition const* encounterPart,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    if (!groupPart || !encounterPart ||
        !groupPart->partition.IsValid() || !encounterPart->IsValid() ||
        groupPart->partition != encounterPart->identity ||
        !groupPart->fresh || !groupPart->usable ||
        !encounterPart->fresh || !encounterPart->usable ||
        groupPart->completeness != ObservationCompleteness::Complete ||
        encounterPart->completeness != ObservationCompleteness::Complete)
        return false;
    return ObservationSampleIsNotOlder(nowMs, groupPart->sampledAtMs) &&
        ObservationSampleIsNotOlder(nowMs, encounterPart->sampledAtMs) &&
        static_cast<std::uint32_t>(nowMs - groupPart->sampledAtMs) <= maxAgeMs &&
        static_cast<std::uint32_t>(nowMs - encounterPart->sampledAtMs) <= maxAgeMs;
}

inline EncounterSpatialGeometryFrameValidationResult
ValidateEncounterSpatialGeometryFrame(
    EncounterSpatialGeometryFrame const& frame,
    GroupRaidObservation const& groupObservation,
    EncounterObservationFrame const& encounterObservation,
    std::uint32_t nowMs,
    std::uint32_t maxFrameAgeMs = MaxEncounterSpatialFrameAgeMs,
    std::uint32_t maxGeometryAgeMs = MaxEncounterSpatialObservationAgeMs)
{
    using Result = EncounterSpatialGeometryFrameValidationResult;
    if (maxFrameAgeMs >= 0x80000000u || maxGeometryAgeMs == 0u ||
        maxGeometryAgeMs > MaxEncounterSpatialObservationAgeMs)
        return Result::InvalidTimeWindow;
    if (!frame.group.IsValid() || !frame.membership.IsValid() ||
        !frame.encounter.IsValid() || !groupObservation.group.IsValid() ||
        !groupObservation.membership.IsValid() ||
        !encounterObservation.group.IsValid() ||
        !encounterObservation.membership.IsValid() ||
        !encounterObservation.encounter.IsValid())
        return Result::InvalidIdentity;
    if (frame.group != groupObservation.group ||
        frame.encounter.group != frame.group ||
        encounterObservation.group != frame.group)
        return Result::WrongGroup;
    if (frame.membership != groupObservation.membership ||
        frame.membership != encounterObservation.membership)
        return Result::StaleMembership;
    if (frame.encounter != encounterObservation.encounter)
        return Result::WrongEncounter;
    if (!frame.groupRaidEpoch.IsValid() || !frame.encounterEpoch.IsValid() ||
        !groupObservation.epoch.IsValid() || !encounterObservation.epoch.IsValid())
        return Result::InvalidEpoch;
    if (frame.groupRaidEpoch != groupObservation.epoch)
        return Result::GroupEpochMismatch;
    if (frame.encounterEpoch != encounterObservation.epoch)
        return Result::EncounterEpochMismatch;
    if (!IsValidEncounterSpatialGeometryFrameCoverage(frame.coverage))
        return Result::InvalidCoverage;
    if (!ObservationSampleIsNotOlder(nowMs, frame.sampledAtMs) ||
        !ObservationSampleIsNotOlder(frame.sampledAtMs, groupObservation.sampledAtMs) ||
        !ObservationSampleIsNotOlder(frame.sampledAtMs, encounterObservation.sampledAtMs))
        return Result::FutureFrame;
    if (static_cast<std::uint32_t>(nowMs - frame.sampledAtMs) > maxFrameAgeMs ||
        static_cast<std::uint32_t>(nowMs - groupObservation.sampledAtMs) > maxFrameAgeMs ||
        static_cast<std::uint32_t>(nowMs - encounterObservation.sampledAtMs) > maxFrameAgeMs)
        return Result::StaleFrame;
    if (frame.geometries.size() > MaxEncounterSpatialGeometries)
        return Result::TooManyGeometries;
    if (frame.coverage != EncounterSpatialGeometryFrameCoverage::Complete &&
        !frame.geometries.empty())
        return Result::InvalidCoverage;
    if (frame.coverage == EncounterSpatialGeometryFrameCoverage::Partial)
        return Result::AcceptedPartial;

    if (groupObservation.completeness != ObservationCompleteness::Complete ||
        encounterObservation.completeness != ObservationCompleteness::Complete ||
        encounterObservation.lifecycle != EncounterLifecycleState::Active)
        return Result::IncompleteObservation;
    if (ValidateEncounterObservationFrame(
            encounterObservation, frame.group, frame.membership,
            nowMs, maxFrameAgeMs) !=
        EncounterObservationValidationResult::AcceptedComplete)
        return Result::IncompleteObservation;

    for (GroupRaidObservationPartition const& groupPart : groupObservation.partitions)
    {
        EncounterObservationPartition const* encounterPart =
            FindSpatialEncounterPartition(encounterObservation, groupPart.partition);
        if (!IsSpatialSourcePartitionCurrent(
                &groupPart, encounterPart, nowMs, maxFrameAgeMs))
            return Result::InvalidSourcePartition;
    }
    if (groupObservation.partitions.size() != encounterObservation.partitions.size())
        return Result::MissingSourcePartition;

    for (std::size_t i = 0; i < frame.geometries.size(); ++i)
    {
        EncounterSpatialGeometry const& geometry = frame.geometries[i];
        if (!geometry.IsValid()) return Result::InvalidGeometry;
        if (geometry.encounter != frame.encounter) return Result::GeometryWrongEncounter;
        if (!geometry.IsFreshAt(nowMs, maxGeometryAgeMs)) return Result::StaleGeometry;
        if (!ObservationSampleIsNotOlder(frame.sampledAtMs, geometry.observedAtMs))
            return Result::GeometryAfterFrame;

        GroupRaidObservationPartition const* groupPart =
            FindSpatialGroupPartition(groupObservation, geometry.sourcePartition);
        EncounterObservationPartition const* encounterPart =
            FindSpatialEncounterPartition(encounterObservation, geometry.sourcePartition);
        if (!IsSpatialSourcePartitionCurrent(
                groupPart, encounterPart, nowMs, maxFrameAgeMs))
            return Result::MissingSourcePartition;

        ObservationEpoch expectedEpoch;
        std::uint32_t sourceSampledAtMs = 0;
        if (geometry.sourceEpochDomain == EncounterSpatialEpochDomain::EncounterMapPartition)
        {
            expectedEpoch = encounterPart->epoch;
            sourceSampledAtMs = encounterPart->sampledAtMs;
        }
        else if (geometry.sourceEpochDomain ==
                 EncounterSpatialEpochDomain::GroupRaidMapMemberPartition)
        {
            expectedEpoch = groupPart->epoch;
            sourceSampledAtMs = groupPart->sampledAtMs;
        }
        else return Result::SourceEpochMismatch;

        if (geometry.sourceEpoch != expectedEpoch)
            return Result::SourceEpochMismatch;
        if (!ObservationSampleIsNotOlder(geometry.observedAtMs, sourceSampledAtMs))
            return Result::GeometryBeforeSource;
        for (std::size_t j = 0; j < i; ++j)
            if (frame.geometries[j].geometryId == geometry.geometryId &&
                frame.geometries[j].sourcePartition == geometry.sourcePartition)
                return Result::DuplicateGeometry;
    }

    return frame.coverage == EncounterSpatialGeometryFrameCoverage::NotConfigured
        ? Result::AcceptedNotConfigured : Result::AcceptedComplete;
}

inline bool IsAcceptedEncounterSpatialGeometryFrame(
    EncounterSpatialGeometryFrameValidationResult result)
{
    return result == EncounterSpatialGeometryFrameValidationResult::AcceptedNotConfigured ||
        result == EncounterSpatialGeometryFrameValidationResult::AcceptedPartial ||
        result == EncounterSpatialGeometryFrameValidationResult::AcceptedComplete;
}

} } // namespace PartyBotEngine::GroupRaid
#endif
