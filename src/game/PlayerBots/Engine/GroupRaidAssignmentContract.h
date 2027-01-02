#ifndef MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_CONTRACT_H
#define MANGOS_PARTYBOT_GROUP_RAID_ASSIGNMENT_CONTRACT_H

#include "GroupRaidEncounterObjectiveContract.h"

#include <cstdint>
#include <limits>

namespace PartyBotEngine {
namespace GroupRaid {

enum class AssignmentState : std::uint8_t
{
    Proposed,
    Assigned,
    Transferred,
    InFlight,
    Satisfied,
    Rejected,
    Failed,
    Interrupted,
    Expired,
    Cancelled
};

inline bool IsValidAssignmentState(AssignmentState state)
{
    return state == AssignmentState::Proposed ||
        state == AssignmentState::Assigned ||
        state == AssignmentState::Transferred ||
        state == AssignmentState::InFlight ||
        state == AssignmentState::Satisfied ||
        state == AssignmentState::Rejected ||
        state == AssignmentState::Failed ||
        state == AssignmentState::Interrupted ||
        state == AssignmentState::Expired ||
        state == AssignmentState::Cancelled;
}

enum class AssignmentEventKind : std::uint8_t
{
    Assign,
    Start,
    Succeed,
    Reject,
    Fail,
    Interrupt,
    Expire,
    Cancel,
    Transfer,
    RenewLease,
    // Bind one genuine Core-dispatched action to the addressed InFlight row.
    BindAction,
    // Core action terminals are nested execution facts. They do not complete
    // the longer-lived Group/Raid responsibility or release its global slot.
    CoreActionSucceeded,
    CoreActionFailed,
    CoreActionInterrupted,
    CoreActionRejected,
    // Authority-only objective settlement driven by validated positive
    // Group/Raid evidence. It is never accepted through owner/event ingress.
    SatisfyByEvidence
};

enum class CoreActionOutcome : std::uint8_t
{
    None,
    Succeeded,
    Failed,
    Interrupted,
    Rejected
};

inline bool IsValidCoreActionOutcome(CoreActionOutcome outcome)
{
    return outcome == CoreActionOutcome::None ||
        outcome == CoreActionOutcome::Succeeded ||
        outcome == CoreActionOutcome::Failed ||
        outcome == CoreActionOutcome::Interrupted ||
        outcome == CoreActionOutcome::Rejected;
}

inline CoreActionOutcome CoreActionOutcomeForEvent(AssignmentEventKind kind)
{
    switch (kind)
    {
        case AssignmentEventKind::CoreActionSucceeded:
            return CoreActionOutcome::Succeeded;
        case AssignmentEventKind::CoreActionFailed:
            return CoreActionOutcome::Failed;
        case AssignmentEventKind::CoreActionInterrupted:
            return CoreActionOutcome::Interrupted;
        case AssignmentEventKind::CoreActionRejected:
            return CoreActionOutcome::Rejected;
        default:
            return CoreActionOutcome::None;
    }
}

enum class AssignmentApplyResult : std::uint8_t
{
    Applied,
    Duplicate,
    InvalidIdentity,
    WrongGroup,
    StaleMembership,
    StaleEncounter,
    StaleAssignmentId,
    StaleAssignmentGeneration,
    MissingOwner,
    WrongOwner,
    IllegalTransition,
    NotExpired,
    GenerationExhausted,
    InvalidState,
    InvalidNewOwner,
    InvalidLease,
    StaleLease,
    WrongAction,
    StaleObjective
};

// Candidate and renewal leases are deliberately short. Renewal must be
// owner-originated, keep the same assignment generation, and extend no farther
// than this bound beyond the owner's current Core tick.
static const std::uint32_t MaxAssignmentLeaseDurationMs = 5000u;

struct AssignmentRecord
{
    GroupIdentity group;
    MembershipGeneration membership;
    bool hasEncounter = false;
    EncounterIdentity encounter;
    bool hasObjective = false;
    EncounterObjectiveIdentity objective;
    AssignmentId id;
    AssignmentGeneration generation;
    ObservationEpoch sourceObservationEpoch;
    Guid ownerGuid = 0;
    // One optional genuine Core action may be bound to this InFlight assignment.
    std::uint64_t executionActionId = 0;
    Guid executionTargetGuid = 0;
    std::uint32_t executionSpellId = 0;
    // The most recent nested Core action result is retained for exact replay
    // protection while the responsibility itself remains InFlight.
    std::uint64_t lastCoreActionId = 0;
    Guid lastCoreActionTargetGuid = 0;
    std::uint32_t lastCoreActionSpellId = 0;
    CoreActionOutcome lastCoreActionOutcome = CoreActionOutcome::None;
    AssignmentState state = AssignmentState::Proposed;
    bool hasExpiry = false;
    std::uint32_t expiresAtMs = 0;

    bool IsValid() const
    {
        return group.IsValid() && membership.IsValid() && id.IsValid() &&
            generation.IsValid() && sourceObservationEpoch.IsValid() &&
            IsValidAssignmentState(state) &&
            ((executionActionId == 0 && !executionTargetGuid && !executionSpellId) ||
             (executionActionId != 0 && executionTargetGuid && executionSpellId)) &&
            ((lastCoreActionId == 0 && !lastCoreActionTargetGuid &&
              !lastCoreActionSpellId && lastCoreActionOutcome == CoreActionOutcome::None) ||
             (lastCoreActionId != 0 && lastCoreActionTargetGuid &&
              lastCoreActionSpellId && lastCoreActionOutcome != CoreActionOutcome::None)) &&
            IsValidCoreActionOutcome(lastCoreActionOutcome) &&
            (!executionActionId || executionActionId != lastCoreActionId) &&
            (!hasEncounter || (encounter.IsValid() && encounter.group == group)) &&
            (hasObjective
                ? (hasEncounter && objective.IsValid() &&
                   objective.encounter == encounter)
                : objective.IsEmpty());
    }
};

struct AssignmentEvent
{
    AssignmentEventKind kind = AssignmentEventKind::Assign;
    GroupIdentity group;
    MembershipGeneration membership;
    bool hasEncounter = false;
    EncounterIdentity encounter;
    bool hasObjective = false;
    EncounterObjectiveIdentity objective;
    AssignmentId id;
    AssignmentGeneration generation;
    // Owner-originated events carry both the stable owner GUID and the exact
    // actor/session binding that produced the event. Zero actorGuid denotes
    // the global authority and must be paired with an invalid actorBinding.
    Guid actorGuid = 0;
    MemberBindingGeneration actorBinding;
    Guid newOwnerGuid = 0;
    // Exact Core Spell identity for BindAction and its terminal outcome.
    std::uint64_t actionId = 0;
    Guid actionTargetGuid = 0;
    std::uint32_t actionSpellId = 0;
    std::uint32_t nowMs = 0;
    std::uint32_t leaseUntilMs = 0;
};

inline bool InitializeAssignmentProposal(
    AssignmentRecord& record, GroupIdentity const& group,
    MembershipGeneration membership, bool hasEncounter,
    EncounterIdentity const& encounter, AssignmentId id,
    AssignmentGeneration generation, ObservationEpoch sourceObservationEpoch,
    bool hasExpiry, std::uint32_t expiresAtMs,
    EncounterObjectiveIdentity const& objective = EncounterObjectiveIdentity())
{
    if (!group.IsValid() || !membership.IsValid() || !id.IsValid() ||
        !generation.IsValid() || !sourceObservationEpoch.IsValid())
        return false;
    if (hasEncounter &&
        (!encounter.IsValid() || encounter.group != group))
        return false;
    if (objective.IsValid() &&
        (!hasEncounter || objective.encounter != encounter))
        return false;
    if (!objective.IsValid() && !objective.IsEmpty())
        return false;

    AssignmentRecord proposal;
    proposal.group = group;
    proposal.membership = membership;
    proposal.hasEncounter = hasEncounter;
    if (hasEncounter)
        proposal.encounter = encounter;
    proposal.hasObjective = objective.IsValid();
    proposal.objective = objective;
    proposal.id = id;
    proposal.generation = generation;
    proposal.sourceObservationEpoch = sourceObservationEpoch;
    proposal.state = AssignmentState::Proposed;
    proposal.hasExpiry = hasExpiry;
    proposal.expiresAtMs = expiresAtMs;
    record = proposal;
    return true;
}

inline bool IsActiveAssignmentState(AssignmentState state)
{
    return state == AssignmentState::Proposed ||
        state == AssignmentState::Assigned ||
        state == AssignmentState::Transferred ||
        state == AssignmentState::InFlight;
}

inline bool IsTerminalAssignmentState(AssignmentState state)
{
    return !IsActiveAssignmentState(state);
}

// Millisecond clocks are uint32_t Core timers. Use half-range serial arithmetic
// so a short deadline remains correct across the 32-bit timer wrap boundary.
inline bool AssignmentDeadlineReached(std::uint32_t nowMs,
                                      std::uint32_t deadlineMs)
{
    return static_cast<std::uint32_t>(nowMs - deadlineMs) <
        0x80000000u;
}

inline AssignmentApplyResult ApplyAssignmentEvent(
    AssignmentRecord& record, AssignmentEvent const& event)
{
    if (!record.IsValid())
        return AssignmentApplyResult::InvalidState;
    if (!event.group.IsValid() || !event.membership.IsValid() ||
        !event.id.IsValid() || !event.generation.IsValid())
        return AssignmentApplyResult::InvalidIdentity;

    if (event.group != record.group)
        return AssignmentApplyResult::WrongGroup;
    if (event.membership != record.membership)
        return AssignmentApplyResult::StaleMembership;
    if (event.hasEncounter != record.hasEncounter ||
        (record.hasEncounter && event.encounter != record.encounter))
        return AssignmentApplyResult::StaleEncounter;
    if (event.hasObjective != record.hasObjective ||
        (record.hasObjective && event.objective != record.objective) ||
        (!record.hasObjective && !event.objective.IsEmpty()))
        return AssignmentApplyResult::StaleObjective;
    if (event.id != record.id)
        return AssignmentApplyResult::StaleAssignmentId;
    if (event.generation != record.generation)
        return AssignmentApplyResult::StaleAssignmentGeneration;

    bool const ownerMatches = record.ownerGuid != 0 &&
        event.actorGuid == record.ownerGuid;
    bool const authorityActor = event.actorGuid == 0;
    if (static_cast<std::uint8_t>(event.kind) >
        static_cast<std::uint8_t>(AssignmentEventKind::SatisfyByEvidence))
        return AssignmentApplyResult::IllegalTransition;

    // Core action results are nested under the longer-lived assignment. Keep
    // the last exact terminal so replay remains idempotent after the active
    // action binding is cleared and a successor action may be dispatched.
    bool const hasCoreActionTerminal =
        CoreActionOutcomeForEvent(event.kind) != CoreActionOutcome::None;
    bool const exactCurrentActionIdentity = record.executionActionId
        ? event.actionId == record.executionActionId &&
          event.actionTargetGuid == record.executionTargetGuid &&
          event.actionSpellId == record.executionSpellId
        : !event.actionId && !event.actionTargetGuid && !event.actionSpellId;
    bool const exactLastActionIdentity = record.lastCoreActionId &&
        event.actionId == record.lastCoreActionId &&
        event.actionTargetGuid == record.lastCoreActionTargetGuid &&
        event.actionSpellId == record.lastCoreActionSpellId;
    if (hasCoreActionTerminal && exactLastActionIdentity &&
        CoreActionOutcomeForEvent(event.kind) == record.lastCoreActionOutcome)
        return AssignmentApplyResult::Duplicate;
    if (event.kind == AssignmentEventKind::BindAction &&
        record.state == AssignmentState::InFlight && ownerMatches &&
        record.executionActionId && exactCurrentActionIdentity)
        return AssignmentApplyResult::Duplicate;
    if ((event.kind == AssignmentEventKind::Succeed &&
         record.state == AssignmentState::Satisfied && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Reject &&
         record.state == AssignmentState::Rejected &&
         (ownerMatches || authorityActor) && exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Fail &&
         record.state == AssignmentState::Failed && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Interrupt &&
         record.state == AssignmentState::Interrupted && ownerMatches &&
         exactCurrentActionIdentity) ||
        (event.kind == AssignmentEventKind::Expire &&
         record.state == AssignmentState::Expired && authorityActor) ||
        (event.kind == AssignmentEventKind::Cancel &&
         record.state == AssignmentState::Cancelled && authorityActor) ||
        (event.kind == AssignmentEventKind::SatisfyByEvidence &&
         record.state == AssignmentState::Satisfied && authorityActor &&
         record.hasObjective && !record.executionActionId))
        return AssignmentApplyResult::Duplicate;

    bool const isOwnerTerminal =
        event.kind == AssignmentEventKind::Succeed ||
        event.kind == AssignmentEventKind::Reject ||
        event.kind == AssignmentEventKind::Fail ||
        event.kind == AssignmentEventKind::Interrupt;
    // Assignment-level terminal events must be actionless. A Core Spell
    // terminal is recorded through the nested CoreAction* event kinds above;
    // it cannot directly satisfy/fail the longer-lived responsibility.
    if (isOwnerTerminal && (record.executionActionId || event.actionId ||
        event.actionTargetGuid || event.actionSpellId))
        return AssignmentApplyResult::WrongAction;
    if (hasCoreActionTerminal && !exactCurrentActionIdentity)
        return AssignmentApplyResult::WrongAction;

    switch (event.kind)
    {
        case AssignmentEventKind::Assign:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (record.state == AssignmentState::Assigned &&
                record.ownerGuid != 0 &&
                record.ownerGuid == event.newOwnerGuid)
                return AssignmentApplyResult::Duplicate;
            if (record.state != AssignmentState::Proposed)
                return AssignmentApplyResult::IllegalTransition;
            if (event.newOwnerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            record.ownerGuid = event.newOwnerGuid;
            record.state = AssignmentState::Assigned;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Start:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state == AssignmentState::InFlight)
                return AssignmentApplyResult::Duplicate;
            if (record.state != AssignmentState::Assigned &&
                record.state != AssignmentState::Transferred)
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::InFlight;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Succeed:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Satisfied;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::SatisfyByEvidence:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (!record.hasObjective)
                return AssignmentApplyResult::StaleObjective;
            if (record.executionActionId || event.actionId ||
                event.actionTargetGuid || event.actionSpellId)
                return AssignmentApplyResult::WrongAction;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Satisfied;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Reject:
            // The authority may reject a proposal before assignment. Once
            // addressed, only the exact owner may reject work it cannot safely
            // perform; another Bot cannot release the shared slot.
            if (authorityActor)
            {
                if (record.state == AssignmentState::Rejected)
                    return AssignmentApplyResult::Duplicate;
                if (record.state != AssignmentState::Proposed)
                    return AssignmentApplyResult::IllegalTransition;
            }
            else
            {
                if (!ownerMatches)
                    return AssignmentApplyResult::WrongOwner;
                if (record.state != AssignmentState::Assigned &&
                    record.state != AssignmentState::Transferred &&
                    record.state != AssignmentState::InFlight)
                    return AssignmentApplyResult::IllegalTransition;
            }
            record.state = AssignmentState::Rejected;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Fail:
        case AssignmentEventKind::Interrupt:
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!ownerMatches)
                return AssignmentApplyResult::WrongOwner;
            if (record.state != AssignmentState::Assigned &&
                record.state != AssignmentState::Transferred &&
                record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            record.state = event.kind == AssignmentEventKind::Fail
                ? AssignmentState::Failed : AssignmentState::Interrupted;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Expire:
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            if (!record.hasExpiry ||
                !AssignmentDeadlineReached(event.nowMs, record.expiresAtMs))
                return AssignmentApplyResult::NotExpired;
            record.state = AssignmentState::Expired;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Cancel:
            // Shared ownership is released only by the Group/Raid authority.
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            record.state = AssignmentState::Cancelled;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::Transfer:
            // Only the one Group/Raid authority may transfer shared ownership.
            if (!authorityActor)
                return AssignmentApplyResult::WrongOwner;
            if (record.ownerGuid == 0)
                return AssignmentApplyResult::MissingOwner;
            if (!IsActiveAssignmentState(record.state))
                return AssignmentApplyResult::IllegalTransition;
            if (event.newOwnerGuid == 0 ||
                event.newOwnerGuid == record.ownerGuid)
                return AssignmentApplyResult::InvalidNewOwner;
            if (record.generation.value ==
                std::numeric_limits<std::uint64_t>::max())
                return AssignmentApplyResult::GenerationExhausted;
            ++record.generation.value;
            record.ownerGuid = event.newOwnerGuid;
            // Action correlation belongs to the predecessor generation and
            // must not block a successor owner from binding its own Core action.
            record.executionActionId = 0;
            record.executionTargetGuid = 0;
            record.executionSpellId = 0;
            record.lastCoreActionId = 0;
            record.lastCoreActionTargetGuid = 0;
            record.lastCoreActionSpellId = 0;
            record.lastCoreActionOutcome = CoreActionOutcome::None;
            // The new owner has the live generation immediately; the explicit
            // Transferred state requires it to acknowledge execution via Start.
            record.state = AssignmentState::Transferred;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::RenewLease:
        {
            // Renewals are heartbeats, not new work: keep the same assignment
            // generation and require a strictly later, bounded deadline.
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight || !record.hasExpiry)
                return AssignmentApplyResult::IllegalTransition;
            if (AssignmentDeadlineReached(event.nowMs, record.expiresAtMs))
                return AssignmentApplyResult::StaleLease;

            std::uint32_t const requestedDuration =
                static_cast<std::uint32_t>(event.leaseUntilMs - event.nowMs);
            if (!requestedDuration ||
                requestedDuration > MaxAssignmentLeaseDurationMs)
                return AssignmentApplyResult::InvalidLease;

            std::uint32_t const currentRemaining =
                static_cast<std::uint32_t>(record.expiresAtMs - event.nowMs);
            if (requestedDuration == currentRemaining)
                return AssignmentApplyResult::Duplicate;
            if (requestedDuration < currentRemaining)
                return AssignmentApplyResult::StaleLease;

            record.expiresAtMs = event.leaseUntilMs;
            return AssignmentApplyResult::Applied;
        }

        case AssignmentEventKind::BindAction:
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight)
                return AssignmentApplyResult::IllegalTransition;
            if (!event.actionId || !event.actionTargetGuid || !event.actionSpellId ||
                record.executionActionId ||
                event.actionId == record.lastCoreActionId)
                return AssignmentApplyResult::WrongAction;
            record.executionActionId = event.actionId;
            record.executionTargetGuid = event.actionTargetGuid;
            record.executionSpellId = event.actionSpellId;
            return AssignmentApplyResult::Applied;

        case AssignmentEventKind::CoreActionSucceeded:
        case AssignmentEventKind::CoreActionFailed:
        case AssignmentEventKind::CoreActionInterrupted:
        case AssignmentEventKind::CoreActionRejected:
        {
            if (!ownerMatches)
                return record.ownerGuid ? AssignmentApplyResult::WrongOwner :
                    AssignmentApplyResult::MissingOwner;
            if (record.state != AssignmentState::InFlight ||
                !record.executionActionId || !exactCurrentActionIdentity)
                return AssignmentApplyResult::WrongAction;
            record.lastCoreActionId = record.executionActionId;
            record.lastCoreActionTargetGuid = record.executionTargetGuid;
            record.lastCoreActionSpellId = record.executionSpellId;
            record.lastCoreActionOutcome = CoreActionOutcomeForEvent(event.kind);
            // Clear only the completed action binding. The Group/Raid
            // responsibility remains InFlight and retains its global slot.
            record.executionActionId = 0;
            record.executionTargetGuid = 0;
            record.executionSpellId = 0;
            return AssignmentApplyResult::Applied;
        }
    }

    return AssignmentApplyResult::IllegalTransition;
}

} // namespace GroupRaid
} // namespace PartyBotEngine

#endif
