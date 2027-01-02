#ifndef MANGOS_PARTYBOT_TANK_SHIELD_BLOCK_TRIGGER_H
#define MANGOS_PARTYBOT_TANK_SHIELD_BLOCK_TRIGGER_H
#include "DecisionContext.h"
#include "TankShieldBlockPolicy.h"
#include "Trigger.h"
namespace PartyBotEngine
{
class TankShieldBlockTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }
    bool IsActive(DecisionContext const& context) const override
    {
        PartyRole const role = static_cast<PartyRole>(context.bot.roleId);
        return context.snapshot.groupId && context.bot.isPlayerBot && context.bot.classId == 1u &&
            (role == PartyRole::Tank || role == PartyRole::MainTank) && context.bot.online && context.bot.alive &&
            context.bot.inCombat && !context.bot.currentSpellId && context.bot.mapId == context.snapshot.mapId &&
            context.bot.instanceId == context.snapshot.instanceId;
    }
    void CollectCandidates(DecisionContext const& context, std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context)) return;
        TankShieldBlockSpellSnapshot const* spell = FindUniqueWarriorShieldBlockSpell(context.bot);
        if (!spell || !IsWarriorShieldBlockSnapshotEligible(context.snapshot, context.bot, spell->spellId)) return;
        ActionCandidate candidate;
        candidate.actionName = "core_warrior_shield_block";
        candidate.targetGuid = context.bot.guid;
        candidate.spellId = spell->spellId;
        candidate.basePriority = 580.0f;
        candidate.channel = ActionChannel::GlobalCooldown;
        candidates.push_back(candidate);
    }
private:
    std::string m_name = "tank_warrior_shield_block";
};
}
#endif
