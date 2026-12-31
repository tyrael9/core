#ifndef MANGOS_PARTYBOT_RESURRECT_GROUP_MEMBER_ACTION_H
#define MANGOS_PARTYBOT_RESURRECT_GROUP_MEMBER_ACTION_H

#include "CoreCommandAction.h"
#include "PartyCoordinatorReservationTypes.h"

namespace PartyBotEngine
{
// Engine owns snapshot eligibility and the shared corpse reservation. The
// owning-Map host receives detached identities and performs only live local
// Group/corpse/range/LOS/spellbook checks plus ordinary Core spell dispatch.
class ResurrectGroupMemberAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "group_resurrection_spell_does_not_generate_hostile_threat";
        return estimate;
    }

    bool IsPossible(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        PartyMemberSnapshot const* target = context.snapshot.FindMember(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive || context.bot.inDuel ||
            context.bot.inCombat || context.bot.victimGuid || context.bot.currentSpellId ||
            !context.bot.resurrectionSpellId ||
            candidate.spellId != context.bot.resurrectionSpellId ||
            !candidate.targetGuid || candidate.targetGuid == context.bot.guid ||
            !target || !target->online || target->alive ||
            target->deathState != PartyMemberDeathState::Corpse ||
            target->resurrectionPending ||
            target->mapId != context.snapshot.mapId ||
            target->instanceId != context.snapshot.instanceId)
        {
            reason = "resurrect_group_member_invalid_snapshot";
            return false;
        }
        if (context.coordinator.HasReservation(
                ReservationType::Resurrection, candidate.targetGuid, 0, context.nowMs))
        {
            reason = "resurrect_group_member_already_reserved";
            return false;
        }
        return true;
    }

    bool IsUseful(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (context.coordinator.HasReservation(
                ReservationType::Resurrection, candidate.targetGuid, 0, context.nowMs))
        {
            reason = "resurrect_group_member_already_reserved";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        return CheckLiveState(context, candidate);
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult result = CheckLiveState(context, candidate);
        if (result.result != ActionResult::Success)
            return result;

        Reservation reservation;
        reservation.type = ReservationType::Resurrection;
        reservation.targetGuid = candidate.targetGuid;
        reservation.ownerGuid = context.bot.guid;
        reservation.spellId = candidate.spellId;
        reservation.expiresAtMs = context.nowMs + 60000u;
        if (!context.coordinator.TryReserve(reservation, context.nowMs))
            return Reject(ActionResult::Useless,
                          "resurrect_group_member_reservation_arbitration_lost");

        CoreCommandGroupResurrectionIdentity const identity =
            context.GetCoreCommandGroupResurrectionIdentity(candidate.targetGuid);
        if (!context.coreActionRuntime->StartGroupResurrection(identity, candidate.spellId))
        {
            // A failed synchronous Core cast never leaves a phantom in-flight
            // reservation. A successful cast is released by its exact Bot/Core
            // Spell terminal in PartyBotAI::OnSpellCastFinished.
            context.coordinator.ReleaseReservation(
                ReservationType::Resurrection, candidate.targetGuid, context.bot.guid);
            return Reject(ActionResult::Failed,
                          "resurrect_group_member_core_cast_rejected");
        }

        context.coordinator.InvalidateSnapshot();
        result.result = ActionResult::Success;
        result.reason = "resurrect_group_member_core_cast_started";
        return result;
    }

private:
    static ActionExecutionResult Reject(ActionResult actionResult, char const* reason)
    {
        ActionExecutionResult result;
        result.result = actionResult;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult CheckLiveState(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        CoreCommandGroupResurrectionIdentity const identity =
            context.GetCoreCommandGroupResurrectionIdentity(candidate.targetGuid);
        if (!context.coreActionRuntime || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            context.bot.resurrectionSpellId != candidate.spellId ||
            context.coreActionRuntime->GetResurrectionSpellId() != candidate.spellId ||
            !identity.actor.guid || !identity.target.guid ||
            identity.target.guid != candidate.targetGuid ||
            !identity.groupLifetimeGeneration ||
            context.coordinator.HasReservation(
                ReservationType::Resurrection, candidate.targetGuid, 0, context.nowMs) ||
            !context.coreActionRuntime->CanResurrectGroupMember(
                identity, candidate.spellId))
            return Reject(ActionResult::Impossible,
                          "resurrect_group_member_live_preflight_rejected");

        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = "resurrect_group_member_live_preflight_passed";
        return result;
    }

    std::string m_name = "core_resurrect_group_member";
};
} // namespace PartyBotEngine

#endif
