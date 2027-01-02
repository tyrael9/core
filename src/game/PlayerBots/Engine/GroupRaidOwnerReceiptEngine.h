#ifndef MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H

#include "GroupRaidAssignmentTypes.h"
#include "GroupRaidObservationTypes.h"
#include "PartySnapshot.h"

#include <cstdint>
#include <vector>

namespace PartyBotEngine {

// Pure value fence shared by Pending and InFlight owner receipt paths. This
// verifies that a copied authority row still belongs to the exact current
// Group membership, owner binding and source-observation horizon. It never
// resolves Core objects or treats absent Map facts as a terminal result.
bool IsCurrentOwnerAssignmentReceipt(
    GroupRaid::AuthorizedAssignment const& assignment,
    GroupRaid::GroupIdentity const& expectedGroup,
    GroupRaid::MembershipGeneration expectedMembership,
    Guid expectedOwnerGuid,
    GroupRaid::MemberBindingGeneration expectedOwnerBinding,
    GroupRaid::ObservationEpoch currentObservationEpoch);

// The initial receipt gate is snapshot-only. Keep it on the Engine side so
// the owning-Map Host can preserve its early fail-closed ordering without
// interpreting Group/Raid completeness or observation-epoch policy.
bool HasCompleteGroupRaidOwnerReceiptSnapshot(PartySnapshot const& snapshot);

// Detached Group/Raid identity and cursor inputs copied from the snapshot.
// The Host supplies only the identity read from the live Core Group; this
// helper neither resolves nor validates any Core object.
struct GroupRaidOwnerReceiptSnapshotIdentityEvidence
{
    bool matchesExpectedGroup = false;
    GroupRaid::MembershipGeneration membership;
    GroupRaid::ObservationEpoch observationEpoch;
};

GroupRaidOwnerReceiptSnapshotIdentityEvidence
BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
    PartySnapshot const& snapshot,
    GroupRaid::GroupIdentity const& expectedGroup);

// This adapter is the Engine-owned registry boundary for addressed owner
// receipts. Hosts supply only Group/owner identity and the current tick; no
// authority or registry handle escapes into the owning-Map host.
// Copy one uniquely addressed member row from an already-reduced value observation.
// This helper deliberately does not decide completeness, partition compatibility,
// recipient health or live Core eligibility: Pending and InFlight Heal receipts
// have different evidence gates, and those policy checks stay with their callers.
bool CopyUniqueGroupRaidObservationMember(
    GroupRaid::GroupRaidObservation const& observation,
    std::uint64_t expectedMemberGuid,
    GroupRaid::GroupRaidObservationMember& output);

// Detached evidence derived only from the published Group/Raid and Bot snapshots.
// The caller remains responsible for live Core recipient resolution, actual Group
// membership, and owning-Map Core preflight. No Core objects cross this helper.
struct OwnerHealReceiptSnapshotEvidence
{
    bool sameOwningPartition = false;
    bool supportedHealer = false;
    bool validSpellProfile = false;
    bool foundRecipientSnapshot = false;
    bool validRecipientSnapshot = false;
    bool matchingSpellProfile = false;
    bool sameHealAlreadyCasting = false;
    bool botBusy = false;
};

OwnerHealReceiptSnapshotEvidence BuildOwnerHealReceiptSnapshotEvidence(
    PartySnapshot const& snapshot,
    bool actorIsPriestClass,
    bool botSnapshotIsPriestClass,
    GroupRaid::GroupRaidObservationMember const& observedOwner,
    bool foundObservedRecipient,
    GroupRaid::GroupRaidObservationMember const& observedRecipient,
    PartyMemberSnapshot const& botSnapshot,
    GroupRaid::AuthorizedAssignment const& assignment,
    std::uint32_t actorMapId,
    std::uint32_t actorInstanceId);

// Detached AddOwnership receipt facts copied from the Map-local PartySnapshot and
// published Group/Raid owner observation. The host combines these values with
// live victim/target resolution on the owning Map; no Core object crosses here.
struct OwnerAddOwnershipSnapshotEvidence
{
    bool hostilesComplete = false;
    bool hostileFound = false;
    bool hostileAlive = false;
    bool hostileCrowdControlProtected = false;
    bool snapshotOwnerOnline = false;
    bool snapshotOwnerAlive = false;
    bool snapshotOwnerInCombat = false;
    bool snapshotOwnerVictimMatches = false;
    bool mapOwnerAlive = false;
    bool mapOwnerInCombat = false;
    bool mapOwnerVictimMatches = false;
};

OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(
    PartySnapshot const& snapshot,
    PartyMemberSnapshot const& botSnapshot,
    GroupRaid::GroupRaidObservationMember const& observedOwner,
    Guid subjectGuid);

// Copy the addressed Bot's current owner row out of a Group/Raid value
// observation. The host supplies only scalar owning-Map identity; no Core
// object crosses this boundary. Duplicate, stale or contradictory rows fail
// closed instead of selecting an arbitrary member.
bool CopyCurrentGroupRaidOwnerObservation(
    GroupRaid::GroupRaidObservation const& observation,
    GroupRaid::GroupIdentity const& expectedGroup,
    GroupRaid::MembershipGeneration expectedMembership,
    Guid expectedOwnerGuid,
    GroupRaid::MemberBindingGeneration expectedOwnerBinding,
    std::uint32_t expectedMapId,
    std::uint32_t expectedInstanceId,
    GroupRaid::GroupRaidObservationMember& output);

// Registry-backed owner receipt reads are compiled in PartyBotEngine.cpp so
// Host translation units consume only this narrow value API, not registry headers.
bool CopyCurrentGroupRaidOwnerReceiptObservations(
    GroupRaid::GroupIdentity const& identity,
    GroupRaid::MembershipGeneration expectedMembership,
    GroupRaid::ObservationEpoch expectedEpoch,
    std::uint32_t nowMs,
    GroupRaid::GroupRosterCursor& currentRoster,
    GroupRaid::GroupRaidObservation& currentObservation,
    std::uint32_t& failureStage);

bool CopyPendingGroupRaidAssignmentsForOwner(
    GroupRaid::GroupIdentity const& identity,
    std::uint64_t ownerGuid,
    GroupRaid::MemberBindingGeneration ownerBinding,
    std::uint32_t nowMs,
    std::vector<GroupRaid::AuthorizedAssignment>& output);

bool CopyInFlightGroupRaidAssignmentsForOwner(
    GroupRaid::GroupIdentity const& identity,
    std::uint64_t ownerGuid,
    GroupRaid::MemberBindingGeneration ownerBinding,
    std::uint32_t nowMs,
    std::vector<GroupRaid::AuthorizedAssignment>& output);

} // namespace PartyBotEngine

#endif
