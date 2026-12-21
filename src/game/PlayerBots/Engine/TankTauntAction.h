#ifndef MANGOS_PARTYBOT_TANK_TAUNT_ACTION_H
#define MANGOS_PARTYBOT_TANK_TAUNT_ACTION_H

#include "CoreCommandAction.h"
#include "TankTauntPolicy.h"

namespace PartyBotEngine
{
class TankTauntAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!IsWarriorTauntSnapshotEligible(
                context.snapshot, context.bot, candidate.targetGuid,
                candidate.spellId))
        {
            reason = "warrior_taunt_snapshot_or_spell_unavailable";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        ThreatImpactEstimate const estimate = EstimateWarriorTauntThreatImpact(
            context.snapshot, context.bot, candidate.targetGuid, candidate.spellId);
        if (estimate.completeness != ThreatImpactCompleteness::Complete)
        {
            reason = estimate.reason;
            return false;
        }
        return true;
    }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        return EstimateWarriorTauntThreatImpact(
            context.snapshot, context.bot, candidate.targetGuid, candidate.spellId);
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime)
            return Reject("warrior_taunt_live_preflight_unavailable");
        char const* rejection =
            context.coreActionRuntime->GetWarriorTauntPreflightRejectionReason(
                context.GetCoreCommandWarriorTauntIdentity(candidate.targetGuid),
                candidate.targetGuid, candidate.spellId);
        return rejection ? Reject(rejection) : Success("warrior_taunt_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime || !candidate.actionId ||
            !context.coreActionRuntime->StartWarriorTaunt(
                context.GetCoreCommandWarriorTauntIdentity(candidate.targetGuid),
                candidate.targetGuid, candidate.spellId))
            return Reject("warrior_taunt_core_cast_rejected");
        context.coordinator.InvalidateSnapshot();
        return Success("warrior_taunt_core_cast_started");
    }

private:
    static ActionExecutionResult Success(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    std::string m_name = "core_warrior_taunt";
};
} // namespace PartyBotEngine

#endif
