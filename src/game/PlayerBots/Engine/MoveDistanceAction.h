#ifndef MANGOS_PARTYBOT_MOVE_DISTANCE_ACTION_H
#define MANGOS_PARTYBOT_MOVE_DISTANCE_ACTION_H
#include "CoreCommandAction.h"
#include "PartySnapshot.h"
#include <cmath>
#include <string>
namespace PartyBotEngine
{
// Request Core's native Distancing generator away from the established current
// victim. Engine supplies only target GUID + distance; the owning-Map host
// validates geometry and the live Chase/Follow stack before native MoveDistance.
// Core retains its native stacking and exact underlying-generator restoration.
class MoveDistanceAction final : public CoreCommandAction
{
public:
    explicit MoveDistanceAction(float distance = 8.0f) : m_distance(distance) {}
    std::string const& GetName() const override { return m_name; }
    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "move_distance_request_has_no_synchronous_threat_mutation";
        return estimate;
    }
    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        HostileSnapshot const* hostile = context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive ||
            !candidate.targetGuid || candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            !hostile || !hostile->alive || !hostile->positionValid ||
            !IsValidConfiguration() || !std::isfinite(context.bot.x) ||
            !std::isfinite(context.bot.y) || !std::isfinite(context.bot.z))
        {
            reason = "move_distance_missing_current_victim_or_invalid_snapshot";
            return false;
        }
        return true;
    }
    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        HostileSnapshot const* hostile = context.snapshot.FindHostile(candidate.targetGuid);
        if (!candidate.targetGuid || candidate.targetGuid != context.bot.victimGuid ||
            !hostile || !hostile->alive || !hostile->positionValid ||
            !IsValidConfiguration())
        {
            reason = "move_distance_current_victim_unavailable";
            return false;
        }
        return true;
    }
protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success) return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "move_distance_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity = context.GetCoreCommandActorIdentity();
        CoreCommandMovementIdentity const movementIdentity = context.GetCoreCommandMovementIdentity();
        return Convert(context.coreActionRuntime->InspectMoveDistance(
            actorIdentity, movementIdentity, candidate.targetGuid, m_distance));
    }
    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success) return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "move_distance_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity = context.GetCoreCommandActorIdentity();
        CoreCommandMovementIdentity const movementIdentity = context.GetCoreCommandMovementIdentity();
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectMoveDistance(
                actorIdentity, movementIdentity, candidate.targetGuid, m_distance);
        if (inspected.result != ActionResult::Success) return Convert(inspected);
        return Convert(context.coreActionRuntime->StartMoveDistance(
            actorIdentity, movementIdentity, candidate.targetGuid, m_distance));
    }
private:
    bool IsValidConfiguration() const
    {
        return std::isfinite(m_distance) && m_distance > 0.0f && m_distance <= 40.0f;
    }
    ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate) const
    {
        HostileSnapshot const* hostile = context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.online || !context.bot.alive ||
            !candidate.targetGuid || candidate.targetGuid == context.bot.guid ||
            candidate.targetGuid != context.bot.victimGuid ||
            !hostile || !hostile->alive || !hostile->positionValid ||
            !IsValidConfiguration())
            return Reject(ActionResult::Impossible,
                          "move_distance_snapshot_victim_or_configuration_invalid");
        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "move_distance_snapshot_intent_valid";
        return accepted;
    }
    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "move_distance_command_failed";
        return result;
    }
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }
    float m_distance = 8.0f;
    std::string m_name = "core_move_distance";
};
} // namespace PartyBotEngine
#endif
