#ifndef MANGOS_PARTYBOT_FOLLOW_PARTY_MEMBER_ACTION_H
#define MANGOS_PARTYBOT_FOLLOW_PARTY_MEMBER_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"
#include "Formation.h"

namespace PartyBotEngine
{
// Engine policy uses snapshot values and formation slots only.
// Native movement inspection and command dispatch belong to the host adapter.
class FollowPartyMemberAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "follow_movement_does_not_start_combat_or_generate_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        PartyMemberSnapshot const* target =
            context.snapshot.FindMember(candidate.targetGuid);
        if (!context.bot.alive || context.bot.inCombat || context.bot.victimGuid ||
            context.bot.currentSpellId || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            !target || !target->online || !target->alive ||
            target->mapId != context.snapshot.mapId ||
            target->instanceId != context.snapshot.instanceId)
        {
            reason = "follow_party_member_missing_or_invalid_snapshot_member";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!candidate.targetGuid)
        {
            reason = "follow_party_member_missing_target";
            return false;
        }
        if (IsSameTargetFollowRequestNoOp(
                candidate.targetGuid, candidate.formationSlot,
                context.bot.followTargetGuid, context.bot.followFormationSlot))
        {
            reason = "follow_party_member_already_following_target";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "follow_party_member_host_runtime_missing");
        CoreFollowActionResult const result =
            context.coreActionRuntime->InspectFollowPartyMember(
                context.GetCoreCommandActorIdentity(),
                context.GetCoreCommandGroupMemberIdentity(candidate.targetGuid),
                candidate.formationSlot);
        if (result.status == CoreFollowActionStatus::Ready)
            return Accept(result.reason);
        return ConvertHostResult(result);
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "follow_party_member_host_runtime_missing");
        FollowFormationOffset const offset =
            GetFollowFormationOffset(candidate.formationSlot);
        CoreFollowActionResult const result =
            context.coreActionRuntime->StartFollowPartyMember(
                context.GetCoreCommandActorIdentity(),
                context.GetCoreCommandGroupMemberIdentity(candidate.targetGuid),
                candidate.formationSlot, offset.distance, offset.angle);
        if (result.status == CoreFollowActionStatus::Started)
            return Accept(result.reason);
        return ConvertHostResult(result);
    }

private:
    static ActionExecutionResult Accept(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason ? reason : "follow_party_member_host_accepted";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult status, char const* reason)
    {
        ActionExecutionResult result;
        result.result = status;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult ConvertHostResult(CoreFollowActionResult const& host)
    {
        switch (host.status)
        {
            case CoreFollowActionStatus::Useless:
                return Reject(ActionResult::Useless,
                    host.reason ? host.reason : "follow_party_member_host_useless");
            case CoreFollowActionStatus::Impossible:
            case CoreFollowActionStatus::Unavailable:
                return Reject(ActionResult::Impossible,
                    host.reason ? host.reason : "follow_party_member_host_rejected");
            case CoreFollowActionStatus::Failed:
                return Reject(ActionResult::Failed,
                    host.reason ? host.reason : "follow_party_member_host_command_failed");
            case CoreFollowActionStatus::Ready:
            case CoreFollowActionStatus::Started:
            default:
                return Reject(ActionResult::Failed,
                    host.reason ? host.reason : "follow_party_member_host_unexpected_result");
        }
    }

    std::string m_name = "core_follow_party_member";
};
} // namespace PartyBotEngine

#endif
