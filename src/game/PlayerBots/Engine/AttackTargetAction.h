#ifndef MANGOS_PARTYBOT_ATTACK_TARGET_ACTION_H
#define MANGOS_PARTYBOT_ATTACK_TARGET_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

namespace PartyBotEngine
{
// Request native Core auto-attack against the hostile already selected by the
// Player. Engine owns snapshot/lease policy; the owning-Map host re-resolves
// GUIDs and performs the ordinary Core Attack command.
class AttackTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "attack_target_request_has_no_synchronous_damage_or_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
        {
            reason = intent.reason;
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.targetGuid ||
            context.bot.victimGuid == candidate.targetGuid)
        {
            reason = "attack_target_already_current_victim";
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
        return ToExecutionResult(context.coreActionRuntime->InspectAttackTarget(
            context.GetCoreCommandActorIdentity(), context.snapshot.groupId,
            candidate.targetGuid, candidate.mainTankAssistGuid));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const snapshot = CheckSnapshotIntent(context, candidate);
        if (snapshot.result != ActionResult::Success)
            return snapshot;

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        std::uint32_t const expectedGroupId = context.snapshot.groupId;
        CoreCommandResult const inspected = context.coreActionRuntime->InspectAttackTarget(
            actorIdentity, expectedGroupId, candidate.targetGuid,
            candidate.mainTankAssistGuid);
        if (inspected.result != ActionResult::Success)
            return ToExecutionResult(inspected);

        CoreCommandResult const started = context.coreActionRuntime->StartAttackTarget(
            actorIdentity, expectedGroupId, candidate.targetGuid,
            candidate.mainTankAssistGuid);
        if (started.result == ActionResult::Success)
        {
            // Victim/attacker relationships are shared snapshot state. Do not
            // let another Bot consume the pre-attack view after this command.
            context.coordinator.InvalidateSnapshot();
        }
        return ToExecutionResult(started);
    }

private:
    static ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate)
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.alive || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            context.bot.selectionGuid != candidate.targetGuid ||
            !hostile || !hostile->alive)
            return Reject(ActionResult::Impossible,
                          "attack_target_not_selected_live_hostile_snapshot");

        if (hostile->crowdControlProtected)
            return Reject(ActionResult::Impossible,
                          "attack_target_snapshot_crowd_control_protected");

        if (candidate.hostileLeaseId &&
            !context.coordinator.IsHostileAssignmentCurrent(
                candidate.targetGuid, context.bot.guid,
                candidate.hostileLeaseId, context.snapshot, context.nowMs))
            return Reject(ActionResult::Impossible,
                          "attack_target_hostile_lease_not_current");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "attack_target_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "attack_target_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_attack_target";
};
} // namespace PartyBotEngine

#endif
