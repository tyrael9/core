#ifndef MANGOS_PARTYBOT_STOP_FOLLOWING_ACTION_H
#define MANGOS_PARTYBOT_STOP_FOLLOWING_ACTION_H
#include "CoreCommandAction.h"
namespace PartyBotEngine
{
// Engine keeps only the captured target identity. The owning-Map host verifies
// the active follow and performs the native movement command.
class StopFollowingAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }
    ThreatImpactEstimate EstimateThreatImpact(DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "stop_following_removes_movement_only";
        return estimate;
    }
    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate, std::string& reason) const override
    {
        if (!context.bot.alive || candidate.targetGuid || !context.bot.followTargetGuid)
        { reason = "stop_following_missing_live_follow_snapshot"; return false; }
        return true;
    }
    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate, std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.followTargetGuid)
        { reason = "stop_following_already_not_following"; return false; }
        return true;
    }
protected:
    ActionExecutionResult ValidateCoreCommand(DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.bot.alive || candidate.targetGuid || !context.bot.followTargetGuid)
            return Reject(ActionResult::Impossible, "stop_following_snapshot_intent_invalid");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "stop_following_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        return ToExecutionResult(context.coreActionRuntime->InspectStopFollowing(
            actorIdentity, context.bot.followTargetGuid));
    }
    ActionExecutionResult ExecuteCoreCommand(DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.bot.alive || candidate.targetGuid || !context.bot.followTargetGuid)
            return Reject(ActionResult::Impossible, "stop_following_snapshot_intent_invalid");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "stop_following_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedTargetGuid = context.bot.followTargetGuid;
        ActionExecutionResult const current = ToExecutionResult(
            context.coreActionRuntime->InspectStopFollowing(actorIdentity, expectedTargetGuid));
        if (current.result != ActionResult::Success)
            return current;
        return ToExecutionResult(context.coreActionRuntime->StartStopFollowing(
            actorIdentity, expectedTargetGuid));
    }
private:
    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "stop_following_command_failed";
        return result;
    }
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }
    std::string m_name = "core_stop_following";
};
}
#endif
