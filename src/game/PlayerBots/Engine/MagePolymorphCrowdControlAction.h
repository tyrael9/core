#ifndef MANGOS_PARTYBOT_MAGE_POLYMORPH_CROWD_CONTROL_ACTION_H
#define MANGOS_PARTYBOT_MAGE_POLYMORPH_CROWD_CONTROL_ACTION_H

#include "CoreAction.h"

namespace PartyBotEngine
{
// F66m is a deliberately narrow vertical slice: Mage Polymorph rank 1 only.
// This action is registered by the Core simulator fixture, never by production
// strategy registration.
class MagePolymorphCrowdControlAction final : public CoreAction
{
public:
    static std::uint32_t const SpellId = 118u;
    static std::uint8_t const MageClassId = 8u;

    std::string const& GetName() const override { return m_name; }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.snapshot.hostilesComplete ||
            !context.bot.isPlayerBot || !context.bot.online || !context.bot.alive ||
            context.bot.currentSpellId || context.bot.classId != MageClassId ||
            context.bot.roleId != static_cast<std::uint8_t>(PartyRole::RangedDamage) ||
            candidate.spellId != SpellId ||
            candidate.channel != ActionChannel::GlobalCooldown ||
            !candidate.targetGuid || !context.snapshot.groupId ||
            context.snapshot.mapId != context.bot.mapId ||
            context.snapshot.instanceId != context.bot.instanceId)
        {
            reason = "mage_polymorph_snapshot_or_spell_unavailable";
            return false;
        }

        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!hostile || !hostile->alive || hostile->crowdControlProtected)
        {
            reason = "mage_polymorph_target_not_eligible";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (context.coordinator.HasReservation(
                ReservationType::CrowdControl, candidate.targetGuid, 0u,
                context.nowMs))
        {
            reason = "mage_polymorph_target_reserved";
            return false;
        }
        return true;
    }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context,
        ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "mage_polymorph_no_direct_threat";
        return estimate;
    }

protected:
    ActionExecutionResult ValidateCoreAction(
        DecisionContext const& context, ActionCandidate const& candidate,
        CoreActionResolution const&) const override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->CanCastCrowdControl(
                context, candidate.targetGuid, candidate.spellId))
            return Reject("mage_polymorph_live_preflight_rejected");
        return Success("mage_polymorph_live_preflight_passed");
    }

    ActionExecutionResult ExecuteCore(
        DecisionContext& context, ActionCandidate const& candidate,
        CoreActionResolution const&) override
    {
        if (!context.coreActionRuntime || !candidate.actionId ||
            !context.coreActionRuntime->StartCrowdControl(
                context, candidate.targetGuid, candidate.spellId,
                candidate.actionId))
            return Reject("mage_polymorph_core_cast_rejected");
        return Success("mage_polymorph_core_cast_started");
    }

private:
    static ActionExecutionResult Success(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Success;
        result.reason = reason;
        return result;
    }

    static ActionExecutionResult Reject(char const* reason)
    {
        ActionExecutionResult result;
        result.result = ActionResult::Impossible;
        result.reason = reason;
        return result;
    }

    std::string m_name = "core_mage_polymorph_crowd_control";
};
} // namespace PartyBotEngine

#endif
