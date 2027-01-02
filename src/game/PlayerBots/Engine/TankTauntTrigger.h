#ifndef MANGOS_PARTYBOT_TANK_TAUNT_TRIGGER_H
#define MANGOS_PARTYBOT_TANK_TAUNT_TRIGGER_H

#include "DecisionContext.h"
#include "TankTauntPolicy.h"
#include "Trigger.h"

namespace PartyBotEngine
{
class TankTauntTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }

    bool IsActive(DecisionContext const& context) const override
    {
        PartyRole const role = static_cast<PartyRole>(context.bot.roleId);
        return context.bot.online && context.bot.alive &&
            context.bot.isPlayerBot && context.bot.classId == 1u &&
            (role == PartyRole::Tank || role == PartyRole::MainTank) &&
            context.bot.mapId == context.snapshot.mapId &&
            context.bot.instanceId == context.snapshot.instanceId;
    }

    void CollectCandidates(DecisionContext const& context,
                           std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context) || !context.snapshot.hostilesComplete ||
            !FindUniqueWarriorTauntSpell(context.bot))
            return;

        for (HostileSnapshot const& hostile : context.snapshot.hostiles)
        {
            if (!IsWarriorTauntSnapshotEligible(
                    context.snapshot, context.bot, hostile.guid,
                    WarriorTauntSpellId))
                continue;

            ThreatImpactEstimate const impact = EstimateWarriorTauntThreatImpact(
                context.snapshot, context.bot, hostile.guid, WarriorTauntSpellId);
            if (impact.completeness != ThreatImpactCompleteness::Complete)
                continue;

            PartyMemberSnapshot const* victim =
                ResolveWarriorTauntVictim(context.snapshot, context.bot, hostile);
            if (!victim)
                continue;

            PartyRole const victimRole = static_cast<PartyRole>(victim->roleId);
            ActionCandidate candidate;
            candidate.actionName = "core_warrior_taunt";
            candidate.targetGuid = hostile.guid;
            candidate.spellId = WarriorTauntSpellId;
            candidate.basePriority = victimRole == PartyRole::Healer ? 520.0f :
                (victimRole == PartyRole::Support ? 470.0f : 440.0f);
            candidate.channel = ActionChannel::GlobalCooldown;
            candidates.push_back(candidate);
        }
    }

private:
    std::string m_name = "tank_warrior_taunt";
};
} // namespace PartyBotEngine

#endif
