#ifndef MANGOS_PARTYBOT_STOP_CHASE_ACTION_H
#define MANGOS_PARTYBOT_STOP_CHASE_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

namespace PartyBotEngine
{
// Engine carries only the captured victim GUID. The owning-Map host verifies
// the live Chase and its complete stack before invoking native movement expiry.
// Expiry may also remove contiguous Follow/Chase generators below the current
// Chase; unrelated movement is rejected before any Core side effect.
class StopChaseAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "stop_chase_expires_targeted_movement_without_combat_effects";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.online || !context.bot.alive || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            candidate.targetGuid != context.bot.chaseTargetGuid)
        {
            reason = "stop_chase_requires_current_victim_chase_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.targetGuid ||
            candidate.targetGuid != context.bot.victimGuid ||
            candidate.targetGuid != context.bot.chaseTargetGuid)
        {
            reason = "stop_chase_snapshot_no_longer_matches_current_victim";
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
                          "stop_chase_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        return Convert(context.coreActionRuntime->InspectStopChase(
            actorIdentity, candidate.targetGuid));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "stop_chase_command_runtime_missing");

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedTargetGuid = candidate.targetGuid;
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectStopChase(
                actorIdentity, expectedTargetGuid);
        if (inspected.result != ActionResult::Success)
            return Convert(inspected);
        return Convert(context.coreActionRuntime->StartStopChase(
            actorIdentity, expectedTargetGuid));
    }

private:
    static ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            candidate.targetGuid != context.bot.chaseTargetGuid ||
            !hostile || !hostile->alive)
            return Reject(ActionResult::Impossible,
                          "stop_chase_snapshot_victim_or_chase_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "stop_chase_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason
                                       : "stop_chase_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_stop_chase";
};
} // namespace PartyBotEngine

#endif
