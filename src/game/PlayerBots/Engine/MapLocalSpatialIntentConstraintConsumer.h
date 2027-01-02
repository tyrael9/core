#ifndef MANGOS_PARTYBOT_MAP_LOCAL_SPATIAL_INTENT_CONSTRAINT_CONSUMER_H
#define MANGOS_PARTYBOT_MAP_LOCAL_SPATIAL_INTENT_CONSTRAINT_CONSUMER_H

#include "EncounterObservationStore.h"
#include "EncounterSpatialGeometryFrameStore.h"
#include "EncounterSpatialPositionRelationFrameStore.h"
#include "EncounterSpatialIntentFrameStore.h"
#include "EncounterSpatialIntentConstraintCompiler.h"
#include "HardActionConstraintSetMerge.h"
#include "PartyCoordinatorEncounterView.h"

namespace PartyBotEngine
{
namespace GroupRaid
{

// The shared decision/constraint consumer for one owning Map shard. Its inputs
// are detached values and the exact live Map lifetime token captured by Host;
// it deliberately has no Map/Player/Core dependencies, allowing the same
// contract to be exercised by the World->Map integration fixture.
inline bool BuildCurrentMapLocalSpatialConstraintSet(
    PartySnapshot const& snapshot,
    MapPartitionIdentity const& localPartition,
    Guid actorGuid,
    PartyCoordinatorEncounterView const& expectedEncounter,
    std::uint32_t nowMs,
    HardActionConstraintSet& output)
{
    output = HardActionConstraintSet();
    if (!expectedEncounter.active && !expectedEncounter.encounterId)
        return true;

    auto failClosed = [&snapshot, &output]() -> bool
    {
        // Missing/stale geometry or intent evidence is incomplete only
        // for spatial movement, not unrelated action channels.
        SetMovementScopedPartialHardActionConstraintSet(snapshot.epoch, output);
        return false;
    };

    if (!snapshot.epoch || !localPartition.IsValid() || !actorGuid ||
        !snapshot.groupIdentity.IsValid() ||
        snapshot.groupId != snapshot.groupIdentity.coreGroupId ||
        snapshot.mapId != localPartition.mapId ||
        snapshot.instanceId != localPartition.instanceId ||
        !expectedEncounter.active || !expectedEncounter.encounterId ||
        expectedEncounter.groupId != snapshot.groupId ||
        expectedEncounter.mapId != localPartition.mapId ||
        expectedEncounter.instanceId != localPartition.instanceId)
        return failClosed();

    // Determine whether spatial encounter semantics exist before requiring
    // a complete Group/Raid observation. Ordinary local combat can have a
    // valid Coordinator shard without any current Group/Raid source frame.
    EncounterObservationFrame encounter;
    EncounterObservationLookupResult const encounterLookup =
        LookupCurrentEncounterSession(
            snapshot.groupIdentity, nowMs,
            MaxEncounterSpatialFrameAgeMs, encounter);

    // The Group-wide registry is the authority for whether a spatial
    // Encounter exists at all. Ordinary local PartyCoordinator combat may
    // have no corresponding Group-wide instance encounter; do not freeze its
    // movement just because there is no spatial session to consume.
    if (encounterLookup ==
        EncounterObservationLookupResult::NoActiveEncounter)
        return true;

    // Once a Group-wide spatial session is known Active, missing, expired,
    // membership-mismatched or otherwise unavailable observation is not
    // equivalent to absence and must fail closed for Movement.
    if (encounterLookup != EncounterObservationLookupResult::Current)
        return failClosed();

    // A current active Group-wide session is known. Only now require the
    // owning Bot snapshot to carry the matching complete Group/Raid evidence
    // needed to validate the spatial frames and compile actor-local rules.
    if (!snapshot.hasGroupRaidObservation)
        return failClosed();

    GroupRaidObservation const& group = snapshot.groupRaidObservation;
    if (group.group != snapshot.groupIdentity ||
        !group.membership.IsValid() || !group.epoch.IsValid() ||
        encounter.membership != group.membership)
        return failClosed();

    GroupRaidObservationPartition const* partition =
        FindSpatialGroupPartition(group, localPartition);
    GroupRaidObservationMember const* actor =
        FindSpatialRosterMember(group, actorGuid);
    if (!partition || !actor || actor->partition != localPartition)
        return failClosed();

    if (IsAuthoritativelyInactiveSpatialEncounter(encounter.lifecycle))
        return true;

    if (encounter.lifecycle != EncounterLifecycleState::Active ||
        encounter.encounter.group != snapshot.groupIdentity ||
        !encounter.epoch.IsValid())
        return failClosed();

    EncounterSpatialGeometryFrame geometry;
    if (!EncounterSpatialGeometryFrameStore::Instance().CopyCurrent(
            snapshot.groupIdentity, group.membership, encounter.encounter,
            group.epoch, encounter.epoch, nowMs,
            MaxEncounterSpatialFrameAgeMs, geometry))
        return failClosed();

    EncounterSpatialPositionRelationFrame relations;
    if (!EncounterSpatialPositionRelationFrameStore::Instance().CopyCurrent(
            snapshot.groupIdentity, group.membership, encounter.encounter,
            group.epoch, encounter.epoch, geometry.sampledAtMs, nowMs,
            MaxEncounterSpatialFrameAgeMs, relations))
        return failClosed();

    EncounterSpatialIntentFrame intents;
    if (!EncounterSpatialIntentFrameStore::Instance().CopyCurrent(
            snapshot.groupIdentity, group.membership, encounter.encounter,
            group.epoch, encounter.epoch, geometry.sampledAtMs,
            relations.sampledAtMs, nowMs,
            MaxEncounterSpatialFrameAgeMs, intents))
        return failClosed();

    EncounterSpatialConstraintBuildResult const built =
        BuildMapLocalSpatialHardActionConstraints(
            snapshot, encounter, geometry, relations, intents, nowMs,
            output, expectedEncounter.encounterId);
    if ((built != EncounterSpatialConstraintBuildResult::BuiltNotConfigured &&
         built != EncounterSpatialConstraintBuildResult::BuiltPartial &&
         built != EncounterSpatialConstraintBuildResult::BuiltComplete) ||
        !output.IsValidForSnapshot(snapshot.epoch))
        return failClosed();
    return true;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
