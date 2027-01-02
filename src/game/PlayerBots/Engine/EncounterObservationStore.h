#ifndef MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_STORE_H
#define MANGOS_PARTYBOT_ENCOUNTER_OBSERVATION_STORE_H

#include "EncounterObservationReducer.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace PartyBotEngine {
namespace GroupRaid {

enum class EncounterMapPartitionPublishResult : std::uint8_t
{
    Accepted,
    InvalidPartition,
    StalePartition,
    RetiredPartition,
    StaleSampleTime,
    InvalidObservation,
    DuplicateGroup,
    StaleMembership,
    EpochExhausted
};

enum class EncounterObservationLookupResult : std::uint8_t
{
    Current,
    NoActiveEncounter,
    ActiveButUnavailable
};

// Called by the owning-Map Host after it has converted live Core objects into
// detached values. One publication atomically replaces only that Map lifetime.
EncounterMapPartitionPublishResult PublishEncounterMapPartitionObservationFrame(
    MapPartitionIdentity const& partition,
    std::uint32_t sampledAtMs,
    std::vector<EncounterMapPartitionObservation> const& observations);

// Map-object lifecycle observations are detached values received from generic
// Core Map callbacks. The registry is exact-lifetime fenced and bounded; a
// missing lifecycle event never implies that an object is absent.
bool ObserveEncounterMapObjectLifecycle(
    MapPartitionIdentity const& partition, Guid guid, std::uint32_t entry,
    EncounterSubjectKind kind, bool added,
    EncounterMapObjectRemovalKind removalKind =
        EncounterMapObjectRemovalKind::Terminal);
bool CopyEncounterMapObjectRoster(
    MapPartitionIdentity const& partition,
    std::vector<EncounterMapObjectIdentity>& objects,
    bool& truncated);
// Copies bounded, positive terminal-removal facts. Grid unloads never enter
// this ledger; a later Add for the same GUID clears its old terminal fence.
bool CopyEncounterMapObjectRemovalRoster(
    MapPartitionIdentity const& partition,
    std::vector<EncounterMapObjectIdentity>& removals,
    bool& truncated);
bool RetireEncounterMapObjectRoster(MapPartitionIdentity const& partition);

// Conservative lifecycle operations. Player removal invalidates the whole
// affected Map frame until its next successful sample; Map destruction retires
// only the exact Map lifetime and cannot erase a replacement instance.
bool MarkEncounterMapPartitionIncomplete(
    MapPartitionIdentity const& partition, std::uint32_t sampledAtMs);
bool RetireEncounterMapPartition(MapPartitionIdentity const& partition);

std::size_t CopyEncounterMapPartitionsForGroup(
    GroupIdentity const& group,
    std::vector<EncounterMapPartitionCursor>& cursors);

void BeginEncounterObservationWorldFrame();
void ProcessEncounterObservationGroupFrame(
    GroupRaidObservation const& groupObservation,
    std::uint32_t nowMs,
    std::uint32_t maxAgeMs = 5000u,
    std::uint32_t maxSkewMs = 1000u,
    std::uint32_t settleMs = 2000u);
void EndEncounterObservationWorldFrame(
    std::vector<GroupIdentity> const& activeGroups);

// Unlike CopyCurrentEncounterObservation(), this lookup preserves the
// distinction between no Group-wide spatial Encounter and a known active
// session whose current observation is missing, stale or invalid.
// Checks only whether the Group has an active Group-wide Encounter session.
// This overload is usable before a complete Group/Raid snapshot exists.
EncounterObservationLookupResult LookupCurrentEncounterSession(
    GroupIdentity const& group,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation);

EncounterObservationLookupResult LookupCurrentEncounterObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation);

bool CopyCurrentEncounterObservation(
    GroupIdentity const& group, MembershipGeneration membership,
    std::uint32_t nowMs, std::uint32_t maxAgeMs,
    EncounterObservationFrame& observation);

std::uint32_t EncounterObservationDefaultMaxSourceAgeMs();
std::uint32_t EncounterObservationDefaultMaxSampleSkewMs();
std::uint32_t EncounterObservationDefaultSettleMs();

void ClearEncounterObservationStoresForTests();

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
