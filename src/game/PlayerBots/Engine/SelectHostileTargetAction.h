#ifndef MANGOS_PARTYBOT_SELECT_HOSTILE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_SELECT_HOSTILE_TARGET_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

namespace PartyBotEngine
{
// Select an eligible hostile using only a value snapshot and a GUID command.
// The owning-Map host owns live Core resolution and the selection mutation.
class SelectHostileTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "player_selection_only_no_combat_or_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.alive || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            !hostile || !hostile->alive)
        {
            reason = "select_hostile_target_missing_or_not_in_hostile_snapshot";
            return false;
        }
        if (hostile->crowdControlProtected)
        {
            reason = "select_hostile_target_snapshot_crowd_control_protected";
            return false;
        }
        if (candidate.hostileLeaseId &&
            !context.coordinator.IsHostileAssignmentCurrent(
                candidate.targetGuid, context.bot.guid,
                candidate.hostileLeaseId, context.snapshot, context.nowMs))
        {
            reason = "select_hostile_target_hostile_lease_not_current";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.targetGuid ||
            context.bot.selectionGuid == candidate.targetGuid)
        {
            reason = "select_hostile_target_already_selected";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        return CheckLiveState(context, candidate);
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult result = CheckLiveState(context, candidate);
        if (result.result != ActionResult::Success)
            return result;

        if (!context.coreActionRuntime->StartSelectHostileTarget(
                context.GetCoreCommandActorIdentity(), candidate.targetGuid))
            return Reject(ActionResult::Failed,
                          "select_hostile_target_selection_update_failed");

        // Selection is shared PartySnapshot state. Invalidate immediately so
        // the next bot can observe the target and advance to Core auto-attack.
        context.coordinator.InvalidateSnapshot();
        result.result = ActionResult::Success;
        result.reason = "select_hostile_target_selected";
        return result;
    }

private:
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    static ActionExecutionResult CheckLiveState(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        if (!context.coreActionRuntime || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid)
            return Reject(ActionResult::Impossible,
                          "select_hostile_target_command_context_invalid");

        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!hostile || !hostile->alive)
            return Reject(ActionResult::Impossible,
                          "select_hostile_target_missing_or_not_in_hostile_snapshot");
        if (hostile->crowdControlProtected)
            return Reject(ActionResult::Impossible,
                          "select_hostile_target_snapshot_crowd_control_protected");

        if (candidate.hostileLeaseId &&
            !context.coordinator.IsHostileAssignmentCurrent(
                candidate.targetGuid, context.bot.guid,
                candidate.hostileLeaseId, context.snapshot, context.nowMs))
            return Reject(ActionResult::Impossible,
                          "select_hostile_target_hostile_lease_not_current");

        if (candidate.mainTankAssistGuid)
        {
            char const* const assistRejection =
                context.coreActionRuntime->GetDpsMainTankAssistPreflightRejectionReason(
                    context.GetCoreCommandActorIdentity(), context.snapshot.groupId,
                    candidate.mainTankAssistGuid, candidate.targetGuid);
            if (assistRejection)
                return Reject(ActionResult::Impossible, assistRejection);
        }

        char const* const rejection =
            context.coreActionRuntime->GetSelectHostileTargetPreflightRejectionReason(
                context.GetCoreCommandActorIdentity(), candidate.targetGuid);
        if (rejection)
            return Reject(ActionResult::Impossible, rejection);

        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = "select_hostile_target_live_preflight_passed";
        return result;
    }

    std::string m_name = "core_select_hostile_target";
};
} // namespace PartyBotEngine

#endif
