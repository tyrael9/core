#ifndef MANGOS_PARTYBOT_CHASE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_CHASE_TARGET_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

#include <cmath>

namespace PartyBotEngine
{
// Request Core's native Chase generator for the Bot's established current
// victim. Engine carries only a target GUID and scalar movement geometry;
// owning-Map hosts own live object, movement-stack and cast-state checks.
class ChaseTargetAction final : public CoreCommandAction
{
public:
    explicit ChaseTargetAction(float chaseDistance = 1.0f,
                               float chaseAngle = 0.0f)
        : m_chaseDistance(chaseDistance), m_chaseAngle(chaseAngle) {}

    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "chase_target_request_has_no_synchronous_damage_or_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive ||
            !candidate.targetGuid || candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            !hostile || !hostile->alive || !IsValidConfiguration() ||
            context.bot.mounted || context.bot.taxiFlying)
        {
            reason = "chase_target_missing_current_hostile_or_invalid_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.targetGuid ||
            context.bot.victimGuid != candidate.targetGuid ||
            context.bot.chaseTargetGuid == candidate.targetGuid)
        {
            reason = "chase_target_already_chasing_current_victim";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "chase_target_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        CoreCommandMovementIdentity const movementIdentity =
            context.GetCoreCommandMovementIdentity();
        return Convert(context.coreActionRuntime->InspectChaseTarget(
            actorIdentity, movementIdentity, candidate.targetGuid,
            m_chaseDistance, m_chaseAngle));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "chase_target_command_runtime_missing");

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        CoreCommandMovementIdentity const movementIdentity =
            context.GetCoreCommandMovementIdentity();
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectChaseTarget(
                actorIdentity, movementIdentity, candidate.targetGuid,
                m_chaseDistance, m_chaseAngle);
        if (inspected.result != ActionResult::Success)
            return Convert(inspected);
        return Convert(context.coreActionRuntime->StartChaseTarget(
            actorIdentity, movementIdentity, candidate.targetGuid,
            m_chaseDistance, m_chaseAngle));
    }

private:
    bool IsValidConfiguration() const
    {
        return std::isfinite(m_chaseDistance) && m_chaseDistance >= 0.0f &&
            std::isfinite(m_chaseAngle);
    }

    ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate) const
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive ||
            !candidate.targetGuid || candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            !hostile || !hostile->alive || !IsValidConfiguration())
            return Reject(ActionResult::Impossible,
                          "chase_target_snapshot_victim_or_configuration_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "chase_target_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason
                                       : "chase_target_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    float m_chaseDistance = 1.0f;
    float m_chaseAngle = 0.0f;
    std::string m_name = "core_chase_target";
};
} // namespace PartyBotEngine

#endif
