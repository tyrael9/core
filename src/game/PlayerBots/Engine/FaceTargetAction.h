#ifndef MANGOS_PARTYBOT_FACE_TARGET_ACTION_H
#define MANGOS_PARTYBOT_FACE_TARGET_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

#include <cmath>

namespace PartyBotEngine
{
// Face the currently selected hostile using Core's native facing-only spline.
// Snapshot geometry remains policy; the owning-Map host owns all live Core
// reads and invokes the ordinary native facing command.
class FaceTargetAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "face_target_orientation_only_no_threat";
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
            context.bot.selectionGuid != candidate.targetGuid ||
            !hostile || !hostile->alive || !hostile->positionValid ||
            !std::isfinite(hostile->x) || !std::isfinite(hostile->y) ||
            !std::isfinite(context.bot.x) || !std::isfinite(context.bot.y) ||
            !std::isfinite(context.bot.orientation))
        {
            reason = "face_target_missing_selected_hostile_or_position";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!hostile || !hostile->positionValid ||
            !std::isfinite(hostile->x) || !std::isfinite(hostile->y) ||
            !std::isfinite(context.bot.x) || !std::isfinite(context.bot.y) ||
            !std::isfinite(context.bot.orientation))
        {
            reason = "face_target_snapshot_position_unavailable";
            return false;
        }

        float const dx = hostile->x - context.bot.x;
        float const dy = hostile->y - context.bot.y;
        if (dx == 0.0f && dy == 0.0f)
        {
            reason = "face_target_same_position";
            return false;
        }

        // Core HasInArc(target) uses a pi-radian arc (a 180-degree front arc).
        // The snapshot check avoids dispatching an already-satisfied action;
        // the owning-Map command host repeats the authoritative live check.
        float const targetAngle = std::atan2(dy, dx);
        float const delta = std::atan2(
            std::sin(targetAngle - context.bot.orientation),
            std::cos(targetAngle - context.bot.orientation));
        float const halfFrontArc = 1.57079632679489661923f;
        if (std::fabs(delta) <= halfFrontArc)
        {
            reason = "face_target_already_in_front";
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
        return ToExecutionResult(context.coreActionRuntime->InspectFaceTarget(
            context.GetCoreCommandActorIdentity(), candidate.targetGuid));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        ActionExecutionResult const snapshot = CheckSnapshotIntent(context, candidate);
        if (snapshot.result != ActionResult::Success)
            return snapshot;

        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        CoreCommandResult const inspected =
            context.coreActionRuntime->InspectFaceTarget(actorIdentity, candidate.targetGuid);
        if (inspected.result != ActionResult::Success)
            return ToExecutionResult(inspected);
        return ToExecutionResult(
            context.coreActionRuntime->StartFaceTarget(actorIdentity, candidate.targetGuid));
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
            !hostile || !hostile->alive || !hostile->positionValid ||
            !std::isfinite(hostile->x) || !std::isfinite(hostile->y) ||
            !std::isfinite(context.bot.x) || !std::isfinite(context.bot.y) ||
            !std::isfinite(context.bot.orientation))
            return Reject(ActionResult::Impossible,
                          "face_target_snapshot_intent_invalid");

        ActionExecutionResult accepted;
        accepted.result = ActionResult::Success;
        accepted.reason = "face_target_snapshot_intent_valid";
        return accepted;
    }

    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "face_target_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }

    std::string m_name = "core_face_target";
};
} // namespace PartyBotEngine

#endif
