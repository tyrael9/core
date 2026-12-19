#ifndef MANGOS_PARTYBOT_MOVE_POINT_ACTION_H
#define MANGOS_PARTYBOT_MOVE_POINT_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace PartyBotEngine
{
// Start a bounded actor-only point move through Core's generic request-token
// observer seam. Engine transports only Action/Point IDs and scalar geometry.
// Action/Encounter correlation and request identity remain in the Bot host.
// A successful Execute means the request was accepted; only a later typed
// PointMovementTerminalEvent can prove arrival.
class MovePointAction final : public CoreCommandAction
{
public:
    explicit MovePointAction(float arrivalTolerance = 1.5f,
                             float speed = 0.0f,
                             float finalOrientation = -10.0f)
        : m_arrivalTolerance(arrivalTolerance), m_speed(speed),
          m_finalOrientation(finalOrientation) {}

    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "move_point_request_has_no_synchronous_threat_mutation";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.online || !context.bot.alive ||
            context.bot.inCombat || context.bot.victimGuid ||
            context.bot.currentSpellId || candidate.targetGuid ||
            !candidate.hasDestination ||
            !std::isfinite(context.bot.x) ||
            !std::isfinite(context.bot.y) ||
            !std::isfinite(context.bot.z) ||
            !IsFiniteDestination(candidate) || !IsValidConfiguration())
        {
            reason = "move_point_invalid_actor_or_destination_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.hasDestination ||
            !IsFiniteDestination(candidate) || !IsValidConfiguration())
        {
            reason = "move_point_destination_unavailable";
            return false;
        }

        float const dx = context.bot.x - candidate.destinationX;
        float const dy = context.bot.y - candidate.destinationY;
        float const dz = context.bot.z - candidate.destinationZ;
        if (dx * dx + dy * dy + dz * dz <=
            m_arrivalTolerance * m_arrivalTolerance)
        {
            reason = "move_point_destination_already_reached";
            return false;
        }
        return true;
    }

    static std::uint32_t PointIdForAction(ActionId actionId)
    {
        std::uint32_t pointId = static_cast<std::uint32_t>(
            actionId & static_cast<ActionId>(0xffffffffu));
        return pointId ? pointId : 1u;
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
            return Reject(ActionResult::Impossible, "move_point_command_runtime_missing");
        return Convert(context.coreActionRuntime->InspectMovePoint(
            context.GetCoreCommandContext(), candidate.actionId,
            PointIdForAction(candidate.actionId),
            candidate.destinationX, candidate.destinationY, candidate.destinationZ,
            m_arrivalTolerance, m_speed, m_finalOrientation));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const intent = CheckSnapshotIntent(context, candidate);
        if (intent.result != ActionResult::Success)
            return intent;
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "move_point_command_runtime_missing");

        CoreCommandContext const commandContext = context.GetCoreCommandContext();
        std::uint32_t const pointId = PointIdForAction(candidate.actionId);
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectMovePoint(
                commandContext, candidate.actionId, pointId,
                candidate.destinationX, candidate.destinationY, candidate.destinationZ,
                m_arrivalTolerance, m_speed, m_finalOrientation);
        if (inspected.result != ActionResult::Success)
            return Convert(inspected);

        return Convert(context.coreActionRuntime->StartMovePoint(
            commandContext, candidate.actionId, pointId,
            candidate.destinationX, candidate.destinationY, candidate.destinationZ,
            m_arrivalTolerance, m_speed, m_finalOrientation));
    }

private:
    bool IsValidConfiguration() const
    {
        return std::isfinite(m_arrivalTolerance) && m_arrivalTolerance > 0.0f &&
            std::isfinite(m_speed) && m_speed >= 0.0f &&
            std::isfinite(m_finalOrientation);
    }

    static bool IsFiniteDestination(ActionCandidate const& candidate)
    {
        return std::isfinite(candidate.destinationX) &&
            std::isfinite(candidate.destinationY) &&
            std::isfinite(candidate.destinationZ);
    }

    ActionExecutionResult CheckSnapshotIntent(
        DecisionContext const& context, ActionCandidate const& candidate) const
    {
        if (!candidate.actionId || !context.bot.online || !context.bot.alive ||
            context.bot.inCombat || context.bot.victimGuid ||
            context.bot.currentSpellId || candidate.targetGuid ||
            !candidate.hasDestination ||
            !std::isfinite(context.bot.x) ||
            !std::isfinite(context.bot.y) ||
            !std::isfinite(context.bot.z) ||
            !IsFiniteDestination(candidate) || !IsValidConfiguration())
            return Reject(ActionResult::Impossible,
                          "move_point_snapshot_or_configuration_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "move_point_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "move_point_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    float m_arrivalTolerance;
    float m_speed;
    float m_finalOrientation;
    std::string m_name = "core_move_point";
};
} // namespace PartyBotEngine

#endif
