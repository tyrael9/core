#ifndef MANGOS_PARTYBOT_TANK_SHIELD_WALL_ACTION_H
#define MANGOS_PARTYBOT_TANK_SHIELD_WALL_ACTION_H
#include "CoreAction.h"
#include "TankShieldWallPolicy.h"
namespace PartyBotEngine
{
class TankShieldWallAction final : public CoreAction
{
public:
    std::string const& GetName() const override { return m_name; }
    bool IsPossible(DecisionContext const& context, ActionCandidate const& candidate, std::string& reason) const override
    {
        if (candidate.targetGuid != context.bot.guid ||
            !IsWarriorShieldWallSnapshotEligible(context.snapshot, context.bot, candidate.spellId))
        { reason = "warrior_shield_wall_snapshot_ineligible"; return false; }
        return true;
    }
    bool IsUseful(DecisionContext const& context, ActionCandidate const& candidate, std::string& reason) const override
    {
        ThreatImpactEstimate const estimate =
            EstimateWarriorShieldWallThreatImpact(context.snapshot, context.bot, candidate.spellId);
        if (estimate.completeness != ThreatImpactCompleteness::NoThreat) { reason = estimate.reason; return false; }
        if (!context.coreActionRuntime) { reason = "warrior_shield_wall_live_preflight_unavailable"; return false; }
        char const* rejection = context.coreActionRuntime->GetWarriorShieldWallPreflightRejectionReason(
            context, candidate.targetGuid, candidate.spellId);
        if (rejection) { reason = rejection; return false; }
        return true;
    }
    ThreatImpactEstimate EstimateThreatImpact(DecisionContext const& context, ActionCandidate const& candidate) const override
    { return EstimateWarriorShieldWallThreatImpact(context.snapshot, context.bot, candidate.spellId); }
protected:
    ActionExecutionResult ValidateCoreAction(DecisionContext const& context, ActionCandidate const& candidate,
        CoreActionResolution const&) const override
    {
        if (!context.coreActionRuntime) return Reject("warrior_shield_wall_live_preflight_unavailable");
        char const* rejection = context.coreActionRuntime->GetWarriorShieldWallPreflightRejectionReason(
            context, candidate.targetGuid, candidate.spellId);
        return rejection ? Reject(rejection) : Success("warrior_shield_wall_live_preflight_passed");
    }
    ActionExecutionResult ExecuteCore(DecisionContext& context, ActionCandidate const& candidate,
        CoreActionResolution const&) override
    {
        if (!context.coreActionRuntime ||
            !context.coreActionRuntime->StartWarriorShieldWall(context, candidate.targetGuid, candidate.spellId))
            return Reject("warrior_shield_wall_core_cast_rejected");
        return Success("warrior_shield_wall_core_cast_started");
    }
private:
    static ActionExecutionResult Success(char const* reason) {
        ActionExecutionResult result; result.result = ActionResult::Success; result.reason = reason; return result;
    }
    static ActionExecutionResult Reject(char const* reason) {
        ActionExecutionResult result; result.result = ActionResult::Impossible; result.reason = reason; return result;
    }
    std::string m_name = "core_warrior_shield_wall";
};
}
#endif
