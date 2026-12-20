#ifndef MANGOS_PARTYBOT_STOP_UNATTACKABLE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_STOP_UNATTACKABLE_TARGET_ACTION_H
#include "CoreCommandAction.h"
#include "PartySnapshot.h"
namespace PartyBotEngine
{
// Detach only the current victim when the value snapshot says it is no longer
// attackable. The owning-Map host re-resolves the expected GUID and repeats the
// live Core targetability check immediately before issuing the detach command.
class StopUnattackableTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }
    ThreatImpactEstimate EstimateThreatImpact(DecisionContext const& context,
                                               ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "attack_stop_only_does_not_generate_threat";
        return estimate;
    }
    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.victimGuid || context.bot.victimAttackable)
        {
            reason = "stop_unattackable_target_not_possible_from_snapshot";
            return false;
        }
        return true;
    }
    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.victimGuid ||
            context.bot.victimAttackable)
        {
            reason = "stop_unattackable_target_not_needed";
            return false;
        }
        return true;
    }
protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_unattackable_target_command_runtime_missing");
        return ToExecutionResult(context.coreActionRuntime->InspectStopUnattackableTarget(
            context.GetCoreCommandActorIdentity(), context.bot.victimGuid));
    }
    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_unattackable_target_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedVictimGuid = context.bot.victimGuid;
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectStopUnattackableTarget(
                actorIdentity, expectedVictimGuid);
        if (inspected.result != ActionResult::Success)
            return ToExecutionResult(inspected);
        return ToExecutionResult(context.coreActionRuntime->StartStopUnattackableTarget(
            actorIdentity, expectedVictimGuid));
    }
private:
    static ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.victimGuid || context.bot.victimAttackable)
            return Reject(ActionResult::Impossible,
                          "stop_unattackable_target_snapshot_intent_invalid");
        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "stop_unattackable_target_snapshot_intent_valid";
        return accepted;
    }
    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason
            ? command.reason : "stop_unattackable_target_command_failed";
        return result;
    }
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }
    std::string m_name = "core_stop_unattackable_target";
};
} // namespace PartyBotEngine
#endif
