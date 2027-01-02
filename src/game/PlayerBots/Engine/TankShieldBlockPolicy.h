#ifndef MANGOS_PARTYBOT_TANK_SHIELD_BLOCK_POLICY_H
#define MANGOS_PARTYBOT_TANK_SHIELD_BLOCK_POLICY_H
#include "DecisionContext.h"
#include "WarriorDefensiveSpellIds.h"
namespace PartyBotEngine
{
inline TankShieldBlockSpellSnapshot const* FindUniqueWarriorShieldBlockSpell(PartyMemberSnapshot const& bot)
{
    TankShieldBlockSpellSnapshot const* found = nullptr;
    for (TankShieldBlockSpellSnapshot const& spell : bot.tankShieldBlockSpells) {
        if (spell.spellId != WarriorShieldBlockSpellId) continue;
        if (found) return nullptr;
        found = &spell;
    }
    if (!found || !found->supportedBlockAura || !found->ready || found->hasGlobalCooldown ||
        found->auraActive || !found->hasShield || !found->defensiveStance ||
        (found->powerCost && found->powerType != bot.powerType) || found->powerCost > bot.power) return nullptr;
    return found;
}
inline bool IsWarriorShieldBlockSnapshotEligible(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot, std::uint32_t spellId)
{
    PartyRole const role = static_cast<PartyRole>(bot.roleId);
    if (!snapshot.groupId || !bot.guid || !bot.isPlayerBot || bot.classId != 1u ||
        (role != PartyRole::Tank && role != PartyRole::MainTank) ||
        !bot.online || !bot.alive || !bot.inCombat || bot.currentSpellId ||
        bot.mapId != snapshot.mapId || bot.instanceId != snapshot.instanceId) return false;
    TankShieldBlockSpellSnapshot const* spell = FindUniqueWarriorShieldBlockSpell(bot);
    return spell && spell->spellId == spellId;
}
inline ThreatImpactEstimate EstimateWarriorShieldBlockThreatImpact(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot, std::uint32_t spellId)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "warrior_shield_block_snapshot_ineligible";
    if (!IsWarriorShieldBlockSnapshotEligible(snapshot, bot, spellId)) return estimate;
    estimate.completeness = ThreatImpactCompleteness::NoThreat;
    estimate.reason = "warrior_shield_block_self_aura_no_threat";
    return estimate;
}
}
#endif
