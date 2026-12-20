#ifndef MANGOS_PARTYBOT_DISMOUNT_FOR_COMBAT_ACTION_H
#define MANGOS_PARTYBOT_DISMOUNT_FOR_COMBAT_ACTION_H

#include "CoreCommandAction.h"
#include "PartySnapshot.h"

#include <string>

namespace PartyBotEngine
{
// Dismount only when the value snapshot reports a mounted Bot with a selected
// hostile. Engine retains that snapshot policy and transports detached actor
// identity plus the hostile GUID; the owning-Map host owns live Core validation.
class DismountForCombatAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "dismount_for_combat_emits_no_damage_or_threat";
        return estimate;
    }

    bool IsPossible(DecisionContext const& context,
                    ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        HostileSnapshot const* hostile =
            context.snapshot.FindHostile(candidate.targetGuid);
        if (!context.bot.alive || !context.bot.mounted ||
            context.bot.taxiFlying || !candidate.targetGuid ||
            candidate.targetGuid == context.bot.guid ||
            context.bot.selectionGuid != candidate.targetGuid ||
            !hostile || !hostile->alive)
        {
            reason = "dismount_for_combat_not_mounted_for_selected_hostile";
            return false;
        }
        return true;
    }

    bool IsUseful(DecisionContext const& context,
                  ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (!context.bot.mounted || context.bot.taxiFlying ||
            !candidate.targetGuid ||
            context.bot.selectionGuid != candidate.targetGuid)
        {
            reason = "dismount_for_combat_not_needed_from_snapshot";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context,
        ActionCandidate const& candidate) const override
    {
        std::string reason;
        if (!IsPossible(context, candidate, reason))
            return Reject(ActionResult::Impossible,
                          "dismount_for_combat_not_mounted_for_selected_hostile");
        if (!IsUseful(context, candidate, reason))
            return Reject(ActionResult::Useless,
                          "dismount_for_combat_not_needed_from_snapshot");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "dismount_for_combat_command_runtime_missing");

        return Convert(context.coreActionRuntime->InspectDismountForCombat(
            context.GetCoreCommandActorIdentity(), candidate.targetGuid));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "dismount_for_combat_command_runtime_missing");

        return Convert(context.coreActionRuntime->StartDismountForCombat(
            context.GetCoreCommandActorIdentity(), candidate.targetGuid));
    }

private:
    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason
            ? command.reason : "dismount_for_combat_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason ? reason : "dismount_for_combat_command_rejected";
        return rejected;
    }

    std::string m_name = "core_dismount_for_combat";
};
} // namespace PartyBotEngine

#endif
