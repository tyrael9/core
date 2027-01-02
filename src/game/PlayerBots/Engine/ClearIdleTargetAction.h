#ifndef MANGOS_PARTYBOT_CLEAR_IDLE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_CLEAR_IDLE_TARGET_ACTION_H

#include "CoreCommandAction.h"

namespace PartyBotEngine
{
// Clear a stale Player selection only when the live Player is completely idle.
// Core owns live selection/combat/cast-slot validation and the SetSelectionGuid
// side effect; Engine policy sends only the expected selection GUID.
class ClearIdleTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "clear_idle_selection_only_no_combat_or_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.selectionGuid || context.bot.inCombat ||
            context.bot.victimGuid || context.bot.currentSpellId)
        {
            reason = "clear_idle_target_not_possible_from_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.selectionGuid)
        {
            reason = "clear_idle_target_already_clear";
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

        if (!context.coreActionRuntime->StartClearIdleTarget(
                context.GetCoreCommandActorIdentity(), context.bot.selectionGuid))
        {
            result.result = ActionResult::Failed;
            result.reason = "clear_idle_target_clear_failed";
            return result;
        }

        result.result = ActionResult::Success;
        result.reason = "clear_idle_target_cleared";
        return result;
    }

private:
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    static ActionExecutionResult CheckLiveState(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        if (!context.coreActionRuntime || candidate.targetGuid ||
            !context.bot.selectionGuid)
            return Reject(ActionResult::Impossible,
                          "clear_idle_target_command_context_invalid");

        char const* const rejection =
            context.coreActionRuntime->GetClearIdleTargetPreflightRejectionReason(
                context.GetCoreCommandActorIdentity(), context.bot.selectionGuid);
        if (rejection)
            return Reject(ActionResult::Impossible, rejection);

        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = "clear_idle_target_live_preflight_passed";
        return result;
    }

    std::string m_name = "core_clear_idle_target";
};
} // namespace PartyBotEngine

#endif
