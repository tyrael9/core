#ifndef MANGOS_PARTYBOT_CLEAR_STALE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_CLEAR_STALE_TARGET_ACTION_H

#include "CoreCommandAction.h"

namespace PartyBotEngine
{
// Clear only a selection whose Unit is no longer live on the actor's Map.
// The current encounter victim, melee state, combat state and threat remain
// owned by Core; Engine carries only the selected GUID as command intent.
class ClearStaleTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "clear_stale_selection_only_preserves_victim_and_combat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!IsSnapshotIntentValid(context, candidate))
        {
            reason = "clear_stale_target_not_possible_from_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!IsSnapshotIntentValid(context, candidate))
        {
            reason = "clear_stale_target_not_actionable";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        ActionExecutionResult const snapshot = CheckSnapshotIntent(context, candidate);
        if (snapshot.result != ActionResult::Success)
            return snapshot;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "clear_stale_target_command_runtime_missing");
        return ToExecutionResult(context.coreActionRuntime->InspectClearStaleTarget(
            context.GetCoreCommandActorIdentity(), context.bot.selectionGuid,
            context.bot.victimGuid, context.bot.inCombat));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const snapshot = CheckSnapshotIntent(context, candidate);
        if (snapshot.result != ActionResult::Success)
            return snapshot;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "clear_stale_target_command_runtime_missing");

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedSelectionGuid = context.bot.selectionGuid;
        Guid const expectedVictimGuid = context.bot.victimGuid;
        bool const expectedInCombat = context.bot.inCombat;
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectClearStaleTarget(
                actorIdentity, expectedSelectionGuid,
                expectedVictimGuid, expectedInCombat);
        if (inspected.result != ActionResult::Success)
            return ToExecutionResult(inspected);

        return ToExecutionResult(context.coreActionRuntime->StartClearStaleTarget(
            actorIdentity, expectedSelectionGuid,
            expectedVictimGuid, expectedInCombat));
    }

private:
    static bool IsSnapshotIntentValid(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        Guid const selectedGuid = context.bot.selectionGuid;
        return context.bot.alive && !candidate.targetGuid && selectedGuid &&
            selectedGuid != context.bot.guid &&
            selectedGuid != context.bot.victimGuid &&
            (context.bot.inCombat || context.bot.victimGuid);
    }

    static ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        if (!IsSnapshotIntentValid(context, candidate))
            return Reject(ActionResult::Impossible,
                          "clear_stale_target_snapshot_intent_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "clear_stale_target_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason
            ? command.reason : "clear_stale_target_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_clear_stale_target";
};
} // namespace PartyBotEngine

#endif
