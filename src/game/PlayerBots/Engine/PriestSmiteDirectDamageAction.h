#ifndef MANGOS_PARTYBOT_PRIEST_SMITE_DIRECT_DAMAGE_ACTION_H
#define MANGOS_PARTYBOT_PRIEST_SMITE_DIRECT_DAMAGE_ACTION_H

#include "CoreCommandAction.h"

namespace PartyBotEngine
{
// F66j's first real direct-damage adapter is intentionally diagnostic-only:
// Priest Smite rank 1, one live hostile, and the exact Main Tank assist target.
// It is not registered by ProductionStrategies.
class PriestSmiteDirectDamageAction final : public CoreCommandAction
{
public:
    static constexpr std::uint8_t PriestClassId = 5;
    static constexpr std::uint32_t SmiteRank1SpellId = 585;

    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        ThreatImpactEstimate estimate;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "priest_smite_direct_damage_runtime_unavailable";
        if (!context.coreActionRuntime ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid)
            return estimate;

        estimate = context.coreActionRuntime->EstimateDirectDamageThreatImpact(
            context.GetCoreCommandDirectDamageEstimateIdentity(
                candidate.mainTankAssistGuid, candidate.targetGuid,
                candidate.spellId));
        if (!estimate.snapshotEpoch)
            estimate.snapshotEpoch = context.snapshot.epoch;
        if (estimate.reason.empty())
            estimate.reason = "priest_smite_direct_damage_estimate_unresolved";
        return estimate;
    }

    bool IsPossible(
        DecisionContext const& context,
        ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (!context.bot.isPlayerBot || !context.bot.online ||
            !context.bot.alive || context.bot.classId != PriestClassId ||
            context.bot.roleId != static_cast<std::uint8_t>(PartyRole::RangedDamage) ||
            context.bot.currentSpellId ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid ||
            candidate.spellId != SmiteRank1SpellId ||
            candidate.channel != ActionChannel::GlobalCooldown ||
            !context.snapshot.groupId || !context.snapshot.hostilesComplete ||
            !context.snapshot.groupIdentity.IsValid() ||
            context.snapshot.groupIdentity.coreGroupId != context.snapshot.groupId ||
            context.snapshot.mapId != context.bot.mapId ||
            context.snapshot.instanceId != context.bot.instanceId)
        {
            reason = "priest_smite_direct_damage_invalid_actor_or_candidate";
            return false;
        }

        if (static_cast<std::uint32_t>(
                context.nowMs - context.snapshot.capturedAtMs) > 250u)
        {
            reason = "priest_smite_direct_damage_snapshot_stale";
            return false;
        }

        PartyMemberSnapshot const* mainTank = nullptr;
        std::size_t mainTankMatches = 0;
        for (PartyMemberSnapshot const& member : context.snapshot.members)
        {
            if (member.guid != candidate.mainTankAssistGuid)
                continue;
            mainTank = &member;
            ++mainTankMatches;
        }
        if (mainTankMatches != 1 || !mainTank ||
            !mainTank->online || !mainTank->alive || !mainTank->isMainTank ||
            mainTank->mapId != context.snapshot.mapId ||
            mainTank->instanceId != context.snapshot.instanceId ||
            mainTank->victimGuid != candidate.targetGuid)
        {
            reason = "priest_smite_direct_damage_main_tank_assist_unresolved";
            return false;
        }

        HostileSnapshot const* hostile = nullptr;
        std::size_t hostileMatches = 0;
        for (HostileSnapshot const& item : context.snapshot.hostiles)
        {
            if (item.guid != candidate.targetGuid)
                continue;
            hostile = &item;
            ++hostileMatches;
        }
        if (hostileMatches != 1 || !hostile || !hostile->alive ||
            hostile->crowdControlProtected ||
            hostile->victimGuid != candidate.mainTankAssistGuid)
        {
            reason = "priest_smite_direct_damage_hostile_unavailable_or_cc";
            return false;
        }

        return true;
    }

    bool IsUseful(
        DecisionContext const& context,
        ActionCandidate const& candidate,
        std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!hostile || !hostile->alive || hostile->crowdControlProtected)
        {
            reason = "priest_smite_direct_damage_target_not_actionable";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->CanCastDirectDamage(
                context.GetCoreCommandDirectDamageIdentity(
                    candidate.mainTankAssistGuid, candidate.targetGuid,
                    candidate.spellId)))
            return Reject("priest_smite_direct_damage_live_preflight_rejected");
        return Success("priest_smite_direct_damage_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context,
        ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime || !candidate.actionId ||
            candidate.threatActionId != candidate.actionId ||
            !candidate.mainTankAssistGuid || !candidate.targetGuid ||
            candidate.spellId != SmiteRank1SpellId)
            return Reject("priest_smite_direct_damage_action_identity_invalid");

        if (!context.coreActionRuntime->StartDirectDamage(
                context, candidate.mainTankAssistGuid, candidate.targetGuid,
                candidate.spellId, candidate.actionId,
                candidate.threatActionId))
            return Reject("priest_smite_direct_damage_core_cast_rejected");

        return Success("priest_smite_direct_damage_core_cast_started");
    }

private:
    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult Success(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason;
        return result;
    }

    std::string m_name = "core_priest_smite_direct_damage";
};
} // namespace PartyBotEngine

#endif
