#ifndef MANGOS_PARTYBOT_TANK_LAST_STAND_ACTION_H
#define MANGOS_PARTYBOT_TANK_LAST_STAND_ACTION_H

#include "CoreCommandAction.h"
#include "TankLastStandPolicy.h"

namespace PartyBotEngine
{
class TankLastStandAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (candidate.targetGuid != context.bot.guid ||
            !IsWarriorLastStandSnapshotEligible(
                context.snapshot, context.bot, candidate.spellId))
        {
            reason = "warrior_last_stand_snapshot_ineligible";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        ThreatImpactEstimate const estimate =
            EstimateWarriorLastStandThreatImpact(
                context.snapshot, context.bot, candidate.spellId);
        if (estimate.completeness != ThreatImpactCompleteness::NoThreat)
        {
            reason = estimate.reason;
            return false;
        }
        if (!context.coreActionRuntime)
        {
            reason = "warrior_last_stand_live_preflight_unavailable";
            return false;
        }
        char const* rejection =
            context.coreActionRuntime->GetWarriorLastStandPreflightRejectionReason(
                context.GetCoreCommandGroupActorIdentity(), candidate.targetGuid, candidate.spellId);
        if (rejection)
        {
            reason = rejection;
            return false;
        }
        return true;
    }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        return EstimateWarriorLastStandThreatImpact(
            context.snapshot, context.bot, candidate.spellId);
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime)
            return Reject("warrior_last_stand_live_preflight_unavailable");
        char const* rejection =
            context.coreActionRuntime->GetWarriorLastStandPreflightRejectionReason(
                context.GetCoreCommandGroupActorIdentity(), candidate.targetGuid, candidate.spellId);
        return rejection ? Reject(rejection) : Success("warrior_last_stand_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->StartWarriorLastStand(
                context.GetCoreCommandGroupActorIdentity(), candidate.targetGuid, candidate.spellId))
            return Reject("warrior_last_stand_core_cast_rejected");
        context.coordinator.InvalidateSnapshot();
        return Success("warrior_last_stand_core_cast_started");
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

    std::string m_name = "core_warrior_last_stand";
};
} // namespace PartyBotEngine

#endif
