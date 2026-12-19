#ifndef MANGOS_PARTYBOT_STOP_POINT_MOVEMENT_ACTION_H
#define MANGOS_PARTYBOT_STOP_POINT_MOVEMENT_ACTION_H

#include "CoreCommandAction.h"

namespace PartyBotEngine
{
// Cancel only the exact Bot-owned point-movement request copied into the value
// snapshot. The Engine sends GUID/request/point identities; the owning-Map host
// validates the live generator and invokes the host's native expiry operation.
class StopPointMovementAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "stop_point_movement_only_expires_engine_generator";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.online || !context.bot.alive || candidate.targetGuid ||
            !context.bot.pointMovementRequestIdentity ||
            !context.bot.pointMovementPointId ||
            !context.coreActionRuntime ||
            !context.coreActionRuntime->OwnsPointMovementRequest(
                context.GetCoreCommandContext(), context.bot.guid,
                context.bot.pointMovementRequestIdentity,
                context.bot.pointMovementPointId))
        {
            reason = "stop_point_movement_request_not_owned";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.pointMovementRequestIdentity ||
            !context.bot.pointMovementPointId || !context.coreActionRuntime ||
            !context.coreActionRuntime->OwnsPointMovementRequest(
                context.GetCoreCommandContext(), context.bot.guid,
                context.bot.pointMovementRequestIdentity,
                context.bot.pointMovementPointId))
        {
            reason = "stop_point_movement_no_owned_request";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_point_movement_command_runtime_missing");

        CoreCommandResult const result =
            context.coreActionRuntime->InspectStopPointMovement(
                context.GetCoreCommandContext(), context.bot.guid,
                context.bot.pointMovementRequestIdentity,
                context.bot.pointMovementPointId);
        return Convert(result);
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const&) override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_point_movement_command_runtime_missing");

        CoreCommandResult const result =
            context.coreActionRuntime->StartStopPointMovement(
                context.GetCoreCommandContext(), context.bot.guid,
                context.bot.pointMovementRequestIdentity,
                context.bot.pointMovementPointId);
        return Convert(result);
    }

private:
    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason
                                       : "stop_point_movement_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_stop_point_movement";
};
} // namespace PartyBotEngine

#endif
