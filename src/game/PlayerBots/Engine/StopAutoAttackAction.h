#ifndef MANGOS_PARTYBOT_STOP_AUTO_ATTACK_ACTION_H
#define MANGOS_PARTYBOT_STOP_AUTO_ATTACK_ACTION_H
#include "CoreCommandAction.h"
#include "PartySnapshot.h"

namespace PartyBotEngine
{
class StopAutoAttackAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }
    ThreatImpactEstimate EstimateThreatImpact(DecisionContext const& context,
                                               ActionCandidate const&) const override
    {
        ThreatImpactEstimate estimate;
        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.snapshotEpoch = context.snapshot.epoch;
        estimate.reason = "stop_auto_attack_emits_no_new_threat";
        return estimate;
    }
    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate,
                    std::string& reason) const override
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.victimGuid || context.bot.currentSpellId)
        {
            reason = "stop_auto_attack_missing_victim_or_active_spell_snapshot";
            return false;
        }
        return true;
    }
    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate,
                  std::string& reason) const override
    {
        if (candidate.targetGuid || !context.bot.victimGuid ||
            context.bot.currentSpellId)
        {
            reason = "stop_auto_attack_not_needed_from_snapshot";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.victimGuid || context.bot.currentSpellId)
            return Reject(ActionResult::Impossible, "stop_auto_attack_snapshot_intent_invalid");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "stop_auto_attack_command_runtime_missing");
        return ToExecutionResult(context.coreActionRuntime->InspectStopAutoAttack(
            context.GetCoreCommandActorIdentity(), context.bot.victimGuid));
    }
    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.bot.alive || candidate.targetGuid ||
            !context.bot.victimGuid || context.bot.currentSpellId)
            return Reject(ActionResult::Impossible, "stop_auto_attack_snapshot_intent_invalid");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible, "stop_auto_attack_command_runtime_missing");
        CoreCommandActorIdentity const actorIdentity =
            context.GetCoreCommandActorIdentity();
        Guid const expectedVictimGuid = context.bot.victimGuid;
        ActionExecutionResult const current = ToExecutionResult(
            context.coreActionRuntime->InspectStopAutoAttack(actorIdentity, expectedVictimGuid));
        if (current.result != ActionResult::Success)
            return current;
        return ToExecutionResult(
            context.coreActionRuntime->StartStopAutoAttack(actorIdentity, expectedVictimGuid));
    }

private:
    static ActionExecutionResult ToExecutionResult(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason ? command.reason : "stop_auto_attack_command_failed";
        return result;
    }
    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason;
        return rejected;
    }
    std::string m_name = "core_stop_auto_attack";
};
} // namespace PartyBotEngine
#endif
