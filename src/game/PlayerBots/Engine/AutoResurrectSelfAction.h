#ifndef MANGOS_PARTYBOT_AUTO_RESURRECT_SELF_ACTION_H
#define MANGOS_PARTYBOT_AUTO_RESURRECT_SELF_ACTION_H
#include "CoreCommandAction.h"
#include "ResurrectionPolicy.h"
#include <string>
namespace PartyBotEngine
{
// Self-resurrection is a scalar command. Group/Raid policy consumes immutable
// global observations; the owning-Map host validates and mutates only this Bot.
class AutoResurrectSelfAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }
    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "self_resurrection_does_not_generate_hostile_threat";
        return estimate;
    }
    bool IsPossible(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (candidate.targetGuid || candidate.spellId ||
            !ShouldAutoResurrectSelf(context.snapshot, context.bot)) {
            reason = "auto_resurrect_self_policy_not_satisfied";
            return false;
        }
        return true;
    }
    bool IsUseful(
        DecisionContext const& context, ActionCandidate const&, std::string& reason) const override
    {
        if (context.bot.alive) {
            reason = "auto_resurrect_self_actor_already_alive";
            return false;
        }
        return true;
    }
protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        std::string reason;
        if (!IsPossible(context, candidate, reason))
            return Reject(ActionResult::Impossible, "auto_resurrect_self_policy_not_satisfied");
        if (!IsUseful(context, candidate, reason))
            return Reject(ActionResult::Useless, "auto_resurrect_self_actor_already_alive");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "auto_resurrect_self_command_runtime_missing");
        return Convert(context.coreActionRuntime->InspectAutoResurrectSelf(
            context.GetCoreCommandResurrectionIdentity()));
    }
    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const&) override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "auto_resurrect_self_command_runtime_missing");
        return Convert(context.coreActionRuntime->StartAutoResurrectSelf(
            context.GetCoreCommandResurrectionIdentity()));
    }
private:
    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason
            ? command.reason : "auto_resurrect_self_command_failed";
        return result;
    }
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason ? reason : "auto_resurrect_self_command_rejected";
        return rejected;
    }
    std::string m_name = "core_resurrect_self";
};
} // namespace PartyBotEngine
#endif
