#ifndef MANGOS_PARTYBOT_TANK_LAST_STAND_POLICY_H
#define MANGOS_PARTYBOT_TANK_LAST_STAND_POLICY_H

#include "DecisionContext.h"
#include "WarriorDefensiveSpellIds.h"

namespace PartyBotEngine
{
inline TankLastStandSpellSnapshot const* FindUniqueWarriorLastStandSpell(
    PartyMemberSnapshot const& bot)
{
    TankLastStandSpellSnapshot const* found = nullptr;
    for (TankLastStandSpellSnapshot const& spell : bot.tankLastStandSpells)
    {
        if (spell.spellId != WarriorLastStandSpellId)
            continue;
        if (found)
            return nullptr;
        found = &spell;
    }
    if (!found || !found->supportedSelfHealthAura || !found->ready ||
        found->hasGlobalCooldown ||
        (found->powerCost && found->powerType != bot.powerType) ||
        found->powerCost > bot.power)
        return nullptr;
    return found;
}

inline bool IsWarriorLastStandSnapshotEligible(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    std::uint32_t spellId)
{
    PartyRole const role = static_cast<PartyRole>(bot.roleId);
    if (!snapshot.groupId || !bot.guid || !bot.isPlayerBot ||
        bot.classId != 1u || (role != PartyRole::Tank && role != PartyRole::MainTank) ||
        !bot.online || !bot.alive || !bot.inCombat || bot.currentSpellId ||
        !bot.maxHealth || static_cast<std::uint64_t>(bot.health) * 5u >= bot.maxHealth ||
        bot.mapId != snapshot.mapId || bot.instanceId != snapshot.instanceId)
        return false;

    TankLastStandSpellSnapshot const* spell =
        FindUniqueWarriorLastStandSpell(bot);
    return spell && spell->spellId == spellId;
}

// The pinned 5875 Dummy wrapper can only trigger its audited caster-self
// increase-health child Aura. Neither spell produces a hostile ThreatManager
// row, so NoThreat is explicit rather than Unknown or a zero-point reservation.
inline ThreatImpactEstimate EstimateWarriorLastStandThreatImpact(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    std::uint32_t spellId)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "warrior_last_stand_snapshot_ineligible";
    if (!IsWarriorLastStandSnapshotEligible(snapshot, bot, spellId))
        return estimate;

    estimate.completeness = ThreatImpactCompleteness::NoThreat;
    estimate.reason = "warrior_last_stand_self_health_aura_no_threat";
    return estimate;
}
} // namespace PartyBotEngine

#endif
