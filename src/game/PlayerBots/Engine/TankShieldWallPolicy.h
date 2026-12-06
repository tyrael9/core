#ifndef MANGOS_PARTYBOT_TANK_SHIELD_WALL_POLICY_H
#define MANGOS_PARTYBOT_TANK_SHIELD_WALL_POLICY_H
#include "DecisionContext.h"
#include "WarriorDefensiveSpellIds.h"
namespace PartyBotEngine
{
inline TankShieldWallSpellSnapshot const* FindUniqueWarriorShieldWallSpell(PartyMemberSnapshot const& bot)
{
    TankShieldWallSpellSnapshot const* found = nullptr;
    for (TankShieldWallSpellSnapshot const& spell : bot.tankShieldWallSpells)
    {
        if (spell.spellId != WarriorShieldWallSpellId) continue;
        if (found) return nullptr;
        found = &spell;
    }
    if (!found || !found->supportedDamageReduction || !found->ready ||
        found->hasGlobalCooldown || found->auraActive || !found->hasShield ||
        !found->defensiveStance ||
        (found->powerCost && found->powerType != bot.powerType) ||
        found->powerCost > bot.power) return nullptr;
    return found;
}
inline bool HasUniqueWarriorShieldWallIncomingHostile(PartySnapshot const& snapshot, PartyMemberSnapshot const& bot)
{
    if (!snapshot.hostilesComplete || !bot.guid || snapshot.hostiles.empty()) return false;
    bool incoming = false;
    for (std::size_t i = 0; i < snapshot.hostiles.size(); ++i)
    {
        HostileSnapshot const& hostile = snapshot.hostiles[i];
        if (!hostile.guid) return false;
        for (std::size_t prior = 0; prior < i; ++prior)
            if (snapshot.hostiles[prior].guid == hostile.guid) return false;
        if (hostile.alive && !hostile.crowdControlProtected && hostile.victimGuid == bot.guid)
            incoming = true;
    }
    return incoming;
}
inline bool IsWarriorShieldWallSnapshotEligible(PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    std::uint32_t spellId)
{
    PartyRole const role = static_cast<PartyRole>(bot.roleId);
    if (!snapshot.groupId || !bot.guid || !bot.isPlayerBot || bot.classId != 1u ||
        (role != PartyRole::Tank && role != PartyRole::MainTank) || !bot.online || !bot.alive ||
        !bot.inCombat || bot.currentSpellId || !bot.maxHealth ||
        static_cast<std::uint64_t>(bot.health) * 5u >= static_cast<std::uint64_t>(bot.maxHealth) * 2u ||
        bot.mapId != snapshot.mapId || bot.instanceId != snapshot.instanceId ||
        !HasUniqueWarriorShieldWallIncomingHostile(snapshot, bot)) return false;
    TankShieldWallSpellSnapshot const* spell = FindUniqueWarriorShieldWallSpell(bot);
    return spell && spell->spellId == spellId;
}
inline ThreatImpactEstimate EstimateWarriorShieldWallThreatImpact(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot, std::uint32_t spellId)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "warrior_shield_wall_snapshot_ineligible";
    if (!IsWarriorShieldWallSnapshotEligible(snapshot, bot, spellId)) return estimate;
    estimate.completeness = ThreatImpactCompleteness::NoThreat;
    estimate.reason = "warrior_shield_wall_self_damage_reduction_no_threat";
    return estimate;
}
}
#endif
