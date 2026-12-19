#ifndef MANGOS_PARTYBOT_RESURRECT_GROUP_MEMBER_ACTION_H
#define MANGOS_PARTYBOT_RESURRECT_GROUP_MEMBER_ACTION_H

#include "CoreCommandAction.h"

namespace PartyBotEngine
{
// Send a GUID-based native resurrection command to the host. Core/PartyBotAI
// owns live Group, corpse, Map, range, LOS, spellbook and cast validation;
// Engine owns snapshot eligibility and reservation-aware candidate policy.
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

        if (!context.coreActionRuntime->StartGroupResurrection(
                context.GetCoreCommandContext(), candidate.targetGuid, candidate.spellId))
        {
            result.result = ActionResult::Failed;
            result.reason = "resurrect_group_member_core_cast_rejected";
            return result;
        }

        // Host keeps the exact (caster,target) reservation until Core's Spell
        // terminal callback; a 60-second expiry bounds missing events.
        result.result = ActionResult::Success;
        result.reason = "resurrect_group_member_core_cast_started";
        return result;
    }

private:
    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult CheckLiveState(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        if (!context.coreActionRuntime || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            context.bot.resurrectionSpellId != candidate.spellId ||
            context.coreActionRuntime->GetResurrectionSpellId() != candidate.spellId ||
            !context.coreActionRuntime->CanResurrectGroupMember(
                context.GetCoreCommandContext(), candidate.targetGuid, candidate.spellId))
            return Reject("resurrect_group_member_live_preflight_rejected");

        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = "resurrect_group_member_live_preflight_passed";
        return result;
    }

    std::string m_name = "core_resurrect_group_member";
};
} // namespace PartyBotEngine

#endif
