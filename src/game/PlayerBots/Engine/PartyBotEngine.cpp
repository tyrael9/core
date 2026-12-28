#include "PartyBotEngine.h"
#include "PartyCoordinator.h"
#include "PartyCoordinatorCommandAccess.h"
#include "PartySnapshot.h"
#include "PartySnapshotGroupObservation.h"
#include "GroupRosterRegistry.h"
#include "GroupRaidObservationRegistry.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRaidOwnerReceiptEngine.h"
#include "ThreatBudgetPolicy.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <limits>
#include <utility>
namespace PartyBotEngine {

bool IsCurrentOwnerAssignmentReceipt(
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

bool HasCompleteGroupRaidOwnerReceiptSnapshot(PartySnapshot const& snapshot)
{
    return snapshot.hasCompleteGroupRoster &&
        snapshot.hasGroupRaidObservation &&
        snapshot.groupRaidObservation.completeness ==
            GroupRaid::ObservationCompleteness::Complete &&
        snapshot.groupRaidObservation.epoch.IsValid();
}

GroupRaidOwnerReceiptSnapshotIdentityEvidence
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

bool CopyUniqueGroupRaidObservationMember(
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

OwnerAddOwnershipSnapshotEvidence BuildOwnerAddOwnershipSnapshotEvidence(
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

bool CopyCurrentGroupRaidOwnerObservation(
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

namespace {
std::shared_ptr<PartyCoordinator> ResolvePartyCoordinatorForIncarnation(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId)
{
    if (!expectedIncarnationId || !groupId)
        return std::shared_ptr<PartyCoordinator>();
    std::shared_ptr<PartyCoordinator> coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        coordinator->GetIncarnationId() != expectedIncarnationId)
        return std::shared_ptr<PartyCoordinator>();
    return coordinator;
}
bool SameGroupRosterProjection(
    GroupRaid::GroupRosterCursor const& left,
    GroupRaid::GroupRosterCursor const& right)
{
    if (left.group != right.group ||
        left.membership != right.membership ||
        left.rosterType != right.rosterType ||
        left.completeness != right.completeness ||
        left.hasCompleteRoster != right.hasCompleteRoster ||
        left.members.size() != right.members.size())
        return false;

    for (std::size_t i = 0; i < left.members.size(); ++i)
    {
        GroupRaid::GroupRosterMember const& a = left.members[i];
        GroupRaid::GroupRosterMember const& b = right.members[i];
        if (a.guid != b.guid || a.name != b.name ||
            a.subgroup != b.subgroup || a.assistant != b.assistant ||
            a.participantKind != b.participantKind ||
            a.participantProvenance != b.participantProvenance)
            return false;
    }
    return true;
}
}

// Registry-backed receipt reads live in this compiled Engine translation unit.
// The Host receives copied value rows and never needs registry implementation headers.
bool CopyCurrentGroupRaidOwnerReceiptObservations(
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

bool CopyPendingGroupRaidAssignmentsForOwner(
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

bool CopyInFlightGroupRaidAssignmentsForOwner(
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

PartyCoordinatorCommandAccess::PartyCoordinatorCommandAccess(
    PartyCoordinator& legacyFixtureCoordinator,
    PartyCoordinatorShardIdentity shardIdentity)
    : m_legacyFixtureCoordinator(&legacyFixtureCoordinator),
      m_shardIdentity(shardIdentity)
{
}

PartyCoordinatorCommandAccess::PartyCoordinatorCommandAccess(
    PartyCoordinatorShardIdentity shardIdentity)
    : m_shardIdentity(shardIdentity)
{
}

PartyCoordinator* PartyCoordinatorCommandAccess::Resolve(
    std::shared_ptr<PartyCoordinator>& resolvedShard) const
{
    if (m_legacyFixtureCoordinator)
        return m_legacyFixtureCoordinator;
    if (!m_shardIdentity.IsValid())
        return nullptr;
    resolvedShard = ResolvePartyCoordinatorForIncarnation(
        m_shardIdentity.incarnationId, m_shardIdentity.groupId,
        m_shardIdentity.mapId, m_shardIdentity.instanceId);
    return resolvedShard.get();
}

bool PartyCoordinatorCommandAccess::TryReserve(
    Reservation const& reservation, std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->TryReserve(reservation, nowMs);
}

bool PartyCoordinatorCommandAccess::HasReservation(
    ReservationType type, Guid targetGuid, Guid exceptOwner,
    std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    // An unavailable shard must not make a duplicate resurrection/CC look safe.
    return coordinator ? coordinator->HasReservation(
        type, targetGuid, exceptOwner, nowMs) : true;
}

std::uint32_t PartyCoordinatorCommandAccess::GetReservedAmount(
    ReservationType type, Guid targetGuid, Guid exceptOwner,
    std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    // Saturating reservation evidence blocks a Heal when the shard is stale.
    return coordinator ? coordinator->GetReservedAmount(
        type, targetGuid, exceptOwner, nowMs)
        : std::numeric_limits<std::uint32_t>::max();
}

bool PartyCoordinatorCommandAccess::ReleaseReservation(
    ReservationType type, Guid targetGuid, Guid ownerGuid) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->ReleaseReservation(
        type, targetGuid, ownerGuid);
}

bool PartyCoordinatorCommandAccess::ReleaseReservation(
    ReservationType type, Guid targetGuid, Guid ownerGuid,
    ActionId actionId, std::uint32_t spellId) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->ReleaseReservation(
        type, targetGuid, ownerGuid, actionId, spellId);
}

bool PartyCoordinatorCommandAccess::IsHostileAssignmentCurrent(
    Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
    PartySnapshot const& snapshot, std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->IsHostileAssignmentCurrent(
        hostileGuid, ownerGuid, leaseId, snapshot, nowMs);
}

bool PartyCoordinatorCommandAccess::RenewHostileAssignment(
    Guid hostileGuid, Guid ownerGuid, std::uint64_t leaseId,
    PartySnapshot const& snapshot, std::uint32_t expiresAtMs,
    std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->RenewHostileAssignment(
        hostileGuid, ownerGuid, leaseId, snapshot, expiresAtMs, nowMs);
}

bool PartyCoordinatorCommandAccess::ReconcileHostileAssignments(
    PartySnapshot const& snapshot, std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->ReconcileHostileAssignments(snapshot, nowMs);
}

std::uint8_t PartyCoordinatorCommandAccess::GetFormationSlot(Guid botGuid) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator ? coordinator->GetFormationSlot(botGuid) : 0u;
}

float PartyCoordinatorCommandAccess::GetReservedThreatImpact(
    Guid hostileGuid, Guid threatOwnerGuid,
    ThreatActionId exceptActionId, std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator ? coordinator->GetReservedThreatImpact(
        hostileGuid, threatOwnerGuid, exceptActionId, nowMs)
        : std::numeric_limits<float>::infinity();
}

void PartyCoordinatorCommandAccess::InvalidateSnapshot() const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    if (coordinator)
        coordinator->InvalidateSnapshot();
}
EncounterTraceAdmission PartyCoordinatorCommandAccess::TryAdmitEncounterTraceEvent(
    std::uint64_t encounterId, EncounterTraceEventClass eventClass) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator ? coordinator->TryAdmitEncounterTraceEvent(encounterId, eventClass)
        : EncounterTraceAdmission::Suppressed;
}

std::uint32_t PartyCoordinatorCommandAccess::NextEncounterSequence() const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator ? coordinator->NextEncounterSequence() : 0u;
}

bool PartyCoordinatorCommandAccess::TryAssignHostile(
    Guid hostileGuid, Guid ownerGuid, HostileAssignmentKind kind,
    PartySnapshot const& snapshot, std::uint32_t expiresAtMs,
    std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->TryAssignHostile(
        hostileGuid, ownerGuid, kind, snapshot, expiresAtMs, nowMs);
}

bool PartyCoordinatorCommandAccess::GetHostileAssignment(
    Guid hostileGuid, std::uint32_t nowMs,
    HostileOwnershipLease& lease) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->GetHostileAssignment(
        hostileGuid, nowMs, lease);
}

ActionId PartyCoordinatorCommandAccess::NextActionId() const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator ? coordinator->NextActionId() : 0;
}

bool PartyCoordinatorCommandAccess::TryReserveThreatImpact(
    ThreatReservation const& reservation, std::uint32_t nowMs) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    return coordinator && coordinator->TryReserveThreatImpact(reservation, nowMs);
}

void PartyCoordinatorCommandAccess::ReleaseThreatAction(ThreatActionId actionId) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    if (coordinator)
        coordinator->ReleaseThreatAction(actionId);
}

void PartyCoordinatorCommandAccess::ReleaseThreatAction(
    ThreatActionId actionId, Guid ownerGuid) const
{
    std::shared_ptr<PartyCoordinator> resolvedShard;
    PartyCoordinator* const coordinator = Resolve(resolvedShard);
    if (coordinator)
        coordinator->ReleaseThreatAction(actionId, ownerGuid);
}

PartySnapshotGroupObservationView CapturePartySnapshotGroupObservation(
    GroupRaid::GroupIdentity const& group, std::uint32_t nowMs)
{
    PartySnapshotGroupObservationView view;
    view.group = group;
    if (!group.IsValid())
        return view;

    view.hasCompleteGroupRoster =
        GroupRosterRegistry::Instance().CopyCurrentComplete(
            group, view.groupRoster);
    if (view.hasCompleteGroupRoster)
        view.hasGroupRaidObservation =
            GroupRaidObservationRegistry::Instance().CopyCurrent(
                group, view.groupRoster.membership, nowMs,
                GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                view.groupRaidObservation);
    return view;
}

bool MatchesPartySnapshotGroupObservation(
    PartySnapshot const& snapshot,
    PartySnapshotGroupObservationView const& current)
{
    return snapshot.groupIdentity == current.group &&
        snapshot.hasCompleteGroupRoster == current.hasCompleteGroupRoster &&
        (!current.hasCompleteGroupRoster ||
         SameGroupRosterProjection(snapshot.groupRoster, current.groupRoster)) &&
        snapshot.hasGroupRaidObservation == current.hasGroupRaidObservation &&
        (!current.hasGroupRaidObservation ||
         snapshot.groupRaidObservation.epoch ==
             current.groupRaidObservation.epoch);
}

PartyCoordinatorLease GetOrCreatePartyCoordinatorLease(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId)
{
    return PartyCoordinatorLease(
        GetOrCreatePartyCoordinator(groupId, mapId, instanceId));
}

std::shared_ptr<PartyCoordinator> GetOrCreatePartyCoordinator(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId)
{
    if (!groupId)
        return std::shared_ptr<PartyCoordinator>();
    return PartyCoordinatorRegistry::GetOrCreate(groupId, mapId, instanceId);
}

std::uint64_t GetPartyCoordinatorIncarnationId(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId)
{
    if (!groupId)
        return 0;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    return coordinator ? coordinator->GetIncarnationId() : 0;
}

PartySnapshot const* GetPartyCoordinatorSnapshotIfFresh(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    if (!groupId)
        return nullptr;
    PartySnapshot const* snapshot = coordinator.GetSnapshotIfFresh(nowMs, maxAgeMs);
    if (!snapshot || snapshot->groupId != groupId || snapshot->mapId != mapId ||
        snapshot->instanceId != instanceId || !snapshot->epoch)
        return nullptr;
    return snapshot;
}

bool ReconcilePartyCoordinatorHealReservationsForMembers(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t,
    std::uint32_t, std::vector<std::uint64_t> const& memberGuids)
{
    if (!groupId)
        return false;
    bool const changed = coordinator.ReconcileHealReservationsForMembers(memberGuids);
    if (changed)
        coordinator.InvalidateSnapshot();
    return changed;
}

bool InvalidatePartyCoordinatorSnapshot(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t,
    std::uint32_t)
{
    if (!groupId)
        return false;
    coordinator.InvalidateSnapshot();
    return true;
}

std::uint32_t NextPartyCoordinatorSnapshotEpoch(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t,
    std::uint32_t)
{
    return groupId ? coordinator.NextSnapshotEpoch() : 0u;
}

bool PublishPartyCoordinatorSnapshot(
    PartyCoordinator& coordinator, std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, PartySnapshot snapshot, std::uint32_t nowMs)
{
    if (!groupId || snapshot.groupId != groupId || snapshot.mapId != mapId ||
        snapshot.instanceId != instanceId || !snapshot.epoch)
        return false;
    coordinator.ReconcileHostileAssignments(snapshot, nowMs);
    coordinator.ReconcileFormationAssignments(snapshot);
    coordinator.SetSnapshot(std::move(snapshot));
    return true;
}

PartySnapshot const* GetPartyCoordinatorSnapshotIfFresh(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    std::shared_ptr<PartyCoordinator> coordinator =
        ResolvePartyCoordinatorForIncarnation(
            expectedIncarnationId, groupId, mapId, instanceId);
    if (!coordinator)
        return nullptr;
    return GetPartyCoordinatorSnapshotIfFresh(
        *coordinator, groupId, mapId, instanceId, nowMs, maxAgeMs);
}

bool ReconcilePartyCoordinatorHealReservationsForMembers(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    std::vector<std::uint64_t> const& memberGuids)
{
    std::shared_ptr<PartyCoordinator> coordinator =
        ResolvePartyCoordinatorForIncarnation(
            expectedIncarnationId, groupId, mapId, instanceId);
    return coordinator && ReconcilePartyCoordinatorHealReservationsForMembers(
        *coordinator, groupId, mapId, instanceId, memberGuids);
}

bool InvalidatePartyCoordinatorSnapshot(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId)
{
    std::shared_ptr<PartyCoordinator> coordinator =
        ResolvePartyCoordinatorForIncarnation(
            expectedIncarnationId, groupId, mapId, instanceId);
    return coordinator && InvalidatePartyCoordinatorSnapshot(
        *coordinator, groupId, mapId, instanceId);
}

std::uint32_t NextPartyCoordinatorSnapshotEpoch(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId)
{
    std::shared_ptr<PartyCoordinator> coordinator =
        ResolvePartyCoordinatorForIncarnation(
            expectedIncarnationId, groupId, mapId, instanceId);
    return coordinator ? NextPartyCoordinatorSnapshotEpoch(
        *coordinator, groupId, mapId, instanceId) : 0u;
}

bool PublishPartyCoordinatorSnapshot(
    std::uint64_t expectedIncarnationId, std::uint32_t groupId,
    std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot snapshot, std::uint32_t nowMs)
{
    std::shared_ptr<PartyCoordinator> coordinator =
        ResolvePartyCoordinatorForIncarnation(
            expectedIncarnationId, groupId, mapId, instanceId);
    return coordinator && PublishPartyCoordinatorSnapshot(
        *coordinator, groupId, mapId, instanceId, std::move(snapshot), nowMs);
}

bool NotifyTargetRemovedFromMap(
    std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t targetGuid)
{
    if (!groupId || !targetGuid)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    return coordinator && coordinator->ReleaseReservationsForTarget(targetGuid);
}

bool NotifyPartyMemberUnavailable(
    std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t memberGuid)
{
    if (!groupId || !memberGuid)
        return false;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator)
        return false;

    // Target-side reservations can belong to any healer/CC owner. ReleaseOwner
    // separately removes this member's own Heal/CC/threat rows and ownership leases.
    coordinator->ReleaseReservationsForTarget(memberGuid);
    coordinator->ReleaseOwner(memberGuid);
    return true;
}

bool NotifyPartyCoordinatorOwnerReleased(
    std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t ownerGuid)
{
    if (!groupId || !ownerGuid)
        return false;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator)
        return false;

    // This is deliberately owner-only: do not retire reservations targeting this GUID.
    coordinator->ReleaseOwner(ownerGuid);
    return true;
}

bool NotifyResurrectionReservationReleased(
    std::uint32_t groupId, std::uint32_t mapId,
    std::uint32_t instanceId, std::uint64_t targetGuid, std::uint64_t ownerGuid)
{
    if (!groupId || !targetGuid || !ownerGuid)
        return false;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator)
        return false;

    // Resurrection reservations are released only by the exact terminal owner/target pair.
    return coordinator->ReleaseReservation(
        ReservationType::Resurrection, targetGuid, ownerGuid);
}


void ReleasePartyCoordinatorThreatActionOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t actionId, std::uint64_t ownerGuid,
    std::uint64_t encounterId)
{
    if (!groupId || !actionId || !ownerGuid)
        return;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        (encounterId && coordinator->GetEncounterId() != encounterId))
        return;
    coordinator->ReleaseThreatAction(actionId, ownerGuid);
}

void ReleasePartyCoordinatorHealReservationOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t targetGuid, std::uint64_t ownerGuid,
    std::uint64_t actionId, std::uint32_t spellId,
    std::uint64_t encounterId)
{
    if (!groupId || !targetGuid || !ownerGuid || !actionId || !spellId)
        return;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        (encounterId && coordinator->GetEncounterId() != encounterId))
        return;
    coordinator->ReleaseReservation(ReservationType::Heal, targetGuid,
        ownerGuid, actionId, spellId);
}

void ReleasePartyCoordinatorControlReservationsOnTerminal(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t targetGuid, std::uint64_t ownerGuid,
    std::uint64_t actionId, std::uint32_t spellId,
    std::uint64_t encounterId)
{
    if (!groupId || !targetGuid || !ownerGuid || !actionId || !spellId)
        return;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        (encounterId && coordinator->GetEncounterId() != encounterId))
        return;

    coordinator->ReleaseReservation(ReservationType::CrowdControl,
        targetGuid, ownerGuid, actionId, spellId);
    coordinator->ReleaseReservation(ReservationType::Interrupt,
        targetGuid, ownerGuid, actionId, spellId);
    coordinator->ReleaseReservation(ReservationType::Dispel,
        targetGuid, ownerGuid, actionId, spellId);
}

bool ConfigureAndPrunePartyCoordinator(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t detailLimit, std::uint32_t importantLimit, std::uint32_t nowMs)
{
    if (!groupId)
        return false;
    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator)
        return false;

    coordinator->ConfigureEncounterTraceBudget(detailLimit, importantLimit);
    coordinator->PruneExpired(nowMs);
    return true;
}

bool ObservePartyCoordinatorEncounter(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot, std::uint32_t nowMs, std::uint32_t settleMs,
    EncounterTransition& transition)
{
    transition = EncounterTransition{};
    if (!groupId || snapshot.groupId != groupId ||
        snapshot.mapId != mapId || snapshot.instanceId != instanceId ||
        !snapshot.epoch)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator)
        return false;

    transition = coordinator->ObserveEncounter(snapshot, nowMs, settleMs);
    return true;
}

bool ClosePartyCoordinatorEncounter(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, char const* reason, EncounterTransition& transition)
{
    transition = EncounterTransition{};
    if (!groupId || !reason || !*reason)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator || !coordinator->HasActiveEncounter())
        return false;

    // Require the retained active encounter identity to match the exact shard key.
    std::uint64_t const encounterId = coordinator->GetEncounterId();
    if (!encounterId ||
        coordinator->GetEncounterGroupId() != groupId ||
        coordinator->GetEncounterMapId() != mapId ||
        coordinator->GetEncounterInstanceId() != instanceId ||
        !coordinator->HasEncounterTraceIdentity(encounterId, groupId, mapId, instanceId))
        return false;

    transition = coordinator->CloseEncounter(nowMs, reason);
    return transition.kind == EncounterTransitionKind::Ended &&
        transition.encounterId == encounterId &&
        transition.groupId == groupId &&
        transition.mapId == mapId &&
        transition.instanceId == instanceId;
}

bool GetPartyCoordinatorEncounterView(
    std::uint64_t expectedIncarnationId,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, PartyCoordinatorEncounterView& view)
{
    view = PartyCoordinatorEncounterView{};
    if (!expectedIncarnationId || !groupId)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        coordinator->GetIncarnationId() != expectedIncarnationId ||
        !coordinator->HasActiveEncounter())
        return false;

    std::uint64_t const encounterId = coordinator->GetEncounterId();
    if (!encounterId ||
        coordinator->GetEncounterGroupId() != groupId ||
        coordinator->GetEncounterMapId() != mapId ||
        coordinator->GetEncounterInstanceId() != instanceId)
        return false;

    view.encounterId = encounterId;
    view.groupId = groupId;
    view.mapId = mapId;
    view.instanceId = instanceId;
    view.elapsedMs = coordinator->GetEncounterElapsedMs(nowMs);
    view.active = true;
    return true;
}

bool ObservePartyCoordinatorMemberStateChanges(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot,
    std::vector<PartyMemberStateChange>& changes)
{
    changes.clear();
    if (!groupId || snapshot.groupId != groupId ||
        snapshot.mapId != mapId || snapshot.instanceId != instanceId ||
        !snapshot.epoch)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator || !coordinator->HasActiveEncounter())
        return false;

    // The Coordinator owns the per-encounter baseline; this API returns only detached changes.
    changes = coordinator->ObserveNonBotPartyMemberStateChanges(snapshot);
    return true;
}

bool TryBeginPartyCoordinatorHeartbeat(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    PartySnapshot const& snapshot, std::uint32_t nowMs, std::uint32_t intervalMs,
    EncounterHeartbeat& heartbeat)
{
    heartbeat = EncounterHeartbeat{};
    if (!groupId || snapshot.groupId != groupId ||
        snapshot.mapId != mapId || snapshot.instanceId != instanceId ||
        !snapshot.epoch)
        return false;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator || !coordinator->HasActiveEncounter())
        return false;

    // The heartbeat gate and sequence stay Coordinator-owned and shared by all Bots in this shard.
    return coordinator->TryBeginEncounterHeartbeat(nowMs, intervalMs, heartbeat);
}

EncounterTraceAdmission TryAdmitPartyCoordinatorTraceEvent(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t encounterId, EncounterTraceEventClass eventClass)
{
    if (!groupId || !encounterId)
        return EncounterTraceAdmission::Suppressed;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        !coordinator->HasEncounterTraceIdentity(encounterId, groupId, mapId, instanceId))
        return EncounterTraceAdmission::Suppressed;

    // Admission is tied to the retained exact encounter identity. Coordinator
    // still rejects closed encounters for ordinary Detail/Important records.
    return coordinator->TryAdmitEncounterTraceEvent(encounterId, eventClass);
}

std::uint32_t NextPartyCoordinatorEncounterSequence(
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint64_t encounterId, EncounterTraceEventClass eventClass)
{
    if (!groupId || !encounterId)
        return 0;

    std::shared_ptr<PartyCoordinator> const coordinator =
        PartyCoordinatorRegistry::GetExisting(groupId, mapId, instanceId);
    if (!coordinator ||
        !coordinator->HasEncounterTraceIdentity(encounterId, groupId, mapId, instanceId))
        return 0;

    if (eventClass == EncounterTraceEventClass::ActionTerminal)
        return coordinator->NextEncounterActionTerminalSequence(
            encounterId, groupId, mapId, instanceId);

    if (!coordinator->HasActiveEncounter() ||
        coordinator->GetEncounterId() != encounterId ||
        coordinator->GetEncounterGroupId() != groupId ||
        coordinator->GetEncounterMapId() != mapId ||
        coordinator->GetEncounterInstanceId() != instanceId)
        return 0;

    return coordinator->NextEncounterSequence();
}

PendingHealReceiptEvidence BuildPendingHealReceiptEvidence(
    OwnerHealReceiptSnapshotEvidence const& snapshot,
    OwnerHealRecipientLiveEvidence const& live)
{
    PendingHealReceiptEvidence evidence;
    evidence.supportedHealer = snapshot.supportedHealer;
    evidence.validSpellProfile = snapshot.validSpellProfile;
    evidence.validRecipientSnapshot = snapshot.validRecipientSnapshot;
    evidence.validLiveRecipient = live.resolvedOnOwningMap &&
        live.isPlayer && live.matchesResolvedPlayer &&
        live.inWorld && live.alive && live.sameGroup &&
        live.groupMember && live.sameMap && live.injured;
    evidence.botBusy = snapshot.botBusy;
    return evidence;
}

InFlightHealReceiptEvidence BuildInFlightHealReceiptEvidence(
    OwnerHealReceiptSnapshotEvidence const& snapshot,
    OwnerHealRecipientLiveEvidence const& live,
    bool hasExecutionAction)
{
    InFlightHealReceiptEvidence evidence;
    evidence.recipientContextComplete = snapshot.sameOwningPartition &&
        snapshot.foundRecipientSnapshot && live.resolvedOnOwningMap &&
        live.isPlayer && live.matchesResolvedPlayer && live.inWorld &&
        live.sameGroup && live.groupMember && live.sameMap;
    evidence.recipientAlive = live.alive;
    evidence.recipientAtFullHealth = live.atFullHealth;
    evidence.hasExecutionAction = hasExecutionAction;
    evidence.supportedHealer = snapshot.supportedHealer;
    evidence.matchingSpellProfile = snapshot.matchingSpellProfile;
    evidence.sameHealAlreadyCasting = snapshot.sameHealAlreadyCasting;
    evidence.botBusy = snapshot.botBusy;
    return evidence;
}

PendingHealReceiptDecision EvaluatePendingHealReceipt(
    PendingHealReceiptEvidence const& evidence)
{
    if (!evidence.supportedHealer || !evidence.validSpellProfile ||
        !evidence.validRecipientSnapshot || !evidence.validLiveRecipient)
        return PendingHealReceiptDecision::Reject;

    if (evidence.botBusy)
        return PendingHealReceiptDecision::KeepPending;

    switch (evidence.corePreflight)
    {
        case PendingHealReceiptPreflight::NotChecked:
            return PendingHealReceiptDecision::RequestCorePreflight;
        case PendingHealReceiptPreflight::Rejected:
            // Range, line-of-sight, mana and other live readiness vetoes are
            // transient: keep the exact assignment pending until a later tick
            // or lease expiry; they are not evidence to reject the proposal.
            return PendingHealReceiptDecision::KeepPending;
        case PendingHealReceiptPreflight::Accepted:
            return PendingHealReceiptDecision::Start;
    }

    // An unknown preflight state must never start Core work.
    return PendingHealReceiptDecision::KeepPending;
}


InFlightHealReceiptDecision EvaluateInFlightHealReceipt(
    InFlightHealReceiptEvidence const& evidence)
{
    // Missing/stale recipient facts are not a terminal result.
    if (!evidence.recipientContextComplete)
        return InFlightHealReceiptDecision::KeepPending;
    if (!evidence.recipientAlive)
        return InFlightHealReceiptDecision::Interrupt;
    if (evidence.recipientAtFullHealth && !evidence.hasExecutionAction)
        return InFlightHealReceiptDecision::Succeed;
    if (!evidence.supportedHealer || !evidence.matchingSpellProfile)
        return InFlightHealReceiptDecision::Interrupt;
    if (evidence.sameHealAlreadyCasting)
        return InFlightHealReceiptDecision::RenewLease;
    if (evidence.botBusy)
        return InFlightHealReceiptDecision::KeepPending;

    switch (evidence.corePreflight)
    {
        case InFlightHealReceiptPreflight::NotChecked:
            return InFlightHealReceiptDecision::RequestCorePreflight;
        case InFlightHealReceiptPreflight::Rejected:
            return InFlightHealReceiptDecision::KeepPending;
        case InFlightHealReceiptPreflight::Accepted:
            return InFlightHealReceiptDecision::RenewLease;
    }
    return InFlightHealReceiptDecision::KeepPending;
}

PendingAddOwnershipReceiptEvidence BuildPendingAddOwnershipReceiptEvidence(
    OwnerAddOwnershipSnapshotEvidence const& snapshot,
    PendingAddOwnershipLiveEvidence const& live)
{
    PendingAddOwnershipReceiptEvidence evidence;
    evidence.ownsObservedVictim =
        snapshot.hostilesComplete &&
        snapshot.snapshotOwnerOnline &&
        snapshot.snapshotOwnerAlive &&
        snapshot.snapshotOwnerInCombat &&
        snapshot.snapshotOwnerVictimMatches &&
        snapshot.mapOwnerAlive &&
        snapshot.mapOwnerInCombat &&
        snapshot.mapOwnerVictimMatches &&
        snapshot.hostileFound &&
        snapshot.hostileAlive &&
        !snapshot.hostileCrowdControlProtected &&
        live.victimResolved &&
        live.victimMatchesTarget &&
        live.victimAlive &&
        live.victimInWorld &&
        live.victimOnOwningMap &&
        live.victimGuidMatchesSubject;
    evidence.completeOwnerPreflight =
        snapshot.hostilesComplete &&
        snapshot.snapshotOwnerOnline &&
        snapshot.snapshotOwnerAlive &&
        snapshot.mapOwnerAlive;
    evidence.ownerOrTargetRefutesAssignment =
        !snapshot.snapshotOwnerInCombat ||
        !snapshot.snapshotOwnerVictimMatches ||
        !live.victimResolved ||
        !live.victimMatchesTarget ||
        !live.targetResolved ||
        !live.targetAlive ||
        !live.targetInWorld ||
        !live.targetOnOwningMap ||
        !snapshot.hostileFound ||
        !snapshot.hostileAlive ||
        snapshot.hostileCrowdControlProtected;
    return evidence;
}

InFlightAddOwnershipReceiptEvidence BuildInFlightAddOwnershipReceiptEvidence(
    OwnerAddOwnershipSnapshotEvidence const& snapshot,
    InFlightAddOwnershipLiveEvidence const& live)
{
    InFlightAddOwnershipReceiptEvidence evidence;
    evidence.targetResolvedOnOwningMap = live.targetResolvedOnOwningMap;
    evidence.targetAlive = live.targetAlive;
    evidence.victimDrifted =
        !live.actorAlive ||
        !snapshot.snapshotOwnerOnline ||
        !snapshot.snapshotOwnerAlive ||
        !live.victimResolved ||
        !live.victimMatchesTarget ||
        !live.victimAlive ||
        !live.victimInWorld ||
        !live.victimOnOwningMap;
    evidence.hostilesComplete = snapshot.hostilesComplete;
    evidence.hostileAlive = snapshot.hostileAlive;
    evidence.hostileCrowdControlProtected = snapshot.hostileCrowdControlProtected;
    evidence.snapshotOwnerInCombat = snapshot.snapshotOwnerInCombat;
    evidence.snapshotOwnerVictimMatches = snapshot.snapshotOwnerVictimMatches;
    evidence.mapOwnerInCombat = snapshot.mapOwnerInCombat;
    evidence.mapOwnerVictimMatches = snapshot.mapOwnerVictimMatches;
    return evidence;
}

PendingAddOwnershipReceiptDecision EvaluatePendingAddOwnershipReceipt(
    PendingAddOwnershipReceiptEvidence const& evidence)
{
    if (evidence.ownsObservedVictim)
        return PendingAddOwnershipReceiptDecision::Start;
    if (evidence.completeOwnerPreflight && evidence.ownerOrTargetRefutesAssignment)
        return PendingAddOwnershipReceiptDecision::Reject;
    return PendingAddOwnershipReceiptDecision::KeepPending;
}

InFlightAddOwnershipReceiptDecision EvaluateInFlightAddOwnershipReceipt(
    InFlightAddOwnershipReceiptEvidence const& evidence)
{
    if (!evidence.targetResolvedOnOwningMap)
        return InFlightAddOwnershipReceiptDecision::KeepPending;
    if (!evidence.targetAlive)
        return InFlightAddOwnershipReceiptDecision::Succeed;
    if (evidence.victimDrifted)
        return InFlightAddOwnershipReceiptDecision::Interrupt;
    if (!evidence.hostilesComplete || !evidence.hostileAlive ||
        evidence.hostileCrowdControlProtected ||
        !evidence.snapshotOwnerInCombat || !evidence.snapshotOwnerVictimMatches ||
        !evidence.mapOwnerInCombat || !evidence.mapOwnerVictimMatches)
        return InFlightAddOwnershipReceiptDecision::KeepPending;
    return InFlightAddOwnershipReceiptDecision::RenewLease;
}

GroupRaid::AuthorityResult ApplyGroupRaidOwnerAssignmentTransition(
    GroupRaid::AuthorizedAssignment const& assignment,
    std::uint32_t nowMs, OwnerAssignmentTransition transition)
{
    using namespace GroupRaid;

    AssignmentEvent event;
    switch (transition)
    {
        case OwnerAssignmentTransition::Reject:
            event.kind = AssignmentEventKind::Reject;
            break;
        case OwnerAssignmentTransition::Start:
            event.kind = AssignmentEventKind::Start;
            break;
        case OwnerAssignmentTransition::Succeed:
            event.kind = AssignmentEventKind::Succeed;
            break;
        case OwnerAssignmentTransition::Interrupt:
            event.kind = AssignmentEventKind::Interrupt;
            break;
        case OwnerAssignmentTransition::RenewLease:
            event.kind = AssignmentEventKind::RenewLease;
            event.leaseUntilMs = nowMs + MaxAssignmentLeaseDurationMs;
            break;
        default:
            return AuthorityResult::LifecycleRejected;
    }

    // The authority-issued row is the only source for assignment and owner
    // identity. The Host cannot mix fields from a different Group or binding.
    event.group = assignment.lifecycle.group;
    event.membership = assignment.lifecycle.membership;
    event.hasEncounter = assignment.lifecycle.hasEncounter;
    event.encounter = assignment.lifecycle.encounter;
    event.id = assignment.lifecycle.id;
    event.generation = assignment.lifecycle.generation;
    event.actorGuid = assignment.lifecycle.ownerGuid;
    event.actorBinding = assignment.ownerBinding;
    event.nowMs = nowMs;
    return ApplyGroupRaidOwnerAssignmentEvent(event);
}

static OwnerReceiptTransitionResult ApplyOwnerReceiptTransition(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    OwnerAssignmentTransition transition)
{
    OwnerReceiptTransitionResult result;
    result.transitionAttempted = true;
    result.transition = transition;
    result.authorityResult =
        ApplyGroupRaidOwnerAssignmentTransition(assignment, nowMs, transition);
    return result;
}

OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    PendingHealReceiptDecision decision)
{
    switch (decision)
    {
        case PendingHealReceiptDecision::Reject:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Reject);
        case PendingHealReceiptDecision::Start:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Start);
        case PendingHealReceiptDecision::KeepPending:
        case PendingHealReceiptDecision::RequestCorePreflight:
            return OwnerReceiptTransitionResult();
    }
    return OwnerReceiptTransitionResult();
}

OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    InFlightHealReceiptDecision decision)
{
    switch (decision)
    {
        case InFlightHealReceiptDecision::Interrupt:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Interrupt);
        case InFlightHealReceiptDecision::Succeed:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Succeed);
        case InFlightHealReceiptDecision::RenewLease:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::RenewLease);
        case InFlightHealReceiptDecision::KeepPending:
        case InFlightHealReceiptDecision::RequestCorePreflight:
            return OwnerReceiptTransitionResult();
    }
    return OwnerReceiptTransitionResult();
}

OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    PendingAddOwnershipReceiptDecision decision)
{
    switch (decision)
    {
        case PendingAddOwnershipReceiptDecision::Reject:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Reject);
        case PendingAddOwnershipReceiptDecision::Start:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Start);
        case PendingAddOwnershipReceiptDecision::KeepPending:
            return OwnerReceiptTransitionResult();
    }
    return OwnerReceiptTransitionResult();
}

OwnerReceiptTransitionResult ApplyOwnerReceiptDecision(
    GroupRaid::AuthorizedAssignment const& assignment, std::uint32_t nowMs,
    InFlightAddOwnershipReceiptDecision decision)
{
    switch (decision)
    {
        case InFlightAddOwnershipReceiptDecision::Interrupt:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Interrupt);
        case InFlightAddOwnershipReceiptDecision::Succeed:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::Succeed);
        case InFlightAddOwnershipReceiptDecision::RenewLease:
            return ApplyOwnerReceiptTransition(assignment, nowMs, OwnerAssignmentTransition::RenewLease);
        case InFlightAddOwnershipReceiptDecision::KeepPending:
            return OwnerReceiptTransitionResult();
    }
    return OwnerReceiptTransitionResult();
}

GroupRaid::AuthorityResult ApplyGroupRaidOwnerAssignmentEvent(
    GroupRaid::AssignmentEvent const& event)
{
    using namespace GroupRaid;
    if (!event.group.IsValid())
        return AuthorityResult::InvalidGroup;

    std::shared_ptr<GroupRaidAssignmentAuthority> const authority =
        GroupRaidAssignmentAuthorityRegistry::Instance().GetExisting(event.group);
    if (!authority)
        return AuthorityResult::OwnerUnavailable;
    return authority->ApplyEvent(event);
}

void PartyBotEngine::AddStrategy(std::shared_ptr<Strategy> strategy) {
    if (strategy) m_strategies.push_back(std::move(strategy));
}
bool PartyBotEngine::RegisterAction(std::shared_ptr<Action> action) {
    if (!action || action->GetName().empty()) return false;
    std::string const name = action->GetName();
    return m_actions.insert(std::make_pair(name, std::move(action))).second;
}

void PartyBotEngine::ClearPolicies() {
    m_strategies.clear();
    m_actions.clear();
    m_multipliers.clear();
    ResetDecisionState();
}
bool PartyBotEngine::AddActionResultListener(
    std::shared_ptr<ActionResultListener> listener) {
    if (!listener || m_actionResultListeners.size() >= 32)
        return false;
    for (auto const& registered : m_actionResultListeners)
        if (registered == listener)
            return false;
    m_actionResultListeners.push_back(std::move(listener));
    return true;
}
bool PartyBotEngine::AddCoreSpellTerminalListener(
    std::shared_ptr<CoreSpellTerminalListener> listener) {
    if (!listener || m_coreSpellTerminalListeners.size() >= 32)
        return false;
    for (auto const& registered : m_coreSpellTerminalListeners)
        if (registered == listener)
            return false;
    m_coreSpellTerminalListeners.push_back(std::move(listener));
    return true;
}

void PartyBotEngine::NotifyActionResult(
    DecisionContext const& context, CandidateEvaluation const& evaluation,
    ActionId actionId, bool attempted, ActionResult result,
    char const* reason) const {
    ActionResultEvent event;
    event.candidate = evaluation.candidate;
    event.candidate.actionId = actionId;
    event.actionId = actionId;
    event.encounterId = context.encounter.encounterId;
    event.result = result;
    event.attempted = attempted;
    event.snapshotEpoch = context.snapshot.epoch;
    event.occurredAtMs = context.nowMs;
    event.reason = reason ? reason : "none";

    // Continuations consume the immutable dispatcher result independently of
    // optional diagnostic listeners. It records only Action::Execute's return;
    // Core Spell::finish remains a separate prerequisite source.
    RememberActionResult(event);
    m_actionContinuationQueue.PruneExpired(event.occurredAtMs);
    m_actionContinuationQueue.ObserveActionResult(event);
    ReleaseReadyActionDependencies(event.occurredAtMs);

    if (m_actionResultListeners.empty())
        return;

    // Snapshot listeners before invoking callbacks. A listener may register
    // another listener without invalidating this dispatch's iteration.
    std::vector<std::shared_ptr<ActionResultListener>> const listeners =
        m_actionResultListeners;
    for (auto const& listener : listeners)
        if (listener)
            listener->OnActionResult(context, event);
}

void PartyBotEngine::RememberCoreSpellTerminal(
    CoreSpellTerminalEvent const& event) const {
    if (!event.actionId || !event.encounterId)
        return;
    for (CoreSpellTerminalEvent const& existing : m_recentCoreSpellTerminals)
        if (existing.actionId == event.actionId &&
            existing.encounterId == event.encounterId)
            return;
    static std::size_t const Capacity = 128;
    if (m_recentCoreSpellTerminals.size() >= Capacity)
        m_recentCoreSpellTerminals.erase(m_recentCoreSpellTerminals.begin());
    m_recentCoreSpellTerminals.push_back(event);
}

void PartyBotEngine::RememberPointMovementTerminal(
    PointMovementTerminalEvent const& event) const {
    if (!event.actionId || !event.encounterId)
        return;
    for (PointMovementTerminalEvent const& existing : m_recentPointMovementTerminals)
        if (existing.actionId == event.actionId &&
            existing.encounterId == event.encounterId)
            return;
    static std::size_t const Capacity = 128;
    if (m_recentPointMovementTerminals.size() >= Capacity)
        m_recentPointMovementTerminals.erase(m_recentPointMovementTerminals.begin());
    m_recentPointMovementTerminals.push_back(event);
}

void PartyBotEngine::RememberActionResult(ActionResultEvent const& event) const {
    if (!event.actionId || !event.encounterId)
        return;
    for (ActionResultEvent const& existing : m_recentActionResults)
        if (existing.actionId == event.actionId &&
            existing.encounterId == event.encounterId)
            return;
    static std::size_t const Capacity = 128;
    if (m_recentActionResults.size() >= Capacity)
        m_recentActionResults.erase(m_recentActionResults.begin());
    m_recentActionResults.push_back(event);
}

bool PartyBotEngine::ReleaseContinuation(
    ActionContinuationQueue::Entry const& entry, std::uint32_t nowMs,
    bool& pendingQueueFull) const {
    pendingQueueFull = false;
    if (ActionContinuationQueue::IsExpired(nowMs, entry.expiresAtMs))
        return false;
    std::uint32_t const remainingMs = entry.expiresAtMs - nowMs;
    if (static_cast<std::int32_t>(remainingMs) <= 0)
        return false;
    std::shared_ptr<Action> action = FindAction(entry.candidate.actionName);
    if (!action)
        return false;
    std::uint32_t const actionLifetimeMs = action->GetPendingLifetimeMs();
    if (!actionLifetimeMs || actionLifetimeMs > PendingActionQueue::MaxLifetimeMs)
        return false;
    std::uint32_t const boundedLifetimeMs = std::min(remainingMs, actionLifetimeMs);
    PendingActionEnqueueResult const result = m_pendingActionQueue.Enqueue(
        entry.candidate, nowMs, boundedLifetimeMs, entry.context);
    pendingQueueFull = result == PendingActionEnqueueResult::Full;
    return result == PendingActionEnqueueResult::Queued ||
        result == PendingActionEnqueueResult::UpdatedExisting;
}

bool PartyBotEngine::ReleaseReadyActionDependencies(
    std::uint32_t nowMs, ActionCandidate const* registeringCandidate) const {
    std::vector<ActionContinuationQueue::Entry> ready;
    m_actionContinuationQueue.CollectReady(ready);
    bool registeringCandidateReleased = false;
    auto sameIdentity = [](ActionCandidate const& left, ActionCandidate const& right) {
        return left.actionName == right.actionName &&
            left.targetGuid == right.targetGuid &&
            left.spellId == right.spellId &&
            left.itemGuid == right.itemGuid &&
            left.itemEntry == right.itemEntry &&
            left.itemPosition == right.itemPosition &&
            left.itemSpellSlot == right.itemSpellSlot &&
            left.hostileAssignmentKind == right.hostileAssignmentKind &&
            left.hostileLeaseId == right.hostileLeaseId &&
            left.channel == right.channel &&
            left.hasDestination == right.hasDestination &&
            (!left.hasDestination ||
                (left.destinationX == right.destinationX &&
                 left.destinationY == right.destinationY &&
                 left.destinationZ == right.destinationZ));
    };
    for (ActionContinuationQueue::Entry const& entry : ready) {
        bool pendingQueueFull = false;
        bool const released = ReleaseContinuation(entry, nowMs, pendingQueueFull);
        if (!released && pendingQueueFull)
            m_actionContinuationQueue.RestoreReady(entry, nowMs);
        if (released && registeringCandidate &&
            sameIdentity(entry.candidate, *registeringCandidate))
            registeringCandidateReleased = true;
    }
    return registeringCandidateReleased;
}

ActionContinuationEnqueueResult PartyBotEngine::QueueActionDependency(
    DecisionContext const& context, ActionDependencyRequest const& request,
    ActionCandidate const& continuationCandidate) const {
    if (!context.encounter.active ||
        !context.encounter.encounterId ||
        context.snapshot.groupId != context.encounter.groupId ||
        context.snapshot.mapId != context.encounter.mapId ||
        context.snapshot.instanceId != context.encounter.instanceId)
        return ActionContinuationEnqueueResult::ParentEncounterInactive;
    if (!context.snapshot.groupId || !context.bot.guid ||
        context.snapshot.mapId != context.bot.mapId ||
        context.snapshot.instanceId != context.bot.instanceId ||
        request.prerequisites.empty() ||
        request.prerequisites.size() > ActionContinuationQueue::MaxPrerequisites ||
        !request.lifetimeMs ||
        request.lifetimeMs > ActionContinuationQueue::MaxLifetimeMs)
        return ActionContinuationEnqueueResult::Invalid;

    std::shared_ptr<Action> continuationAction = FindAction(continuationCandidate.actionName);
    if (!continuationAction)
        return ActionContinuationEnqueueResult::ChildActionNotRegistered;
    std::uint32_t const actionLifetimeMs = continuationAction->GetPendingLifetimeMs();
    if (!actionLifetimeMs || actionLifetimeMs > PendingActionQueue::MaxLifetimeMs)
        return ActionContinuationEnqueueResult::ChildLifetimeDisabled;

    ActionDependencyRequest boundedRequest = request;
    boundedRequest.lifetimeMs = std::min(request.lifetimeMs, actionLifetimeMs);
    for (ActionTerminalPrerequisite const& prerequisite : boundedRequest.prerequisites)
        if (prerequisite.encounterId != context.encounter.encounterId)
            return ActionContinuationEnqueueResult::ParentEncounterInactive;

    PendingActionQueue::Context pendingContext;
    pendingContext.groupId = context.snapshot.groupId;
    pendingContext.mapId = context.snapshot.mapId;
    pendingContext.instanceId = context.snapshot.instanceId;
    pendingContext.botGuid = context.bot.guid;
    pendingContext.encounterId = context.encounter.encounterId;
    pendingContext.encounterActive = context.encounter.active;
    pendingContext.scoped = true;

    // Validate before consulting terminal history so malformed requests cannot
    // be reported as a parent-result rejection.
    if (!ActionContinuationQueue::IsValidRequest(
            boundedRequest, continuationCandidate, pendingContext))
        return ActionContinuationEnqueueResult::Invalid;

    // If every prerequisite already has its typed event, late registration
    // inherits its deadline from the latest event. Otherwise the normal TTL
    // starts now and is never extended by later prerequisites.
    bool allPrerequisitesAlreadyObserved = true;
    bool hasLatestEvent = false;
    std::uint32_t latestEventMs = context.nowMs;
    for (ActionDependencyPrerequisite const& prerequisite : boundedRequest.prerequisites) {
        std::uint32_t occurredAtMs = 0;
        bool foundEvent = false;
        bool matchesPrerequisite = false;

        if (prerequisite.source == ActionDependencyEventSource::CoreSpellTerminal) {
            CoreSpellTerminalEvent const* matchedTerminal = nullptr;
            for (CoreSpellTerminalEvent const& terminal : m_recentCoreSpellTerminals)
                if (terminal.actionId == prerequisite.actionId &&
                    terminal.encounterId == prerequisite.encounterId) {
                    matchedTerminal = &terminal;
                    break;
                }
            if (matchedTerminal) {
                foundEvent = true;
                occurredAtMs = matchedTerminal->occurredAtMs;
                matchesPrerequisite =
                    matchedTerminal->targetGuid == prerequisite.targetGuid &&
                    matchedTerminal->spellId == prerequisite.spellId &&
                    matchedTerminal->status == prerequisite.requiredStatus;
            }
        } else if (prerequisite.source == ActionDependencyEventSource::ActionResult) {
            ActionResultEvent const* matchedResult = nullptr;
            for (ActionResultEvent const& event : m_recentActionResults)
                if (event.actionId == prerequisite.actionId &&
                    event.encounterId == prerequisite.encounterId) {
                    matchedResult = &event;
                    break;
                }
            if (matchedResult) {
                foundEvent = true;
                occurredAtMs = matchedResult->occurredAtMs;
                bool const targetMatches = !prerequisite.targetGuid ||
                    prerequisite.targetGuid == matchedResult->candidate.targetGuid;
                bool const spellMatches = !prerequisite.spellId ||
                    prerequisite.spellId == matchedResult->candidate.spellId;
                matchesPrerequisite =
                    prerequisite.expectedActionName == matchedResult->candidate.actionName &&
                    targetMatches && spellMatches &&
                    prerequisite.requiredActionResult == matchedResult->result &&
                    prerequisite.requiredAttempted == matchedResult->attempted;
            }
        } else if (prerequisite.source == ActionDependencyEventSource::ItemUseTerminal) {
            ItemUseTerminalEvent const* matchedItemUse = nullptr;
            for (ItemUseTerminalEvent const& event : m_recentItemUseTerminals)
                if (event.actionId == prerequisite.actionId &&
                    event.encounterId == prerequisite.encounterId &&
                    event.itemUseId == prerequisite.itemUseId) {
                    matchedItemUse = &event;
                    break;
                }
            if (matchedItemUse) {
                foundEvent = true;
                occurredAtMs = matchedItemUse->occurredAtMs;
                matchesPrerequisite =
                    matchedItemUse->status == prerequisite.requiredItemUseStatus;
            }
        } else if (prerequisite.source == ActionDependencyEventSource::PointMovementTerminal) {
            PointMovementTerminalEvent const* matchedMovement = nullptr;
            for (PointMovementTerminalEvent const& event : m_recentPointMovementTerminals)
                if (event.actionId == prerequisite.actionId &&
                    event.encounterId == prerequisite.encounterId) {
                    matchedMovement = &event;
                    break;
                }
            if (matchedMovement) {
                foundEvent = true;
                occurredAtMs = matchedMovement->occurredAtMs;
                matchesPrerequisite =
                    matchedMovement->moverGuid == prerequisite.targetGuid &&
                    matchedMovement->pointId == prerequisite.pointId &&
                    matchedMovement->status == prerequisite.requiredMovementStatus;
            }
        }

        if (!foundEvent) {
            allPrerequisitesAlreadyObserved = false;
            continue;
        }
        // The caller may have captured a context timestamp just before this
        // event was observed. Do not use a future event to anchor its TTL.
        if (static_cast<std::int32_t>(context.nowMs - occurredAtMs) < 0) {
            allPrerequisitesAlreadyObserved = false;
            continue;
        }

        // A rejected parent invalidates an ordinary AND dependency. A
        // rejected alternative stays registered so another branch can win.
        if (!matchesPrerequisite && !boundedRequest.alternativeGroupId)
            return ActionContinuationEnqueueResult::ParentTerminalRejected;

        if (!hasLatestEvent ||
            static_cast<std::int32_t>(occurredAtMs - latestEventMs) > 0) {
            latestEventMs = occurredAtMs;
            hasLatestEvent = true;
        }
    }
    std::uint32_t const ttlStartMs =
        allPrerequisitesAlreadyObserved && hasLatestEvent
            ? latestEventMs : context.nowMs;
    if (ActionContinuationQueue::IsExpired(
            context.nowMs, ttlStartMs + boundedRequest.lifetimeMs))
        return ActionContinuationEnqueueResult::Expired;

    ActionContinuationEnqueueResult const result = m_actionContinuationQueue.Enqueue(
        boundedRequest, continuationCandidate, context.nowMs, pendingContext, ttlStartMs);
    if (result != ActionContinuationEnqueueResult::Queued)
        return result;

    // A typed result may precede dependency registration; replay all bounded ledgers.
    for (CoreSpellTerminalEvent const& event : m_recentCoreSpellTerminals)
        m_actionContinuationQueue.ObserveTerminal(event);
    for (ActionResultEvent const& event : m_recentActionResults)
        m_actionContinuationQueue.ObserveActionResult(event);
    for (PointMovementTerminalEvent const& event : m_recentPointMovementTerminals)
        m_actionContinuationQueue.ObservePointMovementTerminal(event);
    for (ItemUseTerminalEvent const& event : m_recentItemUseTerminals)
        m_actionContinuationQueue.ObserveItemUseTerminal(event);
    return ReleaseReadyActionDependencies(context.nowMs, &continuationCandidate)
        ? ActionContinuationEnqueueResult::ReleasedImmediately
        : ActionContinuationEnqueueResult::Queued;
}

ActionContinuationEnqueueResult PartyBotEngine::QueueActionContinuation(
    DecisionContext const& context, ActionCandidate const& parentCandidate,
    ActionCandidate const& continuationCandidate, std::uint32_t lifetimeMs) const {
    ActionDependencyRequest request;
    request.lifetimeMs = lifetimeMs;
    ActionTerminalPrerequisite prerequisite;
    prerequisite.actionId = parentCandidate.actionId;
    prerequisite.encounterId = context.encounter.encounterId;
    prerequisite.targetGuid = parentCandidate.targetGuid;
    prerequisite.spellId = parentCandidate.spellId;
    prerequisite.requiredStatus = CoreSpellTerminalStatus::Succeeded;
    request.prerequisites.push_back(prerequisite);
    return QueueActionDependency(context, request, continuationCandidate);
}

void PartyBotEngine::NotifyCoreSpellTerminal(CoreSpellTerminalEvent const& event) const {
    // Core owns Spell execution and reports only a detached terminal receipt.
    // Group/Raid assignment lifecycle remains Engine policy and is revalidated
    // against the current Group authority before continuation dispatch.
    GroupRaidAssignmentTerminalReceipt const& receipt = event.groupRaidAssignment;
    using namespace GroupRaid;
    bool terminalKindKnown = true;
    AssignmentEventKind terminalKind = AssignmentEventKind::CoreActionFailed;
    switch (event.status)
    {
        case CoreSpellTerminalStatus::Succeeded:
            terminalKind = AssignmentEventKind::CoreActionSucceeded;
            break;
        case CoreSpellTerminalStatus::Failed:
            terminalKind = AssignmentEventKind::CoreActionFailed;
            break;
        case CoreSpellTerminalStatus::Interrupted:
            terminalKind = AssignmentEventKind::CoreActionInterrupted;
            break;
        default:
            terminalKindKnown = false;
            break;
    }

    if (receipt.IsValid() && event.actionId && event.targetGuid &&
        event.spellId && terminalKindKnown)
    {
        GroupIdentity identity;
        identity.coreGroupId = receipt.groupId;
        identity.generation = receipt.groupGeneration;
        std::shared_ptr<GroupRaidAssignmentAuthority> const authority =
            GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(identity);
        if (authority)
        {
            AssignmentEvent terminal;
            terminal.kind = terminalKind;
            terminal.group = identity;
            terminal.membership.value = receipt.membershipGeneration;
            terminal.id.value = receipt.assignmentId;
            terminal.generation.value = receipt.assignmentGeneration;
            terminal.actorGuid = receipt.ownerGuid;
            terminal.actorBinding.value = receipt.ownerBindingGeneration;
            terminal.actionId = event.actionId;
            terminal.actionTargetGuid = event.targetGuid;
            terminal.actionSpellId = event.spellId;
            terminal.nowMs = event.occurredAtMs;
            (void)authority->ApplyEvent(terminal);
        }
    }

    RememberCoreSpellTerminal(event);
    m_actionContinuationQueue.PruneExpired(event.occurredAtMs);
    m_actionContinuationQueue.ObserveTerminal(event);
    ReleaseReadyActionDependencies(event.occurredAtMs);

    std::vector<std::shared_ptr<CoreSpellTerminalListener>> const listeners =
        m_coreSpellTerminalListeners;
    for (auto const& listener : listeners)
        if (listener)
            listener->OnCoreSpellTerminal(event);
}
bool PartyBotEngine::AddItemUseTerminalListener(
    std::shared_ptr<ItemUseTerminalListener> listener) {
    if (!listener || m_itemUseTerminalListeners.size() >= 32)
        return false;
    for (auto const& registered : m_itemUseTerminalListeners)
        if (registered == listener)
            return false;
    m_itemUseTerminalListeners.push_back(std::move(listener));
    return true;
}

void PartyBotEngine::RememberItemUseTerminal(ItemUseTerminalEvent const& event) const {
    if (!event.itemUseId)
        return;
    for (ItemUseTerminalEvent const& existing : m_recentItemUseTerminals)
        if (existing.itemUseId == event.itemUseId)
            return;
    static std::size_t const Capacity = 128;
    if (m_recentItemUseTerminals.size() >= Capacity)
        m_recentItemUseTerminals.erase(m_recentItemUseTerminals.begin());
    m_recentItemUseTerminals.push_back(event);
}

void PartyBotEngine::NotifyItemUseTerminal(ItemUseTerminalEvent const& event) const {
    RememberItemUseTerminal(event);
    if (event.actionId && event.encounterId) {
        m_actionContinuationQueue.PruneExpired(event.occurredAtMs);
        m_actionContinuationQueue.ObserveItemUseTerminal(event);
        ReleaseReadyActionDependencies(event.occurredAtMs);
    }
    std::vector<std::shared_ptr<ItemUseTerminalListener>> const listeners =
        m_itemUseTerminalListeners;
    for (auto const& listener : listeners)
        if (listener)
            listener->OnItemUseTerminal(event);
}

ItemUseTrackerResult PartyBotEngine::BeginItemUse(
    ItemUseRequestDescriptor const& request, ItemUseId& itemUseId) {
    return m_itemUseAggregateTracker.Begin(request, itemUseId);
}

ItemUseTrackerResult PartyBotEngine::RegisterItemUseChild(
    ItemUseId itemUseId, std::uint8_t slotIndex, std::uint32_t spellId,
    bool triggered, ItemUseChildId& childId) {
    return m_itemUseAggregateTracker.RegisterChild(itemUseId, slotIndex, spellId, triggered, childId);
}

ItemUseTrackerResult PartyBotEngine::MarkItemUseSlotSkipped(
    ItemUseId itemUseId, std::uint8_t slotIndex) {
    return m_itemUseAggregateTracker.MarkSlotSkipped(itemUseId, slotIndex);
}

ItemUseTrackerResult PartyBotEngine::CloseItemUseDispatch(
    ItemUseId itemUseId, std::uint32_t nowMs) {
    ItemUseTerminalEvent event;
    ItemUseTrackerResult const result = m_itemUseAggregateTracker.CloseDispatch(itemUseId, nowMs, event);
    if (result == ItemUseTrackerResult::Completed)
        NotifyItemUseTerminal(event);
    return result;
}

ItemUseTrackerResult PartyBotEngine::RecordItemUseChildTerminal(
    ItemUseId itemUseId, ItemUseChildId childId, ItemUseChildStatus status, std::uint32_t nowMs) {
    ItemUseTerminalEvent event;
    ItemUseTrackerResult const result =
        m_itemUseAggregateTracker.RecordChildTerminal(itemUseId, childId, status, nowMs, event);
    if (result == ItemUseTrackerResult::Completed)
        NotifyItemUseTerminal(event);
    return result;
}

ItemUseTrackerResult PartyBotEngine::RecordItemUseMutation(ItemUseMutationEvent const& event) {
    return m_itemUseAggregateTracker.RecordMutation(event);
}

std::size_t PartyBotEngine::PruneExpiredItemUses(std::uint32_t nowMs) {
    std::vector<ItemUseTerminalEvent> expired;
    expired.reserve(ItemUseAggregateTracker::Capacity);
    std::size_t const count = m_itemUseAggregateTracker.PruneExpired(nowMs, expired);
    for (ItemUseTerminalEvent const& event : expired)
        NotifyItemUseTerminal(event);
    return count;
}

std::size_t PartyBotEngine::ExpireAllItemUses(std::uint32_t nowMs) {
    std::vector<ItemUseTerminalEvent> expired;
    expired.reserve(ItemUseAggregateTracker::Capacity);
    std::size_t const count = m_itemUseAggregateTracker.ExpireAll(nowMs, expired);
    for (ItemUseTerminalEvent const& event : expired)
        NotifyItemUseTerminal(event);
    return count;
}

bool PartyBotEngine::PopItemUseMutationEvent(ItemUseMutationEvent& event) {
    return m_itemUseAggregateTracker.PopMutationEvent(event);
}

bool PartyBotEngine::AddPointMovementTerminalListener(
    std::shared_ptr<PointMovementTerminalListener> listener) {
    if (!listener || m_pointMovementTerminalListeners.size() >= 32)
        return false;
    m_pointMovementTerminalListeners.push_back(std::move(listener));
    return true;
}

void PartyBotEngine::NotifyPointMovementTerminal(
    PointMovementTerminalEvent const& event) const {
    RememberPointMovementTerminal(event);
    m_actionContinuationQueue.PruneExpired(event.occurredAtMs);
    m_actionContinuationQueue.ObservePointMovementTerminal(event);
    ReleaseReadyActionDependencies(event.occurredAtMs);

    std::vector<std::shared_ptr<PointMovementTerminalListener>> const listeners =
        m_pointMovementTerminalListeners;
    for (auto const& listener : listeners)
        if (listener)
            listener->OnPointMovementTerminal(event);
}

void PartyBotEngine::AddMultiplier(std::shared_ptr<Multiplier> multiplier) {
    if (multiplier) m_multipliers.push_back(std::move(multiplier));
}
bool PartyBotEngine::InvalidateValue(std::string const& name) const {
    return m_valueCache.Invalidate(name);
}
void PartyBotEngine::InvalidateAllValues() const {
    m_valueCache.InvalidateAll();
}
void PartyBotEngine::InvalidateDecisionState() const {
    m_valueCache.InvalidateAll();
    m_triggerScheduler.InvalidateAll();
}
void PartyBotEngine::ResetDecisionState() const {
    m_valueCache.InvalidateAll();
    m_triggerScheduler.Clear();
    m_pendingActionQueue.Clear();
    m_actionContinuationQueue.Clear();
    m_recentCoreSpellTerminals.clear();
    m_recentActionResults.clear();
    m_recentPointMovementTerminals.clear();
    m_recentItemUseTerminals.clear();
    m_itemUseAggregateTracker.Clear();
}
bool PartyBotEngine::InvalidateTrigger(std::string const& strategyName,
                                       std::string const& triggerName) const {
    if (strategyName.empty() || triggerName.empty()) return false;
    return m_triggerScheduler.Invalidate(strategyName + "/" + triggerName);
}
void PartyBotEngine::InvalidateAllTriggers() const {
    m_triggerScheduler.InvalidateAll();
}
std::shared_ptr<Action> PartyBotEngine::FindAction(std::string const& name) const {
    auto itr = m_actions.find(name);
    return itr == m_actions.end() ? std::shared_ptr<Action>() : itr->second;
}
CandidateEvaluation PartyBotEngine::EvaluateCandidate(
    DecisionContext const& context, ActionCandidate candidate) const {
    CandidateEvaluation evaluation;
    evaluation.candidate = std::move(candidate);
    ActionCandidate const& evaluatedCandidate = evaluation.candidate;
    std::shared_ptr<Action> action = FindAction(evaluatedCandidate.actionName);
    if (!action) {
        evaluation.status = CandidateStatus::RejectedMissingAction;
        evaluation.reason = "action_not_registered";
        return evaluation;
    }
    if (!std::isfinite(evaluatedCandidate.basePriority)) {
        evaluation.status = CandidateStatus::RejectedInvalidPriority;
        evaluation.reason = "non_finite_base_priority";
        return evaluation;
    }
    if (!action->IsPossible(context, evaluatedCandidate, evaluation.reason)) {
        evaluation.status = CandidateStatus::RejectedImpossible;
        if (evaluation.reason.empty()) evaluation.reason = "action_not_possible";
        return evaluation;
    }
    evaluation.reason.clear();
    if (!action->IsUseful(context, evaluatedCandidate, evaluation.reason)) {
        evaluation.status = CandidateStatus::RejectedUseless;
        if (evaluation.reason.empty()) evaluation.reason = "action_not_useful";
        return evaluation;
    }
    evaluation.threatImpact = action->EstimateThreatImpact(context, evaluatedCandidate);
    if (!IsWellFormedThreatImpactEstimate(evaluation.threatImpact) ||
        evaluation.threatImpact.snapshotEpoch != context.snapshot.epoch) {
        evaluation.status = CandidateStatus::RejectedThreatUnknown;
        evaluation.reason = "threat_impact_estimate_invalid_or_stale";
        return evaluation;
    }

    float priority = evaluatedCandidate.basePriority;
    for (auto const& multiplier : m_multipliers) {
        if (!multiplier) continue;
        float const factor = multiplier->GetValue(context, evaluatedCandidate);
        if (!std::isfinite(factor) || factor <= 0.0f) {
            evaluation.status = CandidateStatus::RejectedMultiplier;
            evaluation.reason = multiplier->GetName();
            if (evaluation.reason.empty()) evaluation.reason = "multiplier_veto";
            return evaluation;
        }
        priority *= factor;
    }
    if (!std::isfinite(priority)) {
        evaluation.status = CandidateStatus::RejectedInvalidPriority;
        evaluation.reason = "non_finite_final_priority";
        return evaluation;
    }
    evaluation.candidate.finalPriority = priority;
    evaluation.status = CandidateStatus::NotSelected;
    evaluation.reason.clear();
    return evaluation;
}

PendingActionEnqueueResult PartyBotEngine::QueuePendingAction(
    DecisionContext const& context, ActionCandidate const& candidate) const {
    std::shared_ptr<Action> action = FindAction(candidate.actionName);
    if (!action)
        return PendingActionEnqueueResult::ActionNotRegistered;
    std::uint32_t const lifetimeMs = action->GetPendingLifetimeMs();
    if (!lifetimeMs || lifetimeMs > PendingActionQueue::MaxLifetimeMs)
        return PendingActionEnqueueResult::LifetimeDisabled;
    if (!context.snapshot.groupId || !context.bot.guid ||
        context.snapshot.mapId != context.bot.mapId ||
        context.snapshot.instanceId != context.bot.instanceId)
        return PendingActionEnqueueResult::Invalid;

    DecisionContext evaluationContext(
        context.snapshot, context.bot, context.coordinator, context.encounter, context.nowMs,
        context.reservationTrace,
        context.valueCache ? context.valueCache : &m_valueCache,
        context.engineActionObserver, this, context.coreActionRuntime);
    CandidateEvaluation evaluation = EvaluateCandidate(evaluationContext, candidate);
    if (evaluation.status != CandidateStatus::NotSelected)
        return PendingActionEnqueueResult::NotEligible;

    PendingActionQueue::Context pendingContext;
    pendingContext.groupId = context.snapshot.groupId;
    pendingContext.mapId = context.snapshot.mapId;
    pendingContext.instanceId = context.snapshot.instanceId;
    pendingContext.botGuid = context.bot.guid;
    pendingContext.encounterId = context.encounter.encounterId;
    pendingContext.encounterActive = context.encounter.active;
    pendingContext.scoped = true;
    return m_pendingActionQueue.Enqueue(
        evaluation.candidate, context.nowMs, lifetimeMs, pendingContext);
}

std::size_t PartyBotEngine::QueueSelectedActions(
    DecisionContext const& context, DecisionReport& report) const {
    std::size_t queued = 0;
    for (std::size_t index : report.selectedIndices) {
        if (index >= report.candidates.size())
            continue;
        CandidateEvaluation& evaluation = report.candidates[index];
        if (evaluation.status != CandidateStatus::Selected)
            continue;
        std::shared_ptr<Action> action = FindAction(evaluation.candidate.actionName);
        if (!action || !action->GetPendingLifetimeMs())
            continue;

        PendingActionEnqueueResult const result =
            QueuePendingAction(context, evaluation.candidate);
        if (result == PendingActionEnqueueResult::Queued ||
            result == PendingActionEnqueueResult::UpdatedExisting) {
            evaluation.status = CandidateStatus::Queued;
            evaluation.actionResult = ActionResult::NotAttempted;
            evaluation.reason = result == PendingActionEnqueueResult::Queued
                ? "pending_action_queued" : "pending_action_refreshed";
            ++queued;
        } else {
            evaluation.status = CandidateStatus::ExecutionFailed;
            evaluation.actionResult = ActionResult::Failed;
            switch (result) {
                case PendingActionEnqueueResult::Full:
                    evaluation.reason = "pending_queue_full";
                    break;
                case PendingActionEnqueueResult::Invalid:
                    evaluation.reason = "pending_queue_invalid";
                    break;
                case PendingActionEnqueueResult::ActionNotRegistered:
                    evaluation.reason = "pending_action_not_registered";
                    break;
                case PendingActionEnqueueResult::LifetimeDisabled:
                    evaluation.reason = "pending_action_lifetime_invalid";
                    break;
                case PendingActionEnqueueResult::NotEligible:
                    evaluation.reason = "pending_action_not_eligible";
                    break;
                case PendingActionEnqueueResult::Queued:
                case PendingActionEnqueueResult::UpdatedExisting:
                    evaluation.reason = "pending_queue_unexpected_result";
                    break;
            }
        }
    }
    return queued;
}

PendingActionDispatchSummary PartyBotEngine::ExecutePendingActions(
    DecisionContext& context, std::size_t maxActionsPerDispatch,
    std::uint32_t blockedChannelMask) const {
    PendingActionDispatchSummary summary;
    summary.expiredContinuations = m_actionContinuationQueue.PruneExpired(context.nowMs);
    if (!maxActionsPerDispatch)
        return summary;
    maxActionsPerDispatch = std::min<std::size_t>(maxActionsPerDispatch, 8);
    DecisionContext executionContext(
        context.snapshot, context.bot, context.coordinator, context.encounter, context.nowMs,
        context.reservationTrace,
        context.valueCache ? context.valueCache : &m_valueCache,
        context.engineActionObserver, this, context.coreActionRuntime);
    PendingActionQueue::Context currentContext;
    currentContext.groupId = executionContext.snapshot.groupId;
    currentContext.mapId = executionContext.snapshot.mapId;
    currentContext.instanceId = executionContext.snapshot.instanceId;
    currentContext.botGuid = executionContext.bot.guid;
    currentContext.encounterId = executionContext.encounter.encounterId;
    currentContext.encounterActive = executionContext.encounter.active;
    currentContext.scoped = true;

    struct PendingWork {
        PendingActionQueue::Entry entry;
        CandidateEvaluation evaluation;
    };
    std::vector<PendingWork> work;
    work.reserve(PendingActionQueue::Capacity);
    summary.expired = m_pendingActionQueue.PruneExpired(executionContext.nowMs);
    PendingActionQueue::Entry entry;
    while (m_pendingActionQueue.PopNext(executionContext.nowMs, entry)) {
        ++summary.dequeued;
        PendingActionQueue::Context const& oldContext = entry.context;
        if (!oldContext.scoped ||
            oldContext.groupId != currentContext.groupId ||
            oldContext.mapId != currentContext.mapId ||
            oldContext.instanceId != currentContext.instanceId ||
            oldContext.botGuid != currentContext.botGuid ||
            oldContext.encounterId != currentContext.encounterId ||
            oldContext.encounterActive != currentContext.encounterActive) {
            ++summary.staleContext;
            continue;
        }
        CandidateEvaluation evaluation =
            EvaluateCandidate(executionContext, entry.candidate);
        if (evaluation.status != CandidateStatus::NotSelected) {
            ++summary.rejected;
            summary.completedCandidates.push_back(evaluation);
            continue;
        }
        PendingWork item;
        item.entry = entry;
        item.evaluation = std::move(evaluation);
        // Fairness compares against the currently revalidated priority, not
        // the potentially stale value captured when the action was enqueued.
        item.entry.priority = item.evaluation.candidate.finalPriority;
        work.push_back(std::move(item));
    }

    std::stable_sort(work.begin(), work.end(),
        [&executionContext](PendingWork const& left, PendingWork const& right) {
            // Keep the same age-promotion ordering as PendingActionQueue::PopNext.
            // This post-revalidation sort must not undo the fairness decision.
            return PendingActionQueue::ComesBefore(
                left.entry, right.entry, executionContext.nowMs);
        });

    DecisionReport report;
    report.snapshotEpoch = executionContext.snapshot.epoch;
    std::set<ActionChannel> occupiedChannels;
    for (std::uint32_t channel = 0;
         channel <= static_cast<std::uint32_t>(ActionChannel::Utility); ++channel) {
        if (blockedChannelMask & (1u << channel))
            occupiedChannels.insert(static_cast<ActionChannel>(channel));
    }
    ThreatImpactTotals selectedThreatInReport;
    auto defer = [&](PendingWork& item) {
        item.entry.candidate = item.evaluation.candidate;
        item.entry.priority = item.evaluation.candidate.finalPriority;
        if (m_pendingActionQueue.Requeue(item.entry, executionContext.nowMs))
            ++summary.requeued;
        else
            ++summary.queueFull;
    };

    for (PendingWork& item : work) {
        if (report.selectedIndices.size() >= maxActionsPerDispatch ||
            occupiedChannels.find(item.evaluation.candidate.channel) !=
                occupiedChannels.end()) {
            defer(item);
            continue;
        }
        ThreatImpactBudgetResult const threatBudget = AssessThreatImpactBudget(
            executionContext.snapshot, item.evaluation.threatImpact,
            executionContext.coordinator, executionContext.nowMs, 250,
            &selectedThreatInReport);
        if (threatBudget.status != ThreatImpactBudgetStatus::Safe) {
            // Temporary headroom/reservation changes may make this safe later;
            // requeue only until the original TTL and never bypass the budget.
            defer(item);
            continue;
        }
        item.evaluation.status = CandidateStatus::Selected;
        std::size_t const index = report.candidates.size();
        report.candidates.push_back(std::move(item.evaluation));
        report.selectedIndices.push_back(index);
        occupiedChannels.insert(report.candidates.back().candidate.channel);
    }

    summary.selected = report.selectedIndices.size();
    if (!report.selectedIndices.empty())
        ExecuteSelected(context, report);
    for (CandidateEvaluation const& evaluation : report.candidates) {
        if (evaluation.status == CandidateStatus::Executed) {
            ++summary.executed;
            summary.completedCandidates.push_back(evaluation);
        } else if (evaluation.status == CandidateStatus::ExecutionFailed) {
            ++summary.failed;
            summary.completedCandidates.push_back(evaluation);
        }
    }

    // Dispatching or deferring work above may have freed pending-queue slots.
    // Retry continuations that were already terminal but previously backpressured.
    ReleaseReadyActionDependencies(executionContext.nowMs);
    return summary;
}

PendingActionDispatchSummary PartyBotEngine::ExecuteDecisionCycle(
    DecisionContext& context, DecisionReport& report) const {
    // TTL-enabled current decisions enter the pending queue first. Immediate
    // actions then reserve their channels and share the eight-action tick cap.
    PendingActionDispatchSummary summary;
    summary.expiredContinuations = m_actionContinuationQueue.PruneExpired(context.nowMs);
    summary.newlyQueued = QueueSelectedActions(context, report);

    std::uint32_t blockedChannelMask = 0;
    std::size_t immediateSelected = 0;
    for (std::size_t index : report.selectedIndices) {
        if (index >= report.candidates.size())
            continue;
        CandidateEvaluation const& evaluation = report.candidates[index];
        if (evaluation.status != CandidateStatus::Selected)
            continue;
        ++immediateSelected;
        blockedChannelMask |= 1u << static_cast<std::uint32_t>(
            evaluation.candidate.channel);
    }

    if (immediateSelected)
        ExecuteSelected(context, report);

    std::size_t const pendingBudget =
        8 - std::min<std::size_t>(immediateSelected, 8);
    if (pendingBudget) {
        PendingActionDispatchSummary pending =
            ExecutePendingActions(context, pendingBudget, blockedChannelMask);
        summary.expired += pending.expired;
        summary.expiredContinuations += pending.expiredContinuations;
        summary.dequeued += pending.dequeued;
        summary.staleContext += pending.staleContext;
        summary.rejected += pending.rejected;
        summary.requeued += pending.requeued;
        summary.queueFull += pending.queueFull;
        summary.selected += pending.selected;
        summary.executed += pending.executed;
        summary.failed += pending.failed;
        summary.completedCandidates.insert(summary.completedCandidates.end(),
            pending.completedCandidates.begin(), pending.completedCandidates.end());
    }

    auto sameIdentity = [](ActionCandidate const& left, ActionCandidate const& right) {
        return left.actionName == right.actionName &&
            left.targetGuid == right.targetGuid &&
            left.spellId == right.spellId &&
            left.itemGuid == right.itemGuid &&
            left.itemEntry == right.itemEntry &&
            left.itemPosition == right.itemPosition &&
            left.itemSpellSlot == right.itemSpellSlot &&
            left.hostileAssignmentKind == right.hostileAssignmentKind &&
            left.hostileLeaseId == right.hostileLeaseId &&
            left.channel == right.channel &&
            left.hasDestination == right.hasDestination &&
            (!left.hasDestination ||
                (left.destinationX == right.destinationX &&
                 left.destinationY == right.destinationY &&
                 left.destinationZ == right.destinationZ));
    };
    for (CandidateEvaluation const& completed : summary.completedCandidates) {
        for (std::size_t index : report.selectedIndices) {
            if (index >= report.candidates.size())
                continue;
            CandidateEvaluation& source = report.candidates[index];
            if (source.status != CandidateStatus::Queued ||
                !sameIdentity(source.candidate, completed.candidate))
                continue;
            source = completed;
            break;
        }
    }
    return summary;
}

DecisionReport PartyBotEngine::Evaluate(DecisionContext const& context) const {
    DecisionContext evaluationContext(
        context.snapshot, context.bot, context.coordinator, context.encounter, context.nowMs,
        context.reservationTrace,
        context.valueCache ? context.valueCache : &m_valueCache,
        context.engineActionObserver, this, context.coreActionRuntime);
    DecisionReport report;
    report.snapshotEpoch = evaluationContext.snapshot.epoch;
    auto retainTriggerEvaluation = [&report](TriggerEvaluation&& observation) {
        if (report.triggerEvaluations.size() < DecisionReport::MaxTriggerEvaluations)
            report.triggerEvaluations.push_back(std::move(observation));
        else
            ++report.omittedTriggerEvaluations;
    };
    for (auto const& strategy : m_strategies) {
        if (!strategy) continue;
        for (auto const& trigger : strategy->GetTriggers()) {
            if (!trigger) continue;
            TriggerEvaluation observation;
            observation.strategyName = strategy->GetName();
            observation.triggerName = trigger->GetName();
            observation.intervalMs = trigger->GetCheckIntervalMs();
            std::string const triggerKey = strategy->GetName() + "/" + trigger->GetName();
            if (!m_triggerScheduler.ShouldEvaluate(
                    triggerKey, observation.intervalMs, evaluationContext.nowMs)) {
                observation.status = TriggerEvaluationStatus::CadenceSkipped;
                retainTriggerEvaluation(std::move(observation));
                continue;
            }
            if (!trigger->IsActive(evaluationContext)) {
                observation.status = TriggerEvaluationStatus::Inactive;
                retainTriggerEvaluation(std::move(observation));
                continue;
            }
            observation.status = TriggerEvaluationStatus::Active;
            std::vector<ActionCandidate> candidates;
            trigger->CollectCandidates(evaluationContext, candidates);
            observation.candidateCount = static_cast<std::uint32_t>(
                std::min<std::size_t>(candidates.size(),
                    std::numeric_limits<std::uint32_t>::max()));
            retainTriggerEvaluation(std::move(observation));
            for (auto const& candidate : candidates) {
                ActionCandidate evaluatedCandidate = candidate;
                if (evaluatedCandidate.strategyName.empty())
                    evaluatedCandidate.strategyName = strategy->GetName();
                evaluatedCandidate.triggerName = trigger->GetName();
                report.candidates.push_back(
                    EvaluateCandidate(evaluationContext, std::move(evaluatedCandidate)));
            }
        }
    }
    std::vector<std::size_t> eligible;
    for (std::size_t i = 0; i < report.candidates.size(); ++i)
        if (report.candidates[i].status == CandidateStatus::NotSelected) eligible.push_back(i);
    std::stable_sort(eligible.begin(), eligible.end(), [&report](std::size_t a, std::size_t b) {
        return report.candidates[a].candidate.finalPriority > report.candidates[b].candidate.finalPriority;
    });
    std::set<ActionChannel> occupiedChannels;
    ThreatImpactTotals selectedThreatInReport;
    for (std::size_t index : eligible) {
        CandidateEvaluation& evaluation = report.candidates[index];
        if (occupiedChannels.find(evaluation.candidate.channel) != occupiedChannels.end()) {
            evaluation.reason = "lower_priority_same_channel";
            continue;
        }

        ThreatImpactBudgetResult const threatBudget = AssessThreatImpactBudget(
            evaluationContext.snapshot, evaluation.threatImpact, evaluationContext.coordinator,
            evaluationContext.nowMs, 250, &selectedThreatInReport);
        if (threatBudget.status == ThreatImpactBudgetStatus::Unknown) {
            evaluation.status = CandidateStatus::RejectedThreatUnknown;
            evaluation.reason = threatBudget.reason;
            continue;
        }
        if (threatBudget.status == ThreatImpactBudgetStatus::Exceeded) {
            evaluation.status = CandidateStatus::RejectedThreatBudget;
            evaluation.reason = threatBudget.reason;
            continue;
        }

        // Acquire ownership only for the candidate that wins this Bot's
        // current arbitration slot. A failed claim leaves the channel open so
        // this Tank can try its next eligible add instead of hoarding targets.
        if (evaluation.candidate.hostileAssignmentKind != 0xff)
        {
            HostileAssignmentKind const kind =
                static_cast<HostileAssignmentKind>(
                    evaluation.candidate.hostileAssignmentKind);
            bool const assigned = evaluationContext.coordinator.TryAssignHostile(
                evaluation.candidate.targetGuid,
                evaluationContext.bot.guid, kind,
                evaluationContext.snapshot,
                evaluationContext.nowMs + 3000u,
                evaluationContext.nowMs);
            HostileOwnershipLease lease;
            bool const acquired = assigned &&
                evaluationContext.coordinator.GetHostileAssignment(
                    evaluation.candidate.targetGuid,
                    evaluationContext.nowMs, lease) &&
                lease.ownerGuid == evaluationContext.bot.guid &&
                lease.kind == kind && lease.leaseId != 0;
            if (!acquired)
            {
                evaluation.status = CandidateStatus::RejectedImpossible;
                evaluation.reason = "hostile_ownership_conflict_or_invalid";
                continue;
            }
            evaluation.candidate.hostileLeaseId = lease.leaseId;
        }

        occupiedChannels.insert(evaluation.candidate.channel);
        evaluation.status = CandidateStatus::Selected;
        report.selectedIndices.push_back(index);
    }
    return report;
}
void PartyBotEngine::ExecuteSelected(DecisionContext& context, DecisionReport& report) const {
    DecisionContext executionContext(
        context.snapshot, context.bot, context.coordinator, context.encounter, context.nowMs,
        context.reservationTrace,
        context.valueCache ? context.valueCache : &m_valueCache,
        context.engineActionObserver, this, context.coreActionRuntime);
    auto recordReservation = [&executionContext](ReservationTraceEvent const& event) {
        if (executionContext.reservationTrace)
            executionContext.reservationTrace->RecordReservationEvent(executionContext, event);
    };
    auto recordAction = [this, &executionContext](
        CandidateEvaluation& evaluation, ActionId actionId,
        EngineActionTraceStage stage, bool attempted,
        ActionResult result, char const* reason) {
        if (executionContext.reservationTrace ||
            executionContext.engineActionObserver) {
            EngineActionTraceEvent event;
            event.stage = stage;
            event.actionId = actionId;
            event.encounterId = executionContext.encounter.encounterId;
            event.actionName = evaluation.candidate.actionName;
            event.targetGuid = evaluation.candidate.targetGuid;
            event.spellId = evaluation.candidate.spellId;
            event.channel = evaluation.candidate.channel;
            event.priority = evaluation.candidate.finalPriority;
            event.result = result;
            event.attempted = attempted;
            event.reason = reason ? reason : "none";
            if (executionContext.reservationTrace)
                executionContext.reservationTrace->RecordEngineActionEvent(executionContext, event);
            if (executionContext.engineActionObserver)
                executionContext.engineActionObserver->OnEngineActionEvent(event);
        }

        // Result listeners are policy hooks, not trace consumers: they receive
        // the same immutable event even when all diagnostic sinks are disabled.
        if (stage == EngineActionTraceStage::Result)
            NotifyActionResult(executionContext, evaluation, actionId,
                               attempted, result, reason);
    };

    // Materialize selected decisions into a bounded queue. The queue contains
    // indices only; all Core-facing validity, range, LOS, resource and threat
    // checks remain immediately before dispatch below.
    ActionQueue queue;
    for (std::size_t index : report.selectedIndices) {
        if (index >= report.candidates.size())
            continue;
        CandidateEvaluation& queued = report.candidates[index];
        if (queued.status != CandidateStatus::Selected)
            continue;
        if (!std::isfinite(queued.candidate.finalPriority) ||
            !queue.Push(index, queued.candidate.finalPriority)) {
            queued.status = CandidateStatus::ExecutionFailed;
            queued.actionResult = ActionResult::Failed;
            queued.reason = "action_queue_capacity_or_priority_rejected";
            ActionId const rejectedActionId = executionContext.coordinator.NextActionId();
            queued.actionId = rejectedActionId;
            queued.candidate.actionId = rejectedActionId;
            recordAction(queued, rejectedActionId, EngineActionTraceStage::Result,
                         false, ActionResult::Failed, queued.reason.c_str());
        }
    }

    ActionQueue::Entry queuedEntry;
    std::size_t processed = 0;
    std::size_t const maxActionsPerDispatch = 8;
    while (processed < maxActionsPerDispatch && queue.PopNext(queuedEntry)) {
        ++processed;
        std::size_t const index = queuedEntry.reportIndex;
        if (index >= report.candidates.size())
            continue;
        CandidateEvaluation& evaluation = report.candidates[index];
        if (evaluation.status != CandidateStatus::Selected)
            continue;

        // One coordinator-local ID identifies the logical Engine action whether
        // or not it creates a threat reservation. Reservation rows, when any,
        // reuse the same ID.
        ActionId const actionId = executionContext.coordinator.NextActionId();
        evaluation.actionId = actionId;
        evaluation.candidate.actionId = actionId;
        if (!actionId) {
            evaluation.status = CandidateStatus::ExecutionFailed;
            evaluation.actionResult = ActionResult::Failed;
            evaluation.reason = "engine_action_id_unavailable";
            recordAction(evaluation, 0, EngineActionTraceStage::Result,
                         false, ActionResult::Failed, evaluation.reason.c_str());
            continue;
        }

        std::shared_ptr<Action> action = FindAction(evaluation.candidate.actionName);
        if (!action) {
            evaluation.status = CandidateStatus::ExecutionFailed;
            evaluation.actionResult = ActionResult::Failed;
            evaluation.reason = "action_unregistered_before_execution";
            recordAction(evaluation, actionId, EngineActionTraceStage::Result,
                         false, ActionResult::Failed, evaluation.reason.c_str());
            continue;
        }

        // Recheck the action's exact estimate against current coordinator reservations
        // immediately before execution. New Engine mode never falls back to Legacy.
        ThreatImpactBudgetResult const threatBudget = AssessThreatImpactBudget(
            executionContext.snapshot, evaluation.threatImpact, executionContext.coordinator,
            executionContext.nowMs, 250, nullptr);
        if (threatBudget.status != ThreatImpactBudgetStatus::Safe) {
            if (threatBudget.status == ThreatImpactBudgetStatus::Exceeded) {
                ReservationTraceEvent event;
                event.stage = ReservationTraceStage::BudgetVeto;
                event.ownerGuid = executionContext.bot.guid;
                event.threatOwnerGuid = threatBudget.threatOwnerGuid;
                event.hostileGuid = threatBudget.hostileGuid;
                event.threatPoints = static_cast<float>(threatBudget.candidateThreat);
                event.rawHeadroom = threatBudget.rawHeadroom;
                event.alreadyReserved = threatBudget.alreadyReserved;
                event.reason = threatBudget.reason.c_str();
                recordReservation(event);
            }
            evaluation.status = CandidateStatus::ExecutionFailed;
            evaluation.actionResult = ActionResult::Failed;
            evaluation.reason = threatBudget.reason;
            recordAction(evaluation, actionId, EngineActionTraceStage::Result,
                         false, ActionResult::Failed, evaluation.reason.c_str());
            continue;
        }

        bool hasThreatReservation = false;
        if (evaluation.threatImpact.completeness == ThreatImpactCompleteness::Complete) {
            ThreatImpactTotals totals;
            for (ThreatImpactEntry const& impact : evaluation.threatImpact.impacts) {
                if (impact.threatPoints > 0.0f)
                    totals[ThreatImpactKey(impact.hostileGuid, impact.threatOwnerGuid)] +=
                        static_cast<double>(impact.threatPoints);
            }

            if (!totals.empty()) {
                std::uint32_t const expiresAtMs =
                    executionContext.nowMs + evaluation.threatImpact.reservationDurationMs;
                bool reservationAccepted = true;
                std::uint32_t reservedRows = 0;
                for (auto const& entry : totals) {
                    ThreatReservation reservation;
                    reservation.ownerGuid = executionContext.bot.guid;
                    reservation.threatOwnerGuid = entry.first.second;
                    reservation.hostileGuid = entry.first.first;
                    reservation.actionId = actionId;
                    reservation.threatPoints = std::isfinite(entry.second) &&
                        entry.second <= static_cast<double>(std::numeric_limits<float>::max())
                        ? static_cast<float>(entry.second) : 0.0f;
                    reservation.expiresAtMs = expiresAtMs;

                    ReservationTraceEvent attempt;
                    attempt.stage = ReservationTraceStage::Attempt;
                    attempt.actionId = actionId;
                    attempt.ownerGuid = reservation.ownerGuid;
                    attempt.threatOwnerGuid = reservation.threatOwnerGuid;
                    attempt.hostileGuid = reservation.hostileGuid;
                    attempt.threatPoints = reservation.threatPoints;
                    attempt.expiresAtMs = expiresAtMs;
                    attempt.reason = "execute_selected";
                    recordReservation(attempt);

                    bool const validThreat = std::isfinite(entry.second) &&
                        entry.second > 0.0 &&
                        entry.second <= static_cast<double>(std::numeric_limits<float>::max());
                    bool const accepted = validThreat &&
                        executionContext.coordinator.TryReserveThreatImpact(
                            reservation, executionContext.nowMs);

                    ReservationTraceEvent result;
                    result.stage = ReservationTraceStage::Result;
                    result.actionId = actionId;
                    result.ownerGuid = reservation.ownerGuid;
                    result.threatOwnerGuid = reservation.threatOwnerGuid;
                    result.hostileGuid = reservation.hostileGuid;
                    result.threatPoints = reservation.threatPoints;
                    result.expiresAtMs = expiresAtMs;
                    result.accepted = accepted;
                    result.reason = !validThreat ? "invalid_threat_reservation_row" :
                        (accepted ? "coordinator_accepted" : "coordinator_rejected");
                    recordReservation(result);

                    if (!accepted) {
                        reservationAccepted = false;
                        break;
                    }
                    ++reservedRows;
                }

                if (!reservationAccepted) {
                    executionContext.coordinator.ReleaseThreatAction(actionId);
                    ReservationTraceEvent release;
                    release.stage = ReservationTraceStage::Release;
                    release.actionId = actionId;
                    release.ownerGuid = executionContext.bot.guid;
                    release.reservationRows = reservedRows;
                    release.reason = "partial_acquire_rollback";
                    recordReservation(release);
                    evaluation.status = CandidateStatus::ExecutionFailed;
                    evaluation.actionResult = ActionResult::Failed;
                    evaluation.reason = "threat_reservation_failed";
                    recordAction(evaluation, actionId, EngineActionTraceStage::Result,
                                 false, ActionResult::Failed, evaluation.reason.c_str());
                    continue;
                }

                hasThreatReservation = true;
                evaluation.threatActionId = actionId;
                evaluation.candidate.threatActionId = actionId;
            }
        }

        // This event brackets the synchronous adapter call. A successful result
        // means Action::Execute returned Success, not that a later spell/movement
        // effect necessarily completed; Core terminal events remain separate.
        recordAction(evaluation, actionId, EngineActionTraceStage::Attempt,
                     true, ActionResult::NotAttempted, "adapter_dispatch");
        ActionExecutionResult const execution =
            action->ExecuteDetailed(executionContext, evaluation.candidate);
        evaluation.actionResult = execution.result;
        if (evaluation.actionResult == ActionResult::Success) {
            evaluation.status = CandidateStatus::Executed;
            evaluation.reason = execution.reason;
            char const* reason = evaluation.reason.empty()
                ? "adapter_returned_success" : evaluation.reason.c_str();
            recordAction(evaluation, actionId, EngineActionTraceStage::Result,
                         true, evaluation.actionResult, reason);
        } else {
            evaluation.reason = execution.reason.empty()
                ? "action_execution_not_successful" : execution.reason;
            if (hasThreatReservation) {
                executionContext.coordinator.ReleaseThreatAction(actionId);
                ReservationTraceEvent release;
                release.stage = ReservationTraceStage::Release;
                release.actionId = actionId;
                release.ownerGuid = executionContext.bot.guid;
                release.reason = "action_execution_failed";
                release.reservationRows = static_cast<std::uint32_t>(
                    evaluation.threatImpact.impacts.size());
                recordReservation(release);
            }
            evaluation.status = CandidateStatus::ExecutionFailed;
            if (evaluation.reason.empty())
                evaluation.reason = "action_execution_not_successful";
            recordAction(evaluation, actionId, EngineActionTraceStage::Result,
                         true, evaluation.actionResult, evaluation.reason.c_str());
        }
    }
}
} // namespace PartyBotEngine
