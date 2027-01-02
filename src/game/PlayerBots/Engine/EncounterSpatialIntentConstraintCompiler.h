#ifndef MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_INTENT_CONSTRAINT_COMPILER_H
#define MANGOS_PARTYBOT_ENCOUNTER_SPATIAL_INTENT_CONSTRAINT_COMPILER_H
#include "EncounterSpatialPositionRelationFrame.h"
#include "PartySnapshot.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine { namespace GroupRaid {

// A shape has no tactical meaning by itself. Providers must explicitly emit
// one of these supported semantics before geometry can become a hard rule.
enum class EncounterSpatialIntentKind : std::uint8_t
{ StayWithinCircle = 0, AvoidCircle };
enum class EncounterSpatialIntentCoverage : std::uint8_t
{ NotConfigured = 0, Partial, Complete };

inline bool IsValidEncounterSpatialIntentKind(EncounterSpatialIntentKind kind)
{
    return kind == EncounterSpatialIntentKind::StayWithinCircle ||
        kind == EncounterSpatialIntentKind::AvoidCircle;
}
inline bool IsValidEncounterSpatialIntentCoverage(EncounterSpatialIntentCoverage value)
{
    return value == EncounterSpatialIntentCoverage::NotConfigured ||
        value == EncounterSpatialIntentCoverage::Partial ||
        value == EncounterSpatialIntentCoverage::Complete;
}

static std::size_t const MaxEncounterSpatialIntentsPerGroup = 128u;
static std::uint32_t const MaxEncounterSpatialIntentSourceAgeMs = 5000u;

struct EncounterSpatialIntent
{
    EncounterIdentity encounter;
    std::uint32_t intentId = 0;
    std::uint64_t generation = 0;
    std::uint64_t actorGuid = 0;
    MemberBindingGeneration actorBinding;
    MapPartitionIdentity sourcePartition;
    std::uint32_t geometryId = 0;
    std::uint32_t geometryGeneration = 0;
    EncounterSpatialIntentKind kind = EncounterSpatialIntentKind::StayWithinCircle;
    std::uint32_t observedAtMs = 0;
    std::uint32_t validFromMs = 0;
    std::uint32_t validUntilMs = 0;

    bool IsValid() const
    {
        std::uint32_t const duration = validUntilMs - validFromMs;
        return encounter.IsValid() && intentId && generation && actorGuid &&
            actorBinding.IsValid() && sourcePartition.IsValid() &&
            geometryId && geometryGeneration &&
            IsValidEncounterSpatialIntentKind(kind) &&
            duration != 0u && duration < 0x80000000u;
    }
};

struct EncounterSpatialIntentFrame
{
    GroupIdentity group;
    MembershipGeneration membership;
    EncounterIdentity encounter;
    ObservationEpoch groupRaidEpoch;
    ObservationEpoch encounterEpoch;
    std::uint32_t geometryFrameSampledAtMs = 0;
    std::uint32_t positionRelationFrameSampledAtMs = 0;
    std::uint32_t sampledAtMs = 0;
    EncounterSpatialIntentCoverage coverage =
        EncounterSpatialIntentCoverage::NotConfigured;
    std::vector<EncounterSpatialIntent> intents;
    // Empty + Partial means the Provider cannot isolate its incomplete scope.
    std::vector<std::uint64_t> incompleteActorGuids;
};

enum class EncounterSpatialIntentValidationResult : std::uint8_t
{
    AcceptedNotConfigured, AcceptedPartial, AcceptedComplete,
    InvalidIdentity, WrongGroup, StaleMembership, WrongEncounter,
    WrongSourceEpoch, WrongGeometryFrame, WrongRelationFrame, InvalidCoverage,
    InvalidTimeWindow, FutureFrame, StaleFrame, InvalidIntent, UnknownActor,
    StaleActorBinding, MissingGeometry, WrongMapLifetime,
    GeometryWindowMismatch, MissingPositionRelation,
    UnresolvedPositionRelation, DuplicateIntent, TooManyIntents,
    ConflictingIntent
};

inline EncounterSpatialPositionRelation const* FindEncounterSpatialRelation(
    EncounterSpatialPositionRelationFrame const& frame,
    std::uint64_t actorGuid, std::uint32_t geometryId,
    std::uint32_t geometryGeneration, MapPartitionIdentity const& partition)
{
    for (EncounterSpatialPositionRelation const& row : frame.relations)
        if (row.actorGuid == actorGuid && row.geometryId == geometryId &&
            row.geometryGeneration == geometryGeneration &&
            row.sourcePartition == partition)
            return &row;
    return nullptr;
}

inline bool AddSpatialIntentIncompleteActor(
    std::vector<std::uint64_t>& actors, std::uint64_t actorGuid)
{
    if (!actorGuid) return false;
    if (std::find(actors.begin(), actors.end(), actorGuid) != actors.end())
        return true;
    if (actors.size() >= MaxGroupRaidMembers) return false;
    actors.push_back(actorGuid);
    return true;
}

inline bool IsTimeWithinSpatialGeometryWindow(
    EncounterSpatialGeometry const& geometry,
    EncounterSpatialIntent const& intent)
{
    std::uint32_t const geometryDuration =
        geometry.validUntilMs - geometry.validFromMs;
    std::uint32_t const intentStart =
        intent.validFromMs - geometry.validFromMs;
    std::uint32_t const intentEnd =
        intent.validUntilMs - geometry.validFromMs;
    return geometryDuration != 0u && geometryDuration < 0x80000000u &&
        intentStart < intentEnd && intentEnd <= geometryDuration;
}

inline EncounterSpatialIntentValidationResult ValidateEncounterSpatialIntentFrame(
    EncounterSpatialIntentFrame const& frame,
    GroupRaidObservation const& group, EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations,
    std::uint32_t nowMs, std::uint32_t maxFrameAgeMs = MaxEncounterSpatialFrameAgeMs,
    std::uint32_t maxIntentAgeMs = MaxEncounterSpatialIntentSourceAgeMs)
{
    using Result = EncounterSpatialIntentValidationResult;
    if (maxFrameAgeMs >= 0x80000000u || !maxIntentAgeMs ||
        maxIntentAgeMs > MaxEncounterSpatialIntentSourceAgeMs)
        return Result::InvalidTimeWindow;
    if (!frame.group.IsValid() || !frame.membership.IsValid() ||
        !frame.encounter.IsValid() || !frame.groupRaidEpoch.IsValid() ||
        !frame.encounterEpoch.IsValid() || !group.group.IsValid() ||
        !group.membership.IsValid() || !encounter.encounter.IsValid())
        return Result::InvalidIdentity;
    if (frame.group != group.group || frame.group != encounter.group ||
        frame.encounter.group != frame.group)
        return Result::WrongGroup;
    if (frame.membership != group.membership ||
        frame.membership != encounter.membership)
        return Result::StaleMembership;
    if (frame.encounter != encounter.encounter)
        return Result::WrongEncounter;
    if (frame.groupRaidEpoch != group.epoch ||
        frame.encounterEpoch != encounter.epoch)
        return Result::WrongSourceEpoch;
    if (frame.geometryFrameSampledAtMs != geometry.sampledAtMs ||
        geometry.group != frame.group || geometry.membership != frame.membership ||
        geometry.encounter != frame.encounter ||
        geometry.groupRaidEpoch != frame.groupRaidEpoch ||
        geometry.encounterEpoch != frame.encounterEpoch)
        return Result::WrongGeometryFrame;
    if (frame.positionRelationFrameSampledAtMs != relations.sampledAtMs ||
        relations.group != frame.group || relations.membership != frame.membership ||
        relations.encounter != frame.encounter ||
        relations.groupRaidEpoch != frame.groupRaidEpoch ||
        relations.encounterEpoch != frame.encounterEpoch ||
        relations.geometryFrameSampledAtMs != geometry.sampledAtMs)
        return Result::WrongRelationFrame;
    if (!IsValidEncounterSpatialIntentCoverage(frame.coverage))
        return Result::InvalidCoverage;
    if (!ObservationSampleIsNotOlder(nowMs, frame.sampledAtMs) ||
        !ObservationSampleIsNotOlder(frame.sampledAtMs, geometry.sampledAtMs) ||
        !ObservationSampleIsNotOlder(frame.sampledAtMs, relations.sampledAtMs))
        return Result::FutureFrame;
    if (static_cast<std::uint32_t>(nowMs - frame.sampledAtMs) > maxFrameAgeMs ||
        static_cast<std::uint32_t>(nowMs - geometry.sampledAtMs) > maxFrameAgeMs ||
        static_cast<std::uint32_t>(nowMs - relations.sampledAtMs) > maxFrameAgeMs)
        return Result::StaleFrame;
    if (frame.intents.size() > MaxEncounterSpatialIntentsPerGroup ||
        frame.incompleteActorGuids.size() > MaxGroupRaidMembers)
        return Result::TooManyIntents;
    if (frame.coverage == EncounterSpatialIntentCoverage::NotConfigured &&
        (!frame.intents.empty() || !frame.incompleteActorGuids.empty()))
        return Result::InvalidCoverage;
    if (frame.coverage == EncounterSpatialIntentCoverage::Complete &&
        !frame.incompleteActorGuids.empty())
        return Result::InvalidCoverage;

    EncounterSpatialGeometryFrameValidationResult const geometryStatus =
        ValidateEncounterSpatialGeometryFrame(
            geometry, group, encounter, nowMs, maxFrameAgeMs);
    if (!IsAcceptedEncounterSpatialGeometryFrame(geometryStatus))
        return Result::WrongGeometryFrame;
    if (!ValidateEncounterSpatialPositionRelationFrame(
            relations, group, encounter, geometry, nowMs, maxFrameAgeMs))
        return Result::WrongRelationFrame;

    // Complete intent coverage is an authoritative statement that every
    // configured Provider had enough source evidence to decide. A Complete
    // empty frame must never hide Partial/NotConfigured geometry or positions.
    if (frame.coverage == EncounterSpatialIntentCoverage::Complete &&
        (group.completeness != ObservationCompleteness::Complete ||
         encounter.completeness != ObservationCompleteness::Complete ||
         geometry.coverage != EncounterSpatialGeometryFrameCoverage::Complete ||
         relations.coverage != EncounterSpatialPositionRelationCoverage::Complete))
        return Result::InvalidCoverage;

    for (std::size_t i = 0; i < frame.incompleteActorGuids.size(); ++i)
    {
        std::uint64_t const actor = frame.incompleteActorGuids[i];
        if (!actor || !FindSpatialRosterMember(group, actor))
            return Result::UnknownActor;
        for (std::size_t j = 0; j < i; ++j)
            if (frame.incompleteActorGuids[j] == actor)
                return Result::InvalidCoverage;
    }
    if (frame.coverage == EncounterSpatialIntentCoverage::NotConfigured)
        return Result::AcceptedNotConfigured;
    if (frame.coverage == EncounterSpatialIntentCoverage::Partial &&
        frame.intents.empty())
        return Result::AcceptedPartial;

    for (std::size_t i = 0; i < frame.intents.size(); ++i)
    {
        EncounterSpatialIntent const& intent = frame.intents[i];
        if (!intent.IsValid() || intent.encounter != frame.encounter ||
            !ObservationSampleIsNotOlder(frame.sampledAtMs, intent.observedAtMs) ||
            !ObservationSampleIsNotOlder(nowMs, intent.observedAtMs) ||
            static_cast<std::uint32_t>(nowMs - intent.observedAtMs) > maxIntentAgeMs ||
            !ObservationSampleIsNotOlder(nowMs, intent.validFromMs) ||
            !ObservationSampleIsNotOlder(intent.validUntilMs, nowMs))
            return Result::InvalidIntent;

        GroupRaidObservationMember const* member =
            FindSpatialRosterMember(group, intent.actorGuid);
        if (!member) return Result::UnknownActor;
        if (member->partition != intent.sourcePartition)
            return Result::WrongMapLifetime;
        if (!member->hasMapObservation ||
            !member->mapObservation.bindingGeneration.IsValid() ||
            member->mapObservation.bindingGeneration != intent.actorBinding)
            return Result::StaleActorBinding;

        EncounterSpatialGeometry const* geometryRow = FindSpatialGeometry(
            geometry, intent.geometryId, intent.geometryGeneration,
            intent.sourcePartition);
        if (!geometryRow) return Result::MissingGeometry;
        if (geometryRow->encounter != frame.encounter || !geometryRow->IsValid())
            return Result::MissingGeometry;
        if (!IsTimeWithinSpatialGeometryWindow(*geometryRow, intent))
            return Result::GeometryWindowMismatch;
        if (!geometryRow->IsFreshAt(nowMs, MaxEncounterSpatialObservationAgeMs) ||
            !geometryRow->IsActiveAt(nowMs))
            return Result::StaleFrame;

        EncounterSpatialPositionRelation const* relation =
            FindEncounterSpatialRelation(
                relations, intent.actorGuid, intent.geometryId,
                intent.geometryGeneration, intent.sourcePartition);
        if (!relation) return Result::MissingPositionRelation;
        if (!IsResolvedEncounterSpatialPointRelation(relation->relation))
        {
            bool const actorRelationIsExplicitlyPartial =
                relations.coverage == EncounterSpatialPositionRelationCoverage::Partial &&
                std::find(relations.incompleteActorGuids.begin(),
                          relations.incompleteActorGuids.end(),
                          intent.actorGuid) != relations.incompleteActorGuids.end();
            if (!actorRelationIsExplicitlyPartial)
                return Result::UnresolvedPositionRelation;
        }

        for (std::size_t j = 0; j < i; ++j)
        {
            EncounterSpatialIntent const& previous = frame.intents[j];
            if (previous.intentId == intent.intentId &&
                previous.generation == intent.generation)
                return Result::DuplicateIntent;
            bool const sameActorGeometry =
                previous.actorGuid == intent.actorGuid &&
                previous.geometryId == intent.geometryId &&
                previous.geometryGeneration == intent.geometryGeneration &&
                previous.sourcePartition == intent.sourcePartition;
            if (sameActorGeometry)
                return previous.kind == intent.kind
                    ? Result::DuplicateIntent : Result::ConflictingIntent;
        }
    }
    return frame.coverage == EncounterSpatialIntentCoverage::Partial
        ? Result::AcceptedPartial : Result::AcceptedComplete;
}

// A fresh current Group-wide frame that authoritatively ended an
// Encounter means no spatial encounter constraints should be applied.
// Unknown/missing/stale observations are not inactive and remain fail-closed.
inline bool IsAuthoritativelyInactiveSpatialEncounter(
    EncounterLifecycleState lifecycle)
{
    return lifecycle == EncounterLifecycleState::Inactive ||
        lifecycle == EncounterLifecycleState::Ended;
}

enum class EncounterSpatialConstraintBuildResult : std::uint8_t
{
    BuiltNotConfigured, BuiltPartial, BuiltComplete,
    InvalidSnapshot, InvalidEvidence, TooManyConstraints
};

inline bool IsAcceptedEncounterSpatialIntentValidation(
    EncounterSpatialIntentValidationResult value)
{
    return value == EncounterSpatialIntentValidationResult::AcceptedNotConfigured ||
        value == EncounterSpatialIntentValidationResult::AcceptedPartial ||
        value == EncounterSpatialIntentValidationResult::AcceptedComplete;
}

inline EncounterSpatialConstraintBuildResult BuildMapLocalSpatialHardActionConstraints(
    PartySnapshot const& snapshot,
    EncounterObservationFrame const& encounter,
    EncounterSpatialGeometryFrame const& geometry,
    EncounterSpatialPositionRelationFrame const& relations,
    EncounterSpatialIntentFrame const& intents,
    std::uint32_t nowMs, HardActionConstraintSet& output,
    std::uint64_t hardActionEncounterId = 0)
{
    output = HardActionConstraintSet();
    if (!snapshot.epoch || !snapshot.groupId || !snapshot.mapId ||
        !snapshot.groupIdentity.IsValid() || !snapshot.hasGroupRaidObservation ||
        snapshot.groupId != snapshot.groupIdentity.coreGroupId ||
        snapshot.groupRaidObservation.group != snapshot.groupIdentity)
        return EncounterSpatialConstraintBuildResult::InvalidSnapshot;
    if (!ObservationSampleIsNotOlder(nowMs, snapshot.capturedAtMs) ||
        static_cast<std::uint32_t>(nowMs - snapshot.capturedAtMs) >
            MaxEncounterSpatialFrameAgeMs)
        return EncounterSpatialConstraintBuildResult::InvalidSnapshot;

    GroupRaidObservation const& group = snapshot.groupRaidObservation;
    MapPartitionIdentity localPartition;
    bool foundLocalPartition = false;
    for (GroupRaidObservationPartition const& partition : group.partitions)
    {
        if (partition.partition.mapId != snapshot.mapId ||
            partition.partition.instanceId != snapshot.instanceId)
            continue;
        if (foundLocalPartition && localPartition != partition.partition)
            return EncounterSpatialConstraintBuildResult::InvalidSnapshot;
        localPartition = partition.partition;
        foundLocalPartition = true;
    }
    if (!foundLocalPartition || !localPartition.IsValid())
        return EncounterSpatialConstraintBuildResult::InvalidSnapshot;

    EncounterSpatialIntentValidationResult const validation =
        ValidateEncounterSpatialIntentFrame(
            intents, group, encounter, geometry, relations, nowMs);
    if (!IsAcceptedEncounterSpatialIntentValidation(validation))
        return EncounterSpatialConstraintBuildResult::InvalidEvidence;
    if (validation == EncounterSpatialIntentValidationResult::AcceptedNotConfigured)
        return EncounterSpatialConstraintBuildResult::BuiltNotConfigured;

    output.snapshotEpoch = snapshot.epoch;
    bool const globalPartial =
        (validation == EncounterSpatialIntentValidationResult::AcceptedPartial &&
         intents.incompleteActorGuids.empty()) ||
        geometry.coverage != EncounterSpatialGeometryFrameCoverage::Complete ||
        (relations.coverage == EncounterSpatialPositionRelationCoverage::Partial &&
         relations.incompleteActorGuids.empty()) ||
        relations.coverage == EncounterSpatialPositionRelationCoverage::NotConfigured;

    if (!globalPartial)
    {
        for (std::uint64_t actor : intents.incompleteActorGuids)
        {
            GroupRaidObservationMember const* member =
                FindSpatialRosterMember(group, actor);
            if (member && member->partition == localPartition &&
                !AddSpatialIntentIncompleteActor(output.incompleteActorGuids, actor))
                return EncounterSpatialConstraintBuildResult::TooManyConstraints;
        }
        if (relations.coverage == EncounterSpatialPositionRelationCoverage::Partial)
            for (std::uint64_t actor : relations.incompleteActorGuids)
            {
                GroupRaidObservationMember const* member =
                    FindSpatialRosterMember(group, actor);
                if (member && member->partition == localPartition &&
                    !AddSpatialIntentIncompleteActor(output.incompleteActorGuids, actor))
                    return EncounterSpatialConstraintBuildResult::TooManyConstraints;
            }
    }

    for (EncounterSpatialIntent const& intent : intents.intents)
    {
        GroupRaidObservationMember const* member =
            FindSpatialRosterMember(group, intent.actorGuid);
        if (!member || member->partition != localPartition || globalPartial ||
            std::find(output.incompleteActorGuids.begin(),
                      output.incompleteActorGuids.end(), intent.actorGuid) !=
                output.incompleteActorGuids.end())
            continue;

        EncounterSpatialGeometry const* geometryRow = FindSpatialGeometry(
            geometry, intent.geometryId, intent.geometryGeneration,
            intent.sourcePartition);
        if (!geometryRow ||
            (geometryRow->kind != EncounterSpatialGeometryKind::Circle &&
             geometryRow->kind != EncounterSpatialGeometryKind::PointRadius))
        {
            if (!AddSpatialIntentIncompleteActor(
                    output.incompleteActorGuids, intent.actorGuid))
                return EncounterSpatialConstraintBuildResult::TooManyConstraints;
            continue;
        }

        std::uint32_t const remainingMs = intent.validUntilMs - nowMs;
        if (!remainingMs || remainingMs >= 0x80000000u)
            continue;

        HardActionConstraint constraint;
        constraint.actorGuid = intent.actorGuid;
        // Source validation uses the Group-wide EncounterIdentity. The
        // emitted hard rule is tagged with the consuming Map shard's local
        // PartyCoordinator encounter token so its evaluator can match it.
        constraint.encounterId = hardActionEncounterId
            ? hardActionEncounterId : encounter.encounter.encounterId;
        constraint.observedAtMs = nowMs;
        constraint.lifetimeMs = std::min<std::uint32_t>(
            remainingMs, MaxHardActionConstraintLifetimeMs);
        constraint.kind = intent.kind == EncounterSpatialIntentKind::StayWithinCircle
            ? HardActionConstraintKind::StayWithinRadius2D
            : HardActionConstraintKind::StayOutsideRadius2D;
        constraint.anchorX = geometryRow->origin.x;
        constraint.anchorY = geometryRow->origin.y;
        constraint.radiusYards = geometryRow->radiusYards;
        if (!constraint.IsValid())
        {
            if (!AddSpatialIntentIncompleteActor(
                    output.incompleteActorGuids, intent.actorGuid))
                return EncounterSpatialConstraintBuildResult::TooManyConstraints;
            continue;
        }
        output.constraints.push_back(constraint);
        if (output.constraints.size() > MaxHardActionConstraints)
            return EncounterSpatialConstraintBuildResult::TooManyConstraints;
    }

    std::sort(output.incompleteActorGuids.begin(),
              output.incompleteActorGuids.end());
    std::sort(output.constraints.begin(), output.constraints.end(),
        [](HardActionConstraint const& a, HardActionConstraint const& b)
        {
            if (a.actorGuid != b.actorGuid) return a.actorGuid < b.actorGuid;
            if (a.kind != b.kind)
                return static_cast<std::uint8_t>(a.kind) <
                    static_cast<std::uint8_t>(b.kind);
            if (a.anchorX != b.anchorX) return a.anchorX < b.anchorX;
            if (a.anchorY != b.anchorY) return a.anchorY < b.anchorY;
            return a.radiusYards < b.radiusYards;
        });

    output.coverage = globalPartial || !output.incompleteActorGuids.empty()
        ? HardActionConstraintCoverage::Partial
        : HardActionConstraintCoverage::Complete;
    if (output.coverage == HardActionConstraintCoverage::Partial)
        output.incompleteActionChannels =
            1u << static_cast<std::uint8_t>(ActionChannel::Movement);
    if (!output.IsValidForSnapshot(snapshot.epoch))
        return EncounterSpatialConstraintBuildResult::InvalidEvidence;
    return output.coverage == HardActionConstraintCoverage::Partial
        ? EncounterSpatialConstraintBuildResult::BuiltPartial
        : EncounterSpatialConstraintBuildResult::BuiltComplete;
}

} } // namespace PartyBotEngine::GroupRaid
#endif
