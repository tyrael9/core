#ifndef MANGOS_PARTYBOT_STOP_STALE_CHASE_ACTION_H
#define MANGOS_PARTYBOT_STOP_STALE_CHASE_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

namespace PartyBotEngine
{
// Engine transports the captured Chase target GUID only. The owning-Map host
// verifies that the live victim still matches the snapshot while the current
// native Chase still targets this different, stale GUID. Core owns expiry.
class StopStaleChaseAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "stop_stale_chase_expires_targeted_movement_only";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        Guid const chaseGuid = context.bot.chaseTargetGuid;
        if (!context.bot.online || !context.bot.alive || candidate.targetGuid ||
            !chaseGuid || chaseGuid == context.bot.guid ||
            chaseGuid == context.bot.victimGuid)
        {
            reason = "stop_stale_chase_missing_stale_chase_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.chaseTargetGuid ||
            context.bot.chaseTargetGuid == context.bot.victimGuid)
        {
            reason = "stop_stale_chase_current_victim_matches_chase";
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
                          "stop_stale_chase_command_runtime_missing");
        return Convert(context.coreActionRuntime->InspectStopStaleChase(
            context.GetCoreCommandActorIdentity(), context.bot.victimGuid,
            context.bot.chaseTargetGuid));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_stale_chase_command_runtime_missing");

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedVictimGuid = context.bot.victimGuid;
        Guid const expectedStaleChaseGuid = context.bot.chaseTargetGuid;
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectStopStaleChase(
                actorIdentity, expectedVictimGuid, expectedStaleChaseGuid);
        if (inspected.result != ActionResult::Success)
            return Convert(inspected);
        return Convert(context.coreActionRuntime->StartStopStaleChase(
            actorIdentity, expectedVictimGuid, expectedStaleChaseGuid));
    }

private:
    static ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        Guid const expectedStaleChaseGuid = context.bot.chaseTargetGuid;
        if (!context.bot.online || !context.bot.alive || candidate.targetGuid ||
            !expectedStaleChaseGuid ||
            expectedStaleChaseGuid == context.bot.guid ||
            expectedStaleChaseGuid == context.bot.victimGuid)
            return Reject(ActionResult::Impossible,
                          "stop_stale_chase_snapshot_stale_or_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "stop_stale_chase_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason
                                       : "stop_stale_chase_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_stop_stale_chase";
};
} // namespace PartyBotEngine

#endif
