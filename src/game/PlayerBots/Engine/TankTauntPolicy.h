#ifndef MANGOS_PARTYBOT_TANK_TAUNT_POLICY_H
#define MANGOS_PARTYBOT_TANK_TAUNT_POLICY_H

#include "DecisionContext.h"

#include <algorithm>
#include <cmath>

namespace PartyBotEngine
{
constexpr std::uint32_t WarriorTauntSpellId = 355u;

inline bool IsTankRole(PartyMemberSnapshot const& member)
{
    PartyRole const role = static_cast<PartyRole>(member.roleId);
    return member.isMainTank || role == PartyRole::Tank ||
        role == PartyRole::MainTank;
}

inline bool IsCurrentTauntPartyMember(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& member)
{
    return member.guid && member.online && member.alive &&
        member.mapId == snapshot.mapId &&
        member.instanceId == snapshot.instanceId;
}

inline PartyMemberSnapshot const* FindUniqueTauntPartyMember(
    PartySnapshot const& snapshot, Guid guid)
{
    if (!guid)
        return nullptr;
    PartyMemberSnapshot const* found = nullptr;
    for (PartyMemberSnapshot const& member : snapshot.members)
    {
        if (member.guid != guid)
            continue;
        if (found)
            return nullptr;
        found = &member;
    }
    return found;
}

inline HostileSnapshot const* FindUniqueTauntHostile(
    PartySnapshot const& snapshot, Guid guid)
{
    if (!guid)
        return nullptr;
    HostileSnapshot const* found = nullptr;
    for (HostileSnapshot const& hostile : snapshot.hostiles)
    {
        if (hostile.guid != guid)
            continue;
        if (found)
            return nullptr;
        found = &hostile;
    }
    return found;
}

inline TankTauntSpellSnapshot const* FindUniqueWarriorTauntSpell(
    PartyMemberSnapshot const& bot)
{
    TankTauntSpellSnapshot const* found = nullptr;
    for (TankTauntSpellSnapshot const& spell : bot.tankTauntSpells)
    {
        if (spell.spellId != WarriorTauntSpellId)
            continue;
        if (found)
            return nullptr;
        found = &spell;
    }
    if (!found || !found->supportedSingleTargetTaunt ||
        !found->ready || found->hasGlobalCooldown ||
        found->powerType != bot.powerType || found->powerCost > bot.power)
        return nullptr;
    return found;
}

inline PartyMemberSnapshot const* ResolveWarriorTauntVictim(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    HostileSnapshot const& hostile)
{
    if (!hostile.guid || !hostile.alive || hostile.crowdControlProtected ||
        !hostile.victimGuid || hostile.victimGuid == bot.guid)
        return nullptr;
    PartyMemberSnapshot const* victim =
        FindUniqueTauntPartyMember(snapshot, hostile.victimGuid);
    if (!victim || !IsCurrentTauntPartyMember(snapshot, *victim) ||
        IsTankRole(*victim))
        return nullptr;
    return victim;
}

inline bool IsWarriorTauntSnapshotEligible(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    Guid hostileGuid, std::uint32_t spellId)
{
    PartyRole const role = static_cast<PartyRole>(bot.roleId);
    if (!snapshot.groupId || !snapshot.hostilesComplete ||
        !bot.isPlayerBot || bot.classId != 1u ||
        (role != PartyRole::Tank && role != PartyRole::MainTank) ||
        !bot.guid || !bot.online || !bot.alive || bot.currentSpellId ||
        bot.mapId != snapshot.mapId || bot.instanceId != snapshot.instanceId ||
        spellId != WarriorTauntSpellId ||
        !FindUniqueWarriorTauntSpell(bot))
        return false;

    HostileSnapshot const* hostile = FindUniqueTauntHostile(snapshot, hostileGuid);
    return hostile && ResolveWarriorTauntVictim(snapshot, bot, *hostile);
}

inline ThreatEntrySnapshot const* FindUniqueTauntThreatEntry(
    HostileSnapshot const& hostile, Guid memberGuid, bool& duplicate)
{
    ThreatEntrySnapshot const* found = nullptr;
    duplicate = false;
    for (ThreatEntrySnapshot const& entry : hostile.threat)
    {
        if (entry.unitGuid != memberGuid)
            continue;
        if (found)
        {
            duplicate = true;
            return nullptr;
        }
        found = &entry;
    }
    return found;
}

// Core Spell::EffectTaunt adds exactly (current victim threat - tank threat)
// to the taunter before forcing the current victim switch. Model only this
// ATTACK_ME permanent delta; MOD_TAUNT temporary threat remains a Core effect,
// not a second synthetic budget row. Missing/malformed victim data fails closed.
inline ThreatImpactEstimate EstimateWarriorTauntThreatImpact(
    PartySnapshot const& snapshot, PartyMemberSnapshot const& bot,
    Guid hostileGuid, std::uint32_t spellId)
{
    ThreatImpactEstimate estimate;
    estimate.snapshotEpoch = snapshot.epoch;
    estimate.reason = "warrior_taunt_threat_snapshot_unknown";
    if (!IsWarriorTauntSnapshotEligible(snapshot, bot, hostileGuid, spellId))
        return estimate;

    HostileSnapshot const* hostile =
        FindUniqueTauntHostile(snapshot, hostileGuid);
    PartyMemberSnapshot const* victim =
        hostile ? ResolveWarriorTauntVictim(snapshot, bot, *hostile) : nullptr;
    if (!hostile || !victim)
        return estimate;

    bool duplicateVictim = false;
    ThreatEntrySnapshot const* victimThreat = FindUniqueTauntThreatEntry(
        *hostile, victim->guid, duplicateVictim);
    if (duplicateVictim || !victimThreat || !victimThreat->online ||
        !victimThreat->accessible || !std::isfinite(victimThreat->threat) ||
        victimThreat->threat < 0.0f)
        return estimate;

    bool duplicateTank = false;
    ThreatEntrySnapshot const* tankThreat = FindUniqueTauntThreatEntry(
        *hostile, bot.guid, duplicateTank);
    if (duplicateTank || (tankThreat &&
        (!tankThreat->online || !tankThreat->accessible ||
         !std::isfinite(tankThreat->threat) || tankThreat->threat < 0.0f)))
        return estimate;

    if (!tankThreat || duplicateTank || !tankThreat->online ||
        !tankThreat->accessible || !std::isfinite(tankThreat->threat) ||
        tankThreat->threat < 0.0f)
        return estimate;

    float const currentTankThreat = tankThreat->threat;
    float const delta = std::max(0.0f, victimThreat->threat - currentTankThreat);
    if (!std::isfinite(delta))
        return estimate;

    estimate.completeness = ThreatImpactCompleteness::Complete;
    estimate.reservationDurationMs = 2500u;
    estimate.reason = "warrior_taunt_attack_me_delta_exact";
    if (delta > 0.0f)
    {
        ThreatImpactEntry impact;
        impact.threatOwnerGuid = bot.guid;
        impact.hostileGuid = hostileGuid;
        impact.threatPoints = delta;
        impact.source = ThreatImpactSource::FlatSpellThreat;
        impact.bound = ThreatImpactBound::Exact;
        estimate.impacts.push_back(impact);
    }
    return estimate;
}
} // namespace PartyBotEngine

#endif
