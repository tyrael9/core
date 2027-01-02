#ifndef MANGOS_PARTYBOT_HARD_CONSTRAINT_MOVEMENT_RECOVERY_TRIGGER_H
#define MANGOS_PARTYBOT_HARD_CONSTRAINT_MOVEMENT_RECOVERY_TRIGGER_H

#include "DecisionContext.h"
#include "HardActionConstraints.h"
#include "Trigger.h"

namespace PartyBotEngine
{
// Stop only an already accepted Engine-owned PointMovement request when a
// current spatial hard constraint applies to this Bot. The snapshot does not
// carry the request's destination/path, so any active spatial constraint makes
// the remaining trajectory unproven and is handled conservatively by stopping.
class HardConstraintMovementRecoveryTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }

    bool IsActive(DecisionContext const& context) const override
    {
        if (!context.bot.guid || !context.bot.online || !context.bot.alive ||
            !context.bot.pointMovementRequestIdentity ||
            !context.bot.pointMovementPointId ||
            !context.encounter.active || !context.encounter.encounterId ||
            !context.snapshot.epoch)
            return false;

        HardActionConstraintSet const& set =
            context.snapshot.hardActionConstraints;
        if (set.coverage == HardActionConstraintCoverage::NotConfigured ||
            !set.IsValidForSnapshot(context.snapshot.epoch))
            return false;

        for (HardActionConstraint const& constraint : set.constraints)
        {
            if (constraint.actorGuid != context.bot.guid ||
                constraint.encounterId != context.encounter.encounterId ||
                constraint.IsExpired(context.nowMs))
                continue;
            if (constraint.kind == HardActionConstraintKind::NoMovement ||
                constraint.kind == HardActionConstraintKind::StayWithinRadius2D ||
                constraint.kind == HardActionConstraintKind::StayOutsideRadius2D)
                return true;
        }
        return false;
    }

    void CollectCandidates(
        DecisionContext const& context,
        std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context))
            return;

        ActionCandidate candidate;
        candidate.actionName = "core_stop_point_movement";
        candidate.basePriority = 1000.0f;
        candidate.channel = ActionChannel::Movement;
        candidate.capabilities = ActionCapabilityMovementCancellation;
        candidates.push_back(candidate);
    }

private:
    std::string m_name = "hard_constraint_movement_recovery";
};
} // namespace PartyBotEngine

#endif
