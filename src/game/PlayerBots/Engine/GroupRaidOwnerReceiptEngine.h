#ifndef MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H

#include "GroupRaidAssignmentAuthority.h"
#include "PartySnapshot.h"
#include "GroupRaidObservationRegistry.h"
#include "GroupRosterRegistry.h"

namespace PartyBotEngine {

// Pure value fence shared by Pending and InFlight owner receipt paths. This
// verifies that a copied authority row still belongs to the exact current
// Group membership, owner binding and source-observation horizon. It never
// resolves Core objects or treats absent Map facts as a terminal result.
inline bool IsCurrentOwnerAssignmentReceipt(
    GroupRaid::AuthorizedAssignment const& assignment,
    GroupRaid::GroupIdentity const& expectedGroup,
    GroupRaid::MembershipGeneration expectedMembership,
    Guid expectedOwnerGuid,
    GroupRaid::MemberBindingGeneration expectedOwnerBinding,
    GroupRaid::ObservationEpoch currentObservationEpoch)
{
    GroupRaid::AssignmentRecord const& lifecycle = assignment.lifecycle;
    return expectedGroup.IsValid() && expectedMembership.IsValid() &&
        expectedOwnerGuid && expectedOwnerBinding.IsValid() &&
        currentObservationEpoch.IsValid() && assignment.slot.subjectGuid &&
        lifecycle.IsValid() && lifecycle.ownerGuid == expectedOwnerGuid &&
        lifecycle.group == expectedGroup &&
        lifecycle.membership == expectedMembership &&
        assignment.ownerBinding == expectedOwnerBinding &&
        lifecycle.sourceObservationEpoch.value <= currentObservationEpoch.value;
}

// The initial receipt gate is snapshot-only. Keep it on the Engine side so
// the owning-Map Host can preserve its early fail-closed ordering without
// interpreting Group/Raid completeness or observation-epoch policy.
inline bool HasCompleteGroupRaidOwnerReceiptSnapshot(PartySnapshot const& snapshot)
{
    return snapshot.hasCompleteGroupRoster &&
        snapshot.hasGroupRaidObservation &&
        snapshot.groupRaidObservation.completeness ==
            GroupRaid::ObservationCompleteness::Complete &&
        snapshot.groupRaidObservation.epoch.IsValid();
}

// Detached Group/Raid identity and cursor inputs copied from the snapshot.
// The Host supplies only the identity read from the live Core Group; this
// helper neither resolves nor validates any Core object.
struct GroupRaidOwnerReceiptSnapshotIdentityEvidence
{
    bool matchesExpectedGroup = false;
    GroupRaid::MembershipGeneration membership;
    GroupRaid::ObservationEpoch observationEpoch;
};

inline GroupRaidOwnerReceiptSnapshotIdentityEvidence
BuildGroupRaidOwnerReceiptSnapshotIdentityEvidence(
    PartySnapshot const& snapshot,
    GroupRaid::GroupIdentity const& expectedGroup)
{
    GroupRaidOwnerReceiptSnapshotIdentityEvidence evidence;
    if (!expectedGroup.IsValid() ||
        snapshot.groupIdentity != expectedGroup ||
        snapshot.groupRoster.group != expectedGroup ||
        snapshot.groupRaidObservation.group != expectedGroup ||
        snapshot.groupRaidObservation.membership != snapshot.groupRoster.membership)
        return evidence;

    evidence.matchesExpectedGroup = true;
    evidence.membership = snapshot.groupRoster.membership;
    evidence.observationEpoch = snapshot.groupRaidObservation.epoch;
    return evidence;
}

// This adapter is the Engine-owned registry boundary for addressed owner
// receipts. Hosts supply only Group/owner identity and the current tick; no
// authority or registry handle escapes into the owning-Map host.
// Copy one uniquely addressed member row from an already-reduced value observation.
// This helper deliberately does not decide completeness, partition compatibility,
// recipient health or live Core eligibility: Pending and InFlight Heal receipts
// have different evidence gates, and those policy checks stay with their callers.
inline bool CopyUniqueGroupRaidObservationMember(
    GroupRaid::GroupRaidObservation const& observation,
    std::uint64_t expectedMemberGuid,
    GroupRaid::GroupRaidObservationMember& output)
{
    output = GroupRaid::GroupRaidObservationMember();
    if (!expectedMemberGuid)
        return false;

    GroupRaid::GroupRaidObservationMember const* matched = nullptr;
    for (GroupRaid::GroupRaidObservationMember const& member : observation.members)
    {
        if (member.rosterMember.guid != expectedMemberGuid)
            continue;
        if (matched)
            return false;
        matched = &member;
    }

    if (!matched)
        return false;

    output = *matched;
    return true;
}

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

inline OwnerHealReceiptSnapshotEvidence BuildOwnerHealReceiptSnapshotEvidence(
    PartySnapshot const& snapshot,
    bool actorIsPriestClass,
    bool botSnapshotIsPriestClass,
    GroupRaid::GroupRaidObservationMember const& observedOwner,
    bool foundObservedRecipient,
    GroupRaid::GroupRaidObservationMember const& observedRecipient,
    PartyMemberSnapshot const& botSnapshot,
    GroupRaid::AuthorizedAssignment const& assignment,
    std::uint32_t actorMapId,
    std::uint32_t actorInstanceId)
{
    OwnerHealReceiptSnapshotEvidence evidence;

    evidence.sameOwningPartition = foundObservedRecipient &&
        observedRecipient.completeness == GroupRaid::ObservationCompleteness::Complete &&
        observedRecipient.hasMapObservation &&
        observedRecipient.partition.mapId == observedOwner.partition.mapId &&
        observedRecipient.partition.instanceId == observedOwner.partition.instanceId &&
        observedRecipient.partition.lifetimeGeneration ==
            observedOwner.partition.lifetimeGeneration &&
        observedRecipient.partition.mapId == actorMapId &&
        observedRecipient.partition.instanceId == actorInstanceId &&
        (observedRecipient.mapObservation.validFields &
            GroupRaid::MemberFieldHealthResources);

    evidence.supportedHealer = actorIsPriestClass && botSnapshotIsPriestClass &&
        botSnapshot.roleId == static_cast<std::uint8_t>(PartyRole::Healer) &&
        observedOwner.mapObservation.isHealerBot &&
        (observedOwner.mapObservation.validFields &
            GroupRaid::MemberFieldHealerIdentity) &&
        (observedOwner.mapObservation.validFields &
            GroupRaid::MemberFieldHealSpellProfiles);

    DirectHealSpellSnapshot const* uniqueProfile = nullptr;
    std::size_t matchingProfiles = 0;
    for (DirectHealSpellSnapshot const& profile : botSnapshot.directHealSpells)
        if (profile.spellId == assignment.healSpellId && profile.baseHealing &&
            profile.supportedSingleTargetDirect)
        {
            uniqueProfile = &profile;
            ++matchingProfiles;
            if (profile.manaCost == assignment.healManaCost &&
                profile.castTimeMs == assignment.healCastTimeMs &&
                assignment.healCoverageAmount <= profile.baseHealing)
                evidence.matchingSpellProfile = true;
        }

    evidence.validSpellProfile = matchingProfiles == 1u && uniqueProfile &&
        uniqueProfile->manaCost == assignment.healManaCost &&
        uniqueProfile->castTimeMs == assignment.healCastTimeMs &&
        assignment.healCoverageAmount <= uniqueProfile->baseHealing;

    PartyMemberSnapshot const* recipientSnapshot =
        snapshot.FindMember(assignment.slot.subjectGuid);
    evidence.foundRecipientSnapshot = recipientSnapshot != nullptr;
    evidence.validRecipientSnapshot = evidence.sameOwningPartition &&
        recipientSnapshot && recipientSnapshot->online && recipientSnapshot->alive &&
        recipientSnapshot->maxHealth &&
        recipientSnapshot->health < recipientSnapshot->maxHealth &&
        recipientSnapshot->mapId == actorMapId &&
        recipientSnapshot->instanceId == actorInstanceId;

    evidence.sameHealAlreadyCasting =
        botSnapshot.currentSpellId == assignment.healSpellId &&
        botSnapshot.currentSpellTargetGuid == assignment.slot.subjectGuid;
    evidence.botBusy = botSnapshot.currentSpellId != 0;
    return evidence;
}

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

inline OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(
    PartySnapshot const& snapshot,
    PartyMemberSnapshot const& botSnapshot,
    GroupRaid::GroupRaidObservationMember const& observedOwner,
    Guid subjectGuid)
{
    OwnerAddOwnershipSnapshotEvidence evidence;
    evidence.hostilesComplete = snapshot.hostilesComplete;
    HostileSnapshot const* hostile = subjectGuid
        ? snapshot.FindHostile(subjectGuid) : nullptr;
    evidence.hostileFound = hostile != nullptr;
    evidence.hostileAlive = hostile && hostile->alive;
    evidence.hostileCrowdControlProtected =
        hostile && hostile->crowdControlProtected;
    evidence.snapshotOwnerOnline = botSnapshot.online;
    evidence.snapshotOwnerAlive = botSnapshot.alive;
    evidence.snapshotOwnerInCombat = botSnapshot.inCombat;
    evidence.snapshotOwnerVictimMatches =
        subjectGuid && botSnapshot.victimGuid == subjectGuid;
    evidence.mapOwnerAlive = observedOwner.mapObservation.alive;
    evidence.mapOwnerInCombat = observedOwner.mapObservation.inCombat;
    evidence.mapOwnerVictimMatches =
        subjectGuid && observedOwner.mapObservation.victimGuid == subjectGuid;
    return evidence;
}

// Copy the addressed Bot's current owner row out of a Group/Raid value
// observation. The host supplies only scalar owning-Map identity; no Core
// object crosses this boundary. Duplicate, stale or contradictory rows fail
// closed instead of selecting an arbitrary member.
inline bool CopyCurrentGroupRaidOwnerObservation(
    GroupRaid::GroupRaidObservation const& observation,
    GroupRaid::GroupIdentity const& expectedGroup,
    GroupRaid::MembershipGeneration expectedMembership,
    Guid expectedOwnerGuid,
    GroupRaid::MemberBindingGeneration expectedOwnerBinding,
    std::uint32_t expectedMapId,
    std::uint32_t expectedInstanceId,
    GroupRaid::GroupRaidObservationMember& output)
{
    output = GroupRaid::GroupRaidObservationMember();

    if (!expectedGroup.IsValid() || !expectedMembership.IsValid() ||
        !expectedOwnerGuid || !expectedOwnerBinding.IsValid() ||
        observation.completeness != GroupRaid::ObservationCompleteness::Complete ||
        !observation.epoch.IsValid() ||
        observation.group != expectedGroup ||
        observation.membership != expectedMembership)
        return false;

    GroupRaid::GroupRaidObservationMember const* matched = nullptr;
    for (GroupRaid::GroupRaidObservationMember const& member : observation.members)
    {
        if (member.rosterMember.guid != expectedOwnerGuid)
            continue;
        if (matched)
            return false;
        matched = &member;
    }

    if (!matched ||
        matched->rosterMember.participantKind != GroupRaid::GroupParticipantKind::Bot ||
        !matched->hasMapObservation ||
        matched->mapObservation.bindingGeneration != expectedOwnerBinding ||
        matched->partition.mapId != expectedMapId ||
        matched->partition.instanceId != expectedInstanceId)
        return false;

    output = *matched;
    return true;
}

inline bool CopyCurrentGroupRaidOwnerReceiptObservations(
    GroupRaid::GroupIdentity const& identity,
    GroupRaid::MembershipGeneration expectedMembership,
    GroupRaid::ObservationEpoch expectedEpoch,
    std::uint32_t nowMs,
    GroupRaid::GroupRosterCursor& currentRoster,
    GroupRaid::GroupRaidObservation& currentObservation,
    std::uint32_t& failureStage)
{
    if (!GroupRosterRegistry::Instance().CopyCurrentComplete(
            identity, currentRoster) ||
        currentRoster.membership != expectedMembership)
    {
        failureStage = 4u;
        return false;
    }

    if (!GroupRaidObservationRegistry::Instance().CopyCurrent(
            identity, currentRoster.membership, nowMs,
            GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
            currentObservation) ||
        currentObservation.completeness !=
            GroupRaid::ObservationCompleteness::Complete ||
        currentObservation.epoch != expectedEpoch)
    {
        failureStage = 5u;
        return false;
    }

    failureStage = 6u;
    return true;
}

inline bool CopyPendingGroupRaidAssignmentsForOwner(
    GroupRaid::GroupIdentity const& identity,
    std::uint64_t ownerGuid,
    GroupRaid::MemberBindingGeneration ownerBinding,
    std::uint32_t nowMs,
    std::vector<GroupRaid::AuthorizedAssignment>& output)
{
    std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> const authority =
        GroupRaid::GroupRaidAssignmentAuthorityRegistry::Instance().GetExisting(identity);
    return authority && authority->CopyPendingAssignmentsForOwner(
        ownerGuid, ownerBinding, nowMs, output);
}

inline bool CopyInFlightGroupRaidAssignmentsForOwner(
    GroupRaid::GroupIdentity const& identity,
    std::uint64_t ownerGuid,
    GroupRaid::MemberBindingGeneration ownerBinding,
    std::uint32_t nowMs,
    std::vector<GroupRaid::AuthorizedAssignment>& output)
{
    std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> const authority =
        GroupRaid::GroupRaidAssignmentAuthorityRegistry::Instance().GetExisting(identity);
    return authority && authority->CopyInFlightAssignmentsForOwner(
        ownerGuid, ownerBinding, nowMs, output);
}

} // namespace PartyBotEngine

#endif
