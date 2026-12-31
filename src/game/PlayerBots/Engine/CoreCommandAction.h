#ifndef MANGOS_PARTYBOT_CORE_COMMAND_ACTION_H
#define MANGOS_PARTYBOT_CORE_COMMAND_ACTION_H

#include "Action.h"
#include "DecisionContext.h"
#include "CoreCommandRuntime.h"

namespace PartyBotEngine
{
// Command-only actions never receive borrowed Core objects. They validate and
// execute through scalar host capabilities that re-resolve live state on the
// owning Map thread. This is the preferred adapter boundary for Engine policy.
class CoreCommandAction : public Action
{
public:
    ActionResult Execute(
        DecisionContext& context, ActionCandidate const& candidate) final
    {
        return ExecuteDetailed(context, candidate).result;
    }

    ActionExecutionResult ExecuteDetailed(
        DecisionContext& context, ActionCandidate const& candidate) final
    {
        if (!candidate.actionId)
            return Reject(ActionResult::Impossible, "core_action_missing_action_id");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "core_action_runtime_missing");

        ActionExecutionResult const preflight =
            ValidateCoreCommand(context, candidate);
        if (preflight.result != ActionResult::Success)
        {
            if (preflight.reason.empty())
                return Reject(preflight.result, "core_command_action_preflight_rejected");
            return preflight;
        }

        ActionExecutionResult execution =
            ExecuteCoreCommand(context, candidate);
        if (execution.reason.empty())
        {
            execution.reason = execution.result == ActionResult::Success
                ? "core_command_side_effect_started"
                : "core_command_side_effect_failed";
        }
        return execution;
    }

protected:
    virtual ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const = 0;
    virtual ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) = 0;

private:
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }
};
}

#endif
