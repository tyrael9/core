#ifndef MANGOS_PARTYBOT_TANK_SHIELD_WALL_TRIGGER_H
#define MANGOS_PARTYBOT_TANK_SHIELD_WALL_TRIGGER_H
#include "DecisionContext.h"
#include "TankShieldWallPolicy.h"
#include "Trigger.h"
namespace PartyBotEngine
{
class TankShieldWallTrigger final : public Trigger
{
public:
    std::string const& GetName() const override { return m_name; }
    bool IsActive(DecisionContext const& context) const override
    {
        PartyRole const role = static_cast<PartyRole>(context.bot.roleId);
        return context.snapshot.groupId && context.bot.isPlayerBot && context.bot.classId == 1u &&
            (role == PartyRole::Tank || role == PartyRole::MainTank) &&
            context.bot.online && context.bot.alive && context.bot.inCombat &&
            !context.bot.currentSpellId && context.bot.maxHealth &&
            static_cast<std::uint64_t>(context.bot.health) * 5u <
                static_cast<std::uint64_t>(context.bot.maxHealth) * 2u &&
            context.bot.mapId == context.snapshot.mapId &&
            context.bot.instanceId == context.snapshot.instanceId &&
            HasUniqueWarriorShieldWallIncomingHostile(context.snapshot, context.bot);
    }
    void CollectCandidates(DecisionContext const& context, std::vector<ActionCandidate>& candidates) const override
    {
        if (!IsActive(context)) return;
        TankShieldWallSpellSnapshot const* spell = FindUniqueWarriorShieldWallSpell(context.bot);
        if (!spell || !IsWarriorShieldWallSnapshotEligible(context.snapshot, context.bot, spell->spellId)) return;
        ActionCandidate candidate;
        candidate.actionName = "core_warrior_shield_wall";
        candidate.targetGuid = context.bot.guid;
        candidate.spellId = spell->spellId;
        // Last Stand (620) retains priority; Shield Wall outranks Shield Block (580).
        candidate.basePriority = 610.0f;
        candidate.channel = ActionChannel::GlobalCooldown;
        candidates.push_back(candidate);
    }
private:
    std::string m_name = "tank_warrior_shield_wall";
};
}
#endif
