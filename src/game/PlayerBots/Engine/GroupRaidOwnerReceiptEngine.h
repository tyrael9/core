#ifndef MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H
#define MANGOS_PARTYBOT_GROUP_RAID_OWNER_RECEIPT_ENGINE_H

#include "GroupRaidAssignmentAuthority.h"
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
    GroupRaid::Guid expectedOwnerGuid,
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

// This adapter is the Engine-owned registry boundary for addressed owner
// receipts. Hosts supply only Group/owner identity and the current tick; no
// authority or registry handle escapes into the owning-Map host.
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
