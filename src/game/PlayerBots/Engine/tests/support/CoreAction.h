#ifndef MANGOS_PARTYBOT_CORE_ACTION_H
#define MANGOS_PARTYBOT_CORE_ACTION_H

#include "PlayerBots/Engine/Action.h"
#include "PlayerBots/Engine/tests/support/CoreActionResolver.h"

namespace PartyBotEngine
{
// Legacy CoreAction compatibility wrapper for simulator/test fixtures only.
// Production Bot actions use CoreCommandAction and resolve live Core objects
// behind the owning-Map host; no production PartyBotAI implements this resolver.
// The compatibility wrapper still requires action-specific live-state preflight
// before ExecuteCore can perform a Core side effect, including pending dispatch.
class CoreAction : public Action
{
public:
    explicit CoreAction(CoreActionResolver& resolver) : m_resolver(resolver) {}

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
        CoreActionResolution const resolved =
            m_resolver.ResolveUnitContext(context, candidate.targetGuid);
        if (!resolved.IsResolved() || !resolved.actor || !resolved.map ||
            (candidate.targetGuid && !resolved.target)) {
            char const* reason = resolved.reason
                ? resolved.reason : "core_action_context_unresolved";
            return Reject(ActionResult::Impossible, reason);
        }

        ActionExecutionResult const preflight =
            ValidateCoreAction(context, candidate, resolved);
        if (preflight.result != ActionResult::Success) {
            if (preflight.reason.empty())
                return Reject(preflight.result, "core_action_action_specific_preflight_rejected");
            return preflight;
        }

        ActionExecutionResult execution =
            ExecuteCore(context, candidate, resolved);
        if (execution.reason.empty()) {
            execution.reason = execution.result == ActionResult::Success
                ? "core_action_side_effect_started"
                : "core_action_side_effect_failed";
        }
        return execution;
    }

protected:
    CoreActionResolution ResolveCoreObjects(
        DecisionContext const& context, Guid targetGuid) const
    {
        return m_resolver.ResolveUnitContext(context, targetGuid);
    }

    virtual ActionExecutionResult ValidateCoreAction(
        DecisionContext const& context, ActionCandidate const& candidate,
        CoreActionResolution const& resolved) const = 0;

    virtual ActionExecutionResult ExecuteCore(
        DecisionContext& context, ActionCandidate const& candidate,
        CoreActionResolution const& resolved) = 0;

private:
    CoreActionResolver& m_resolver;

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
