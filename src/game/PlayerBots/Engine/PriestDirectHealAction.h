#ifndef MANGOS_PARTYBOT_PRIEST_DIRECT_HEAL_ACTION_H
#define MANGOS_PARTYBOT_PRIEST_DIRECT_HEAL_ACTION_H

#include "CoreCommandAction.h"
#include "PriestHealingPolicy.h"
#include "GroupRaidAssignmentAuthority.h"
#include "GroupRosterRegistry.h"
#include "GroupRaidObservationRegistry.h"
#include <algorithm>

namespace PartyBotEngine
{
// Testable Core adapter for the first Priest direct-heal vertical slice.
// Its threat envelope intentionally remains Unknown until all relevant
// heal-triggered proc/secondary effects can be bounded; it is not registered
// by ProductionStrategies and therefore cannot cast through live NewEngine.
class PriestDirectHealAction final : public CoreCommandAction
{
public:
    // Vanilla player class IDs are stable protocol values; the policy layer
    // stays independent of Core's Common.h and can run in the pure test target.
    static constexpr std::uint8_t PriestClassId = 5;
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        ThreatImpactEstimate estimate;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "priest_direct_heal_core_runtime_unavailable";
        if (!context.coreActionRuntime)
            return estimate;

        estimate = context.coreActionRuntime->EstimateDirectHealThreatImpact(
            context.GetCoreCommandDirectHealThreatEstimateIdentity(
                candidate.targetGuid, candidate.spellId));
        if (!estimate.snapshotEpoch)
            estimate.snapshotEpoch = context.snapshot.epoch;
        if (estimate.reason.empty())
            estimate.reason = "priest_direct_heal_runtime_estimate_unresolved";
        return estimate;
    }

    bool IsPossible(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (!context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
            context.bot.classId != PriestClassId ||
            context.bot.roleId != static_cast<std::uint8_t>(PartyRole::Healer) ||
            context.bot.currentSpellId || !candidate.targetGuid || !candidate.spellId ||
            candidate.channel != ActionChannel::GlobalCooldown ||
            context.snapshot.mapId != context.bot.mapId ||
            context.snapshot.instanceId != context.bot.instanceId)
        {
            reason = "priest_direct_heal_invalid_healer_or_candidate";
            return false;
        }

        PartyMemberSnapshot const* target =
            context.snapshot.FindMember(candidate.targetGuid);
        if (!target || !target->online || !target->alive ||
            target->mapId != context.snapshot.mapId ||
            target->instanceId != context.snapshot.instanceId ||
            !target->maxHealth || target->health >= target->maxHealth)
        {
            reason = "priest_direct_heal_target_unavailable_or_full";
            return false;
        }

        bool const spellAvailable = std::any_of(
            context.bot.directHealSpells.begin(),
            context.bot.directHealSpells.end(),
            [&context, &candidate](DirectHealSpellSnapshot const& spell)
            {
                return spell.spellId == candidate.spellId &&
                    spell.baseHealing && spell.supportedSingleTargetDirect &&
                    spell.manaCost <= context.bot.power;
            });
        if (!spellAvailable)
        {
            reason = "priest_direct_heal_spell_unknown_or_unaffordable";
            return false;
        }

        return true;
    }

    bool IsUseful(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        PartyMemberSnapshot const* target =
            context.snapshot.FindMember(candidate.targetGuid);
        if (!target || !target->maxHealth || target->health >= target->maxHealth)
        {
            reason = "priest_direct_heal_no_missing_health";
            return false;
        }
        std::uint32_t const uncovered = GetPriestUncoveredMissingHealthWithCommandAccess(
            context.snapshot, *target, context.bot.guid,
            &context.coordinator, context.nowMs);
        if (!uncovered) {
            reason = "priest_direct_heal_deficit_already_committed";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->CanCastDirectHeal(
                context.GetCoreCommandDirectHealIdentity(
                    candidate.targetGuid, candidate.spellId)))
            return Reject("priest_direct_heal_live_preflight_rejected");

        return Success("priest_direct_heal_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime || !candidate.actionId || !candidate.targetGuid)
            return Reject("priest_direct_heal_runtime_or_correlation_missing");
        PartyMemberSnapshot const* target =
            context.snapshot.FindMember(candidate.targetGuid);
        if (!target || !target->maxHealth || target->health >= target->maxHealth)
            return Reject("priest_direct_heal_target_deficit_missing");

        DirectHealSpellSnapshot const* selectedSpell = nullptr;
        for (DirectHealSpellSnapshot const& spell : context.bot.directHealSpells)
            if (spell.spellId == candidate.spellId && spell.baseHealing &&
                spell.supportedSingleTargetDirect) {
                if (selectedSpell)
                    return Reject("priest_direct_heal_duplicate_spell_snapshot");
                selectedSpell = &spell;
            }
        if (!selectedSpell || selectedSpell->manaCost > context.bot.power)
            return Reject("priest_direct_heal_spell_snapshot_invalid");

        std::uint32_t const uncovered = GetPriestUncoveredMissingHealthWithCommandAccess(
            context.snapshot, *target, context.bot.guid,
            &context.coordinator, context.nowMs);
        if (!uncovered)
            return Reject("priest_direct_heal_deficit_already_committed");
        std::uint32_t const amount = std::min(
            selectedSpell->baseHealing, uncovered);
        if (!amount)
            return Reject("priest_direct_heal_no_uncovered_amount");

        Reservation reservation;
        reservation.type = ReservationType::Heal;
        reservation.targetGuid = candidate.targetGuid;
        reservation.ownerGuid = context.bot.guid;
        reservation.expiresAtMs = context.nowMs + 15000u;
        reservation.amount = amount;
        reservation.spellId = candidate.spellId;
        reservation.actionId = candidate.actionId;
        if (!context.coordinator.TryReserve(reservation, context.nowMs))
            return Reject("priest_direct_heal_reservation_rejected");

        GroupRaid::AuthorizedAssignment boundAssignment;
        std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority> authority;
        CoreCommandDirectHealStartIdentity startIdentity;
        if (!PrepareGroupRaidStartIdentity(
                context, candidate, startIdentity, authority, boundAssignment))
        {
            context.coordinator.ReleaseReservation(
                ReservationType::Heal, candidate.targetGuid,
                context.bot.guid, candidate.actionId, candidate.spellId);
            return Reject("priest_direct_heal_group_raid_assignment_unavailable");
        }

        if (!context.coreActionRuntime->StartDirectHeal(startIdentity))
        {
            GroupRaid::AssignmentEvent rejected;
            rejected.kind = GroupRaid::AssignmentEventKind::CoreActionRejected;
            rejected.group = boundAssignment.lifecycle.group;
            rejected.membership = boundAssignment.lifecycle.membership;
            rejected.hasEncounter = boundAssignment.lifecycle.hasEncounter;
            rejected.encounter = boundAssignment.lifecycle.encounter;
            rejected.id = boundAssignment.lifecycle.id;
            rejected.generation = boundAssignment.lifecycle.generation;
            rejected.actorGuid = context.bot.guid;
            rejected.actorBinding = boundAssignment.ownerBinding;
            rejected.actionId = candidate.actionId;
            rejected.actionTargetGuid = candidate.targetGuid;
            rejected.actionSpellId = candidate.spellId;
            rejected.nowMs = context.nowMs;
            authority->ApplyEvent(rejected);
            context.coordinator.ReleaseReservation(
                ReservationType::Heal, candidate.targetGuid,
                context.bot.guid, candidate.actionId, candidate.spellId);
            return Reject("priest_direct_heal_core_cast_rejected");
        }

        context.coordinator.InvalidateSnapshot();
        return Success("priest_direct_heal_core_cast_started");
    }

private:
    static bool PrepareGroupRaidStartIdentity(
        DecisionContext const& context, ActionCandidate const& candidate,
        CoreCommandDirectHealStartIdentity& identity,
        std::shared_ptr<GroupRaid::GroupRaidAssignmentAuthority>& authority,
        GroupRaid::AuthorizedAssignment& boundAssignment)
    {
        using namespace GroupRaid;
        identity = CoreCommandDirectHealStartIdentity();
        authority.reset();
        boundAssignment = AuthorizedAssignment();

        GroupIdentity const group = context.snapshot.groupIdentity;
        if (!group.IsValid() ||
            group.coreGroupId != context.snapshot.groupId ||
            !context.snapshot.hasCompleteGroupRoster ||
            !context.snapshot.hasGroupRaidObservation ||
            context.snapshot.groupRaidObservation.group != group ||
            context.snapshot.groupRaidObservation.completeness !=
                ObservationCompleteness::Complete ||
            context.snapshot.groupRoster.group != group ||
            context.snapshot.groupRoster.membership !=
                context.snapshot.groupRaidObservation.membership)
            return false;

        GroupRosterCursor currentRoster;
        if (!GroupRosterRegistry::Instance().CopyCurrentComplete(group, currentRoster) ||
            currentRoster.membership != context.snapshot.groupRoster.membership)
            return false;

        GroupRaidObservation currentObservation;
        if (!GroupRaidObservationRegistry::Instance().CopyCurrent(
                group, currentRoster.membership, context.nowMs,
                GroupRaidObservationRegistry::DefaultMaxSourceAgeMs,
                currentObservation) ||
            currentObservation.completeness != ObservationCompleteness::Complete ||
            currentObservation.epoch != context.snapshot.groupRaidObservation.epoch ||
            currentObservation.membership != currentRoster.membership)
            return false;

        GroupRaidObservationMember const* observedOwner = nullptr;
        GroupRaidObservationMember const* observedRecipient = nullptr;
        std::size_t ownerMatches = 0;
        std::size_t recipientMatches = 0;
        for (GroupRaidObservationMember const& member : currentObservation.members)
        {
            if (member.rosterMember.guid == context.bot.guid)
            {
                observedOwner = &member;
                ++ownerMatches;
            }
            if (member.rosterMember.guid == candidate.targetGuid)
            {
                observedRecipient = &member;
                ++recipientMatches;
            }
        }
        if (ownerMatches != 1u || recipientMatches != 1u ||
            !observedOwner || !observedRecipient ||
            observedOwner->partition.mapId != context.snapshot.mapId ||
            observedOwner->partition.instanceId != context.snapshot.instanceId ||
            observedRecipient->partition != observedOwner->partition)
            return false;

        CoreCommandDirectHealIdentity const commandIdentity =
            context.GetCoreCommandDirectHealIdentity(
                candidate.targetGuid, candidate.spellId);
        if (!commandIdentity.actor.actor.guid ||
            !commandIdentity.actor.groupId ||
            !commandIdentity.actor.groupLifetimeGeneration ||
            !commandIdentity.recipient.guid ||
            commandIdentity.recipient.groupId != group.coreGroupId ||
            commandIdentity.spellId != candidate.spellId)
            return false;

        MemberBindingGeneration const ownerBinding =
            observedOwner->mapObservation.bindingGeneration;
        authority = GroupRaidAssignmentAuthorityRegistry::Instance().Acquire(group);
        if (!authority)
            return false;

        AuthorityResult const bindResult = authority->BindInFlightHealAction(
            group, currentRoster.membership, currentObservation.epoch,
            context.bot.guid, ownerBinding, candidate.targetGuid,
            candidate.spellId, candidate.actionId, context.nowMs, boundAssignment);
        if (bindResult != AuthorityResult::Accepted)
            return false;

        identity.command = commandIdentity;
        identity.group = group;
        identity.membership = boundAssignment.lifecycle.membership;
        identity.assignmentId = boundAssignment.lifecycle.id;
        identity.assignmentGeneration = boundAssignment.lifecycle.generation;
        identity.ownerBinding = boundAssignment.ownerBinding;
        identity.ownerGuid = boundAssignment.lifecycle.ownerGuid;
        identity.actionId = candidate.actionId;
        if (identity.IsValid())
            return true;

        // Do not strand a bound InFlight assignment if the detached receipt
        // unexpectedly fails its own contract after the authority transition.
        AssignmentEvent rejected;
        rejected.kind = AssignmentEventKind::CoreActionRejected;
        rejected.group = boundAssignment.lifecycle.group;
        rejected.membership = boundAssignment.lifecycle.membership;
        rejected.hasEncounter = boundAssignment.lifecycle.hasEncounter;
        rejected.encounter = boundAssignment.lifecycle.encounter;
        rejected.id = boundAssignment.lifecycle.id;
        rejected.generation = boundAssignment.lifecycle.generation;
        rejected.actorGuid = context.bot.guid;
        rejected.actorBinding = boundAssignment.ownerBinding;
        rejected.actionId = candidate.actionId;
        rejected.actionTargetGuid = candidate.targetGuid;
        rejected.actionSpellId = candidate.spellId;
        rejected.nowMs = context.nowMs;
        authority->ApplyEvent(rejected);
        identity = CoreCommandDirectHealStartIdentity();
        return false;
    }

    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult Success(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason;
        return result;
    }

    std::string m_name = "core_priest_direct_heal";
};
} // namespace PartyBotEngine

#endif
