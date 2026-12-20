#ifndef MANGOS_PARTYBOT_CANCEL_OWN_CAST_ACTION_H
#define MANGOS_PARTYBOT_CANCEL_OWN_CAST_ACTION_H

#include "CoreCommandAction.h"
#include "SpellSnapshotTypes.h"

#include <string>

namespace PartyBotEngine
{
// Cancel only the exact in-flight root Spell previously started by this
// Engine bot. Snapshot and command payloads contain scalar spell identity only;
// the owning-Map host re-resolves the current slot and correlation before it
// invokes Core's canonical interruption path.
class CancelOwnCastAction final : public CoreCommandAction
{
public:
    std::string const& GetName() const override { return m_name; }

    ThreatImpactEstimate EstimateThreatImpact(
        DecisionContext const& context, ActionCandidate const&) const override
    {
        // PREPARING has not applied a target effect, so cancelling it has no
        // threat recipients. DELAYED may have partial/immediate impacts and
        // CASTING cleanup may remove target auras with script/proc side effects;
        // those states must fail closed until the complete Core aftermath is
        // audited rather than being treated as a free action.
        ThreatImpactEstimate estimate;
        estimate.snapshotEpoch = context.snapshot.epoch;
        if (context.bot.currentSpellState !=
            static_cast<std::uint32_t>(SpellSnapshotState::Preparing))
        {
            estimate.completeness = ThreatImpactCompleteness::Unknown;
            estimate.reason = "cancel_own_cast_state_cleanup_threat_not_fully_audited";
            return estimate;
        }

        estimate.completeness = ThreatImpactCompleteness::NoThreat;
        estimate.reason = "cancel_own_preparing_cast_has_no_applied_spell_effect";
        return estimate;
    }

    bool IsPossible(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (!context.bot.online || !context.bot.alive ||
            !context.bot.currentSpellEngineAction ||
            !context.bot.currentSpellActionId ||
            !candidate.spellId ||
            candidate.spellId != context.bot.currentSpellId ||
            candidate.targetGuid ||
            !IsSupportedSpellSnapshotSlot(context.bot.currentSpellType))
        {
            reason = "cancel_own_cast_missing_engine_owned_spell_snapshot";
            return false;
        }
        return true;
    }

    bool IsUseful(
        DecisionContext const& context, ActionCandidate const& candidate,
        std::string& reason) const override
    {
        if (!candidate.spellId ||
            candidate.spellId != context.bot.currentSpellId ||
            !context.bot.currentSpellEngineAction ||
            !context.bot.currentSpellActionId ||
            !IsSupportedSpellSnapshotSlot(context.bot.currentSpellType) ||
            !IsCancellableSpellSnapshotState(context.bot.currentSpellState))
        {
            reason = "cancel_own_cast_spell_not_cancellable";
            return false;
        }
        return true;
    }

protected:
    ActionExecutionResult ValidateCoreCommand(
        DecisionContext const& context, ActionCandidate const& candidate) const override
    {
        std::string reason;
        if (!IsPossible(context, candidate, reason))
            return Reject(ActionResult::Impossible,
                          "cancel_own_cast_missing_engine_owned_spell_snapshot");
        if (!IsUseful(context, candidate, reason))
            return Reject(ActionResult::Useless,
                          "cancel_own_cast_spell_not_cancellable");
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "cancel_own_cast_command_runtime_missing");

        return Convert(context.coreActionRuntime->InspectCancelOwnCast(
            context.GetCoreCommandActorIdentity(), candidate.spellId,
            context.GetCoreCommandCastIdentity()));
    }

    ActionExecutionResult ExecuteCoreCommand(
        DecisionContext& context, ActionCandidate const& candidate) override
    {
        if (!context.coreActionRuntime)
            return Reject(ActionResult::Impossible,
                          "cancel_own_cast_command_runtime_missing");

        return Convert(context.coreActionRuntime->StartCancelOwnCast(
            context.GetCoreCommandActorIdentity(), candidate.spellId,
            context.GetCoreCommandCastIdentity()));
    }

private:
    static ActionExecutionResult Convert(CoreCommandResult const& command)
    {
        ActionExecutionResult result;
        result.result = command.result;
        result.reason = command.reason
            ? command.reason : "cancel_own_cast_command_failed";
        return result;
    }

    static ActionExecutionResult Reject(ActionResult result, char const* reason)
    {
        ActionExecutionResult rejected;
        rejected.result = result;
        rejected.reason = reason ? reason : "cancel_own_cast_command_rejected";
        return rejected;
    }

    std::string m_name = "core_cancel_own_cast";
};
} // namespace PartyBotEngine

#endif
