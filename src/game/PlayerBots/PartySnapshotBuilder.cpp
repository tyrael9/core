#include "PartySnapshotBuilder.h"
#include "Engine/PartyBotEngine.h"
#include "Engine/PartySnapshotGroupObservation.h"
#include "PlayerBots/PartyBotFollowMovementCapture.h"
#include "PlayerBots/PartyBotSpellActionCorrelationStore.h"
#include "Engine/HealingForecast.h"
#include "CoreHealObservation.h"
#include "CombatBotBaseAI.h"
#include "Creature.h"
#include "Group.h"
#include "Map.h"
#include "MovementGenerator.h"
#include "PointMovementGenerator.h"
#include "MotionMaster.h"
#include "TargetedMovementGenerator.h"
#include "Pet.h"
#include "Player.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "CoreThreatImpactEstimator.h"
#include "CoreCrowdControlPolicy.h"
#include "CoreWarriorDefensiveSpellProfile.h"
#include "SpellDefines.h"
#include "ThreatManager.h"
#include "Unit.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

namespace PartyBotHost {

using namespace PartyBotEngine;

namespace {
PartyRole ToPartyRole(CombatBotRoles role)
{
    switch (role)
    {
        case ROLE_TANK: return PartyRole::Tank;
        case ROLE_HEALER: return PartyRole::Healer;
        case ROLE_RANGE_DPS: return PartyRole::RangedDamage;
        case ROLE_MELEE_DPS: return PartyRole::MeleeDamage;
        default: return PartyRole::Unknown;
    }
}

bool IsSupportedHealerClass(std::uint8_t classId)
{
    switch (classId)
    {
        case CLASS_PALADIN:
        case CLASS_SHAMAN:
        case CLASS_PRIEST:
        case CLASS_DRUID:
            return true;
        default:
            return false;
    }
}

bool IsSupportedWarriorTauntProfile(SpellEntry const* spell)
{
    if (!spell || spell->Id != 355u || spell->ScriptId ||
        spell->IsAreaOfEffectSpell() || spell->IsReflectableSpell())
        return false;

    bool hasAttackMe = false;
    bool hasTauntAura = false;
    for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
    {
        switch (spell->Effect[effect])
        {
            case SPELL_EFFECT_NONE:
                break;
            case SPELL_EFFECT_ATTACK_ME:
                hasAttackMe = true;
                break;
            case SPELL_EFFECT_APPLY_AURA:
                if (spell->EffectApplyAuraName[effect] == SPELL_AURA_MOD_TAUNT)
                    hasTauntAura = true;
                else
                    return false;
                break;
            default:
                // The first accepted slice is deliberately a pure Taunt,
                // not a mixed damage / utility spell with incidental threat.
                return false;
        }
    }
    return hasAttackMe && hasTauntAura;
}

// These Vanilla Power Word: Shield ranks share the registered
// spell_priest_power_word_shield SpellScript. Its only OnHit side effect is
// applying Weakened Soul after a successful shield hit; it does not alter the
// already-created absorb Aura or its remaining amount. AuraScript is still
// rejected independently below. Keep this allowlist limited to the exact
// ranks registered by spell_priest.cpp.
bool IsKnownPowerWordShieldSpellScript(std::uint32_t spellId)
{
    switch (spellId)
    {
        case 17:
        case 592:
        case 600:
        case 3747:
        case 6065:
        case 6066:
        case 10898:
        case 10899:
        case 10900:
        case 10901:
        case 27607:
            return true;
        default:
            return false;
    }
}

void AddSaturatedHealingAmount(
    std::uint32_t& total, std::uint64_t amount)
{
    std::uint64_t const maximum =
        std::numeric_limits<std::uint32_t>::max();
    std::uint64_t const combined =
        static_cast<std::uint64_t>(total) + amount;
    total = static_cast<std::uint32_t>(
        combined > maximum ? maximum : combined);
}

void CaptureHealingForecast(Player* member, Map* map,
                            PartyMemberSnapshot& memberData)
{
    if (!member || !map || member->GetMap() != map ||
        !member->IsInWorld())
        return;

    // F54c: the current Aura amount already includes the 1.11+ caster-side
    // healing bonus. Apply Core's current target-side bonus and count only
    // finite remaining ticks. Scripted or otherwise unresolvable HoTs are
    // intentionally omitted rather than assigned a guessed value.
    auto const& periodicHeals =
        member->GetAurasByType(SPELL_AURA_PERIODIC_HEAL);
    for (Aura* aura : periodicHeals)
    {
        if (!aura || aura->GetAuraScript())
            continue;
        SpellEntry const* spellInfo = aura->GetSpellProto();
        Unit* caster = aura->GetCaster();
        Modifier const* modifier = aura->GetModifier();
        if (!spellInfo || spellInfo->ScriptId || !caster || !modifier ||
            aura->GetAuraDuration() <= 0 || modifier->periodictime <= 0)
            continue;

        std::uint32_t const maxTicks = aura->GetAuraMaxTicks();
        std::uint32_t const completedTicks = aura->GetAuraTicks();
        if (!maxTicks || completedTicks >= maxTicks ||
            !std::isfinite(modifier->m_amount) || modifier->m_amount <= 0.0f)
            continue;

        float const targetAdjusted = member->SpellHealingBonusTaken(
            caster, spellInfo, aura->GetEffIndex(), modifier->m_amount,
            DOT, aura->GetStackAmount());
        if (!std::isfinite(targetAdjusted) || targetAdjusted <= 0.0f)
            continue;

        std::uint32_t perTickMinimum = 0;
        std::uint32_t perTickMaximum = 0;
        if (!GetCoreRandomDitherBounds(
                targetAdjusted, perTickMinimum, perTickMaximum))
            continue;
        std::uint64_t const remainingTicks = maxTicks - completedTicks;
        // Triage only credits guaranteed healing; timeline consumers also see the possible ceil.
        AddSaturatedHealingAmount(
            memberData.periodicHealRemainingAmount,
            static_cast<std::uint64_t>(perTickMinimum) * remainingTicks);
        if (memberData.periodicHealForecasts.size() <
            MAX_PERIODIC_HEAL_FORECASTS_PER_MEMBER)
        {
            PeriodicHealForecastSnapshot forecast;
            forecast.casterGuid = caster->GetObjectGuid().GetRawValue();
            forecast.spellId = spellInfo->Id;
            int32 const firstTickTimer = aura->GetAuraPeriodicTimer();
            forecast.firstTickMs = firstTickTimer > 0
                ? static_cast<std::uint32_t>(firstTickTimer) : 0u;
            forecast.periodMs = static_cast<std::uint32_t>(
                modifier->periodictime);
            forecast.remainingTicks = remainingTicks;
            forecast.healingPerTick = perTickMinimum;
            forecast.healingPerTickUpperBound = perTickMaximum;
            memberData.periodicHealForecasts.push_back(forecast);
        }
        else
            memberData.periodicHealForecastsTruncated = true;
    }

    // F54c keeps all-school, non-scripted/audited shields as conservative
    // effective health for existing triage. F54l also snapshots bounded
    // school-specific School Absorb pools for known-school damage events.
    // Core consumes them only when (auraMask & damageMask) != 0, after
    // resistance. Mana Shield is separate and deliberately not modelled.
    auto const& absorbs =
        member->GetAurasByType(SPELL_AURA_SCHOOL_ABSORB);
    for (Aura* aura : absorbs)
    {
        if (!aura || aura->GetAuraScript() || !aura->GetHolder() ||
            aura->GetHolder()->GetAuraCharges() != 0)
            continue;
        SpellEntry const* spellInfo = aura->GetSpellProto();
        Modifier const* modifier = aura->GetModifier();
        int32 const duration = aura->GetAuraDuration();
        if (!spellInfo || !modifier ||
            (spellInfo->ScriptId &&
             !IsKnownPowerWordShieldSpellScript(spellInfo->Id)) ||
            duration == 0 ||
            !std::isfinite(modifier->m_amount) || modifier->m_amount <= 0.0f)
            continue;

        double const amount = static_cast<double>(modifier->m_amount);
        double const flooredAbsorb = std::floor(amount);
        // Core's absorb handler stores this pool in int32 and asserts integral
        // amounts. Do not copy malformed or out-of-range Aura values.
        if (flooredAbsorb != amount ||
            flooredAbsorb > static_cast<double>(
                std::numeric_limits<std::int32_t>::max()))
            continue;

        std::uint32_t const schoolMask =
            static_cast<std::uint32_t>(modifier->m_miscvalue);
        if (!schoolMask || schoolMask > 0x7fu)
            continue;

        std::uint32_t const remainingAbsorb =
            static_cast<std::uint32_t>(flooredAbsorb);
        if (schoolMask == 0x7fu)
            AddSaturatedHealingAmount(
                memberData.allSchoolAbsorbRemainingAmount, remainingAbsorb);

        if (memberData.schoolAbsorbForecasts.size() <
            MAX_SCHOOL_ABSORB_FORECASTS_PER_MEMBER)
        {
            SchoolAbsorbForecastSnapshot forecast;
            forecast.spellId = spellInfo->Id;
            forecast.schoolMask = schoolMask;
            forecast.remainingAmount = remainingAbsorb;
            forecast.remainingDurationMs = duration < 0
                ? std::numeric_limits<std::uint32_t>::max()
                : static_cast<std::uint32_t>(duration);
            memberData.schoolAbsorbForecasts.push_back(forecast);
        }
        else
            memberData.schoolAbsorbForecastsTruncated = true;
    }

    // Preserve the Core AuraList traversal order. CalculateDamageAbsorbAndResist
    // consumes shields in this order; sorting detached rows would change which
    // pool remains for later hits when eligible shields have different timers.

    std::sort(memberData.periodicHealForecasts.begin(),
        memberData.periodicHealForecasts.end(),
        [](PeriodicHealForecastSnapshot const& left,
           PeriodicHealForecastSnapshot const& right)
        {
            if (left.firstTickMs != right.firstTickMs)
                return left.firstTickMs < right.firstTickMs;
            if (left.casterGuid != right.casterGuid)
                return left.casterGuid < right.casterGuid;
            if (left.spellId != right.spellId)
                return left.spellId < right.spellId;
            if (left.remainingTicks != right.remainingTicks)
                return left.remainingTicks < right.remainingTicks;
            return left.healingPerTick < right.healingPerTick;
        });
}


}

void CaptureCoreIncomingHealCredits(
    Player* member, Map* map,
    std::uint32_t& periodicHealRemainingAmount,
    std::uint32_t& allSchoolAbsorbRemainingAmount)
{
    PartyMemberSnapshot forecast;
    CaptureHealingForecast(member, map, forecast);
    periodicHealRemainingAmount = forecast.periodicHealRemainingAmount;
    allSchoolAbsorbRemainingAmount = forecast.allSchoolAbsorbRemainingAmount;
}

void CaptureCoreDirectHealSpellProfiles(
    Player* member,
    std::vector<GroupRaid::MapMemberDirectHealSpellProfile>& profiles)
{
    profiles.clear();
    if (!member || !member->IsInWorld() || !member->GetMap() ||
        !IsSupportedHealerClass(member->GetClass()))
        return;

    CombatBotBaseAI* const combatAI =
        dynamic_cast<CombatBotBaseAI*>(member->AI());
    if (!combatAI || combatAI->GetRole() != ROLE_HEALER)
        return;

    for (SpellEntry const* spell : combatAI->m_spellListDirectHeal)
    {
        if (!spell || !spell->Id)
            continue;

        std::uint64_t baseHealing = 0;
        for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
        {
            if (spell->Effect[effect] == SPELL_EFFECT_HEAL &&
                spell->EffectBasePoints[effect] > 0)
                baseHealing += static_cast<std::uint32_t>(
                    spell->EffectBasePoints[effect]);
        }
        if (!baseHealing ||
            baseHealing > std::numeric_limits<std::uint32_t>::max())
            continue;

        GroupRaid::MapMemberDirectHealSpellProfile profile;
        profile.spellId = spell->Id;
        profile.baseHealing = static_cast<std::uint32_t>(baseHealing);
        profile.manaCost =
            Spell::CalculatePowerCost(spell, member, nullptr, nullptr, false);
        std::int32_t const castTimeMs = spell->GetCastTime(member);
        profile.castTimeMs = castTimeMs > 0
            ? static_cast<std::uint32_t>(castTimeMs) : 0u;
        profile.supportedSingleTargetDirect =
            IsSupportedSingleTargetDirectHealSpellShape(spell);
        profiles.push_back(profile);
        if (profiles.size() >= GroupRaid::MaxMemberDirectHealSpellProfiles)
            break;
    }

    std::sort(profiles.begin(), profiles.end(),
        [](GroupRaid::MapMemberDirectHealSpellProfile const& left,
           GroupRaid::MapMemberDirectHealSpellProfile const& right)
        { return left.spellId < right.spellId; });
}

void CaptureCoreEncounterCapabilities(Player* member, GroupRaid::MapMemberEncounterCapabilities& capabilities)
{
    capabilities = GroupRaid::MapMemberEncounterCapabilities();
    if (!member || !member->IsInWorld() || !member->GetMap()) return;
    CombatBotBaseAI* const ai = dynamic_cast<CombatBotBaseAI*>(member->AI());
    if (!ai || !ai->m_initialized) return;
    switch (ai->GetRole())
    {
        case ROLE_TANK: capabilities.roleMask = GroupRaid::GroupRaidRoleTank; break;
        case ROLE_MELEE_DPS: capabilities.roleMask = GroupRaid::GroupRaidRoleMeleeDps; break;
        case ROLE_RANGE_DPS: capabilities.roleMask = GroupRaid::GroupRaidRoleRangedDps; break;
        case ROLE_HEALER: capabilities.roleMask = GroupRaid::GroupRaidRoleHealer; break;
        default: break;
    }
    if (capabilities.roleMask) capabilities.roleCompleteness = GroupRaid::ObservationCompleteness::Complete;
    // Only selected CombatBotBaseAI spell pointers are copied, not the learned Player spellbook.
    std::vector<std::uint32_t> ids;
    ids.reserve(GroupRaid::MaxMapMemberEncounterSpellIds);
    bool complete = true;
    auto add = [&](SpellEntry const* spell)
    {
        if (!spell || !spell->Id) return;
        std::uint32_t const id = spell->Id;
        if (std::find(ids.begin(), ids.end(), id) != ids.end()) return;
        if (ids.size() >= GroupRaid::MaxMapMemberEncounterSpellIds) { complete = false; return; }
        ids.push_back(id);
    };
    for (SpellEntry const* spell : ai->m_spells.raw.spells) add(spell);
    for (SpellEntry const* spell : ai->m_spellListTaunt) add(spell);
    for (SpellEntry const* spell : ai->m_spellListDirectHeal) add(spell);
    for (SpellEntry const* spell : ai->m_spellListPeriodicHeal) add(spell);
    add(ai->m_resurrectionSpell);
    std::sort(ids.begin(), ids.end());
    capabilities.knownSpellIds.swap(ids);
    capabilities.spellCompleteness = complete ? GroupRaid::ObservationCompleteness::Complete
                                               : GroupRaid::ObservationCompleteness::Partial;
}
PartySnapshot const* PartySnapshotBuilder::GetOrBuild(
    Player* bot, PartyCoordinator& coordinator,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    if (!bot || !bot->IsInWorld())
        return nullptr;
    Group* const group = bot->GetGroup();
    Map* const map = bot->GetMap();
    if (!group || !map || group->isBGGroup() || !group->GetId())
        return nullptr;
    return GetOrBuild(bot, coordinator, group->GetId(), map->GetId(),
                      map->GetInstanceId(), nowMs, maxAgeMs);
}

PartySnapshot const* PartySnapshotBuilder::GetOrBuild(
    Player* bot, PartyCoordinator& coordinator,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    return GetOrBuildInternal(bot, &coordinator, 0u, groupId, mapId,
                              instanceId, nowMs, maxAgeMs);
}

PartySnapshot const* PartySnapshotBuilder::GetOrBuild(
    Player* bot, std::uint64_t coordinatorIncarnationId,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    return GetOrBuildInternal(bot, nullptr, coordinatorIncarnationId,
                              groupId, mapId, instanceId, nowMs, maxAgeMs);
}

PartySnapshot const* PartySnapshotBuilder::GetOrBuildInternal(
    Player* bot, PartyCoordinator* legacyCoordinator,
    std::uint64_t coordinatorIncarnationId,
    std::uint32_t groupId, std::uint32_t mapId, std::uint32_t instanceId,
    std::uint32_t nowMs, std::uint32_t maxAgeMs)
{
    // Production supplies an immutable incarnation token. Only isolated
    // simulator fixtures may pass a private, unregistered Coordinator.
    if ((!legacyCoordinator && !coordinatorIncarnationId) ||
        (legacyCoordinator && coordinatorIncarnationId))
        return nullptr;

    auto reconcileMembers = [&](std::vector<Guid> const& memberGuids) -> bool
    {
        return legacyCoordinator
            ? PartyBotEngine::ReconcilePartyCoordinatorHealReservationsForMembers(
                  *legacyCoordinator, groupId, mapId, instanceId, memberGuids)
            : PartyBotEngine::ReconcilePartyCoordinatorHealReservationsForMembers(
                  coordinatorIncarnationId, groupId, mapId, instanceId, memberGuids);
    };
    auto getFreshSnapshot = [&]() -> PartySnapshot const*
    {
        return legacyCoordinator
            ? PartyBotEngine::GetPartyCoordinatorSnapshotIfFresh(
                  *legacyCoordinator, groupId, mapId, instanceId, nowMs, maxAgeMs)
            : PartyBotEngine::GetPartyCoordinatorSnapshotIfFresh(
                  coordinatorIncarnationId, groupId, mapId, instanceId, nowMs, maxAgeMs);
    };
    auto invalidateSnapshot = [&]() -> bool
    {
        return legacyCoordinator
            ? PartyBotEngine::InvalidatePartyCoordinatorSnapshot(
                  *legacyCoordinator, groupId, mapId, instanceId)
            : PartyBotEngine::InvalidatePartyCoordinatorSnapshot(
                  coordinatorIncarnationId, groupId, mapId, instanceId);
    };
    auto nextSnapshotEpoch = [&]() -> std::uint32_t
    {
        return legacyCoordinator
            ? PartyBotEngine::NextPartyCoordinatorSnapshotEpoch(
                  *legacyCoordinator, groupId, mapId, instanceId)
            : PartyBotEngine::NextPartyCoordinatorSnapshotEpoch(
                  coordinatorIncarnationId, groupId, mapId, instanceId);
    };
    auto publishSnapshot = [&](PartySnapshot snapshot) -> bool
    {
        return legacyCoordinator
            ? PartyBotEngine::PublishPartyCoordinatorSnapshot(
                  *legacyCoordinator, groupId, mapId, instanceId,
                  std::move(snapshot), nowMs)
            : PartyBotEngine::PublishPartyCoordinatorSnapshot(
                  coordinatorIncarnationId, groupId, mapId, instanceId,
                  std::move(snapshot), nowMs);
    };

    // Reservation state must follow live Group membership even while the
    // value-only snapshot itself is still within its short cache window.
    // The Host samples current Core GUIDs on the owning Map; Engine resolves
    // the exact shard incarnation and owns reservation/cache state.
    if (!groupId || !bot || !bot->IsInWorld() ||
        !bot->GetMap() || bot->GetMapId() != mapId ||
        bot->GetInstanceId() != instanceId || !bot->GetGroup() ||
        bot->GetGroup()->isBGGroup() || bot->GetGroup()->GetId() != groupId)
        return nullptr;
    if (bot && bot->IsInWorld())
    {
        Group* const group = bot->GetGroup();
        Map* const map = bot->GetMap();
        if (group && map && !group->isBGGroup() && group->GetId())
        {
            std::vector<Guid> currentMemberGuids;
            currentMemberGuids.reserve(group->GetMembersCount());
            for (Group::MemberSlotList::const_iterator itr =
                     group->GetMemberSlots().begin();
                 itr != group->GetMemberSlots().end(); ++itr)
            {
                Unit* const unit = map->GetUnit(itr->guid);
                if (!unit || unit->GetTypeId() != TYPEID_PLAYER)
                    continue;
                Player* const member = static_cast<Player*>(unit);
                if (!member->IsInWorld() || member->GetMap() != map ||
                    member->GetMapId() != map->GetId() ||
                    member->GetInstanceId() != map->GetInstanceId())
                    continue;
                currentMemberGuids.push_back(
                    member->GetObjectGuid().GetRawValue());
            }
            reconcileMembers(currentMemberGuids);
        }
    }

    GroupRaid::GroupIdentity currentGroupIdentity;
    if (bot && bot->IsInWorld())
    {
        Group* const currentGroup = bot->GetGroup();
        if (currentGroup && !currentGroup->isBGGroup() && currentGroup->GetId())
        {
            currentGroupIdentity.coreGroupId = currentGroup->GetId();
            currentGroupIdentity.generation =
                currentGroup->GetLifetimeGeneration();
        }
    }
    PartyBotEngine::PartySnapshotGroupObservationView const
        currentGroupObservation =
            PartyBotEngine::CapturePartySnapshotGroupObservation(
                currentGroupIdentity, nowMs);

    if (PartySnapshot const* cached = getFreshSnapshot())
    {
        bool const rosterChanged =
            !PartyBotEngine::MatchesPartySnapshotGroupObservation(
                *cached, currentGroupObservation);
        if (!rosterChanged)
            return cached;
        invalidateSnapshot();
    }
    PartySnapshot snapshot;
    std::uint32_t const epoch = nextSnapshotEpoch();
    if (!epoch || !Build(bot, snapshot, epoch, nowMs) ||
        !publishSnapshot(std::move(snapshot)))
        return nullptr;
    return getFreshSnapshot();
}

bool PartySnapshotBuilder::Build(Player* bot, PartySnapshot& snapshot,
                                  std::uint32_t epoch, std::uint32_t nowMs)
{
    if (!bot || !bot->IsInWorld())
        return false;
    Group* group = bot->GetGroup();
    Map* map = bot->GetMap();
    if (!group || !map || group->isBGGroup() || !group->GetId())
        return false;

    snapshot.groupId = group->GetId();
    snapshot.groupIdentity.coreGroupId = group->GetId();
    snapshot.groupIdentity.generation = group->GetLifetimeGeneration();
    if (!snapshot.groupIdentity.IsValid())
        return false;
    PartyBotEngine::PartySnapshotGroupObservationView groupObservation =
        PartyBotEngine::CapturePartySnapshotGroupObservation(
            snapshot.groupIdentity, nowMs);
    snapshot.hasCompleteGroupRoster =
        groupObservation.hasCompleteGroupRoster;
    snapshot.groupRoster = std::move(groupObservation.groupRoster);
    snapshot.hasGroupRaidObservation =
        groupObservation.hasGroupRaidObservation;
    snapshot.groupRaidObservation =
        std::move(groupObservation.groupRaidObservation);
    snapshot.groupLeaderGuid = group->GetLeaderGuid().GetRawValue();
    snapshot.mapId = bot->GetMapId();
    snapshot.instanceId = bot->GetInstanceId();
    snapshot.epoch = epoch;
    snapshot.capturedAtMs = nowMs;

    ObjectGuid const mainTankGuid = group->GetMainTankGuid();
    std::map<Guid, HostileSnapshot> hostiles;
    bool hostileSourceClosureComplete = true;

    // All data is copied into GUID/scalar values. Live pointers remain local to
    // this map update and never enter the cached PartySnapshot.
    auto addHostile = [&](Unit* hostileUnit) -> HostileSnapshot*
    {
        if (!hostileUnit)
            return nullptr;
        if (!hostileUnit->IsInWorld() || hostileUnit->GetMap() != map ||
            group->IsMember(hostileUnit->GetObjectGuid()))
        {
            hostileSourceClosureComplete = false;
            return nullptr;
        }

        Guid const hostileGuid = hostileUnit->GetObjectGuid().GetRawValue();
        auto inserted = hostiles.emplace(hostileGuid, HostileSnapshot());
        if (!inserted.second)
            return &inserted.first->second;

        HostileSnapshot& hostile = inserted.first->second;
        hostile.guid = hostileGuid;
        hostile.victimGuid = hostileUnit->GetVictim()
            ? hostileUnit->GetVictim()->GetObjectGuid().GetRawValue() : 0;
        if (Creature* creature = hostileUnit->ToCreature())
        {
            CreatureInfo const* info = creature->GetCreatureInfo();
            if (info)
            {
                hostile.entry = info->entry;
                hostile.rank = info->rank;
                hostile.worldBoss = creature->IsWorldBoss();
            }
        }
        hostile.health = hostileUnit->GetHealth();
        hostile.maxHealth = hostileUnit->GetMaxHealth();
        hostile.x = hostileUnit->GetPositionX();
        hostile.y = hostileUnit->GetPositionY();
        hostile.z = hostileUnit->GetPositionZ();
        hostile.positionValid = true;
        hostile.alive = hostileUnit->IsAlive();
        hostile.crowdControlProtected = PartyBotHost::IsLiveCrowdControlProtected(hostileUnit);

        ThreatList const& threatList = hostileUnit->GetThreatManager().getThreatList();
        for (HostileReference* reference : threatList)
        {
            if (!reference)
            {
                hostileSourceClosureComplete = false;
                continue;
            }
            ThreatEntrySnapshot threat;
            threat.unitGuid = reference->getUnitGuid().GetRawValue();
            threat.threat = reference->getThreat();
            threat.online = reference->isOnline();
            threat.accessible = reference->isAccessable();
            Unit* threatTarget = reference->getTarget();
            threat.meleeReachable = threatTarget &&
                hostileUnit->CanReachWithMeleeAutoAttack(threatTarget);
            hostile.threat.push_back(threat);
        }
        return &hostile;
    };

    auto addHostileReference = [&](HostileReference* reference)
    {
        if (!reference)
            return;
        if (!reference->getSource() || !reference->getTarget())
        {
            hostileSourceClosureComplete = false;
            return;
        }

        ThreatManager* source = reference->getSource();
        Unit* hostileUnit = source->getOwner();
        HostileSnapshot* hostile = addHostile(hostileUnit);
        if (!hostile)
        {
            hostileSourceClosureComplete = false;
            return;
        }

        Guid const targetGuid = reference->getUnitGuid().GetRawValue();
        if (!targetGuid ||
            reference->getTarget()->GetObjectGuid().GetRawValue() != targetGuid)
        {
            hostileSourceClosureComplete = false;
            return;
        }

        // The online threat list was copied by addHostile. This path also
        // preserves references held by the party member when Core has moved
        // them to the hostile's offline threat container.
        for (ThreatEntrySnapshot const& existing : hostile->threat)
            if (existing.unitGuid == targetGuid)
                return;

        ThreatEntrySnapshot threat;
        threat.unitGuid = targetGuid;
        threat.threat = reference->getThreat();
        threat.online = reference->isOnline();
        threat.accessible = reference->isAccessable();
        Unit* threatTarget = reference->getTarget();
        threat.meleeReachable = threatTarget &&
            hostileUnit->CanReachWithMeleeAutoAttack(threatTarget);
        hostile->threat.push_back(threat);
    };

    // Group reads are safe in PACKET_PROCESS_MAP. Resolve only GUIDs on this
    // Map; never dereference a GroupReference Player* from another map.
    for (Group::MemberSlotList::const_iterator itr = group->GetMemberSlots().begin();
         itr != group->GetMemberSlots().end(); ++itr)
    {
        Unit* unit = map->GetUnit(itr->guid);
        if (!unit || unit->GetTypeId() != TYPEID_PLAYER)
            continue;
        Player* member = static_cast<Player*>(unit);
        if (member->GetMapId() != snapshot.mapId || member->GetInstanceId() != snapshot.instanceId)
            continue;

        PartyMemberSnapshot memberData;
        memberData.guid = member->GetObjectGuid().GetRawValue();
        memberData.classId = member->GetClass();
        memberData.roleId = static_cast<std::uint8_t>(PartyRole::Unknown);
        CombatBotBaseAI* combatAI = dynamic_cast<CombatBotBaseAI*>(member->AI());
        memberData.isPlayerBot = combatAI != nullptr;
        if (combatAI)
        {
            memberData.roleId = static_cast<std::uint8_t>(ToPartyRole(combatAI->GetRole()));
            memberData.resurrectionSpellId = combatAI->m_resurrectionSpell
                ? combatAI->m_resurrectionSpell->Id : 0;
            memberData.inDuel = combatAI->IsInDuel();

            // H1: collect value-only direct-heal spell profiles for each
            // supported healer class. The spell-shape bit is deliberately
            // narrower than action safety: it describes only a single-target
            // direct-heal effect, not proc closure, whole-action threat or
            // Core pre-impact admission.
            if (member->GetClass() == CLASS_WARRIOR &&
                combatAI->GetRole() == ROLE_TANK)
            {
                std::set<std::uint32_t> seenTauntSpellIds;
                for (SpellEntry const* spell : combatAI->m_spellListTaunt)
                {
                    if (!spell || !spell->Id ||
                        !seenTauntSpellIds.insert(spell->Id).second)
                        continue;
                    TankTauntSpellSnapshot tauntSpell;
                    tauntSpell.spellId = spell->Id;
                    tauntSpell.powerCost = Spell::CalculatePowerCost(
                        spell, member, nullptr, nullptr, false);
                    tauntSpell.powerType = static_cast<std::uint8_t>(spell->powerType);
                    tauntSpell.ready = member->IsSpellReady(spell);
                    tauntSpell.hasGlobalCooldown = member->HasGCD(spell);
                    tauntSpell.supportedSingleTargetTaunt =
                        IsSupportedWarriorTauntProfile(spell);
                    memberData.tankTauntSpells.push_back(tauntSpell);
                }
                std::sort(
                    memberData.tankTauntSpells.begin(),
                    memberData.tankTauntSpells.end(),
                    [](TankTauntSpellSnapshot const& lhs,
                       TankTauntSpellSnapshot const& rhs)
                    {
                        return lhs.spellId < rhs.spellId;
                    });

                // F63a: capture only the spell selected by CombatBotBaseAI's
                // known-rank resolver; its DBC profile is re-audited at build
                // time, then the live map-thread preflight audits it again.
                SpellEntry const* const lastStandSpell =
                    combatAI->m_spells.warrior.pLastStand;
                if (lastStandSpell && lastStandSpell->Id)
                {
                    TankLastStandSpellSnapshot lastStand;
                    lastStand.spellId = lastStandSpell->Id;
                    lastStand.powerCost = Spell::CalculatePowerCost(
                        lastStandSpell, member, nullptr, nullptr, false);
                    lastStand.powerType =
                        static_cast<std::uint8_t>(lastStandSpell->powerType);
                    lastStand.ready = member->IsSpellReady(lastStandSpell);
                    lastStand.hasGlobalCooldown = member->HasGCD(lastStandSpell);
                    lastStand.supportedSelfHealthAura =
                        PartyBotHost::IsSupportedWarriorLastStandProfile(
                            lastStandSpell,
                            sSpellMgr.GetSpellEntry(WarriorLastStandHealthAuraSpellId));
                    memberData.tankLastStandSpells.push_back(lastStand);
                }

                // F63b1: preserve the resolved rank and Core's current live state;
                // this does not imply that the Tank has a shield or may cast now.
                SpellEntry const* const shieldBlockSpell =
                    combatAI->m_spells.warrior.pShieldBlock;
                if (shieldBlockSpell && shieldBlockSpell->Id)
                {
                    TankShieldBlockSpellSnapshot shieldBlock;
                    shieldBlock.spellId = shieldBlockSpell->Id;
                    shieldBlock.powerCost = Spell::CalculatePowerCost(
                        shieldBlockSpell, member, nullptr, nullptr, false);
                    shieldBlock.powerType =
                        static_cast<std::uint8_t>(shieldBlockSpell->powerType);
                    shieldBlock.ready = member->IsSpellReady(shieldBlockSpell);
                    shieldBlock.hasGlobalCooldown = member->HasGCD(shieldBlockSpell);
                    shieldBlock.auraActive = member->HasAura(shieldBlockSpell->Id);
                    shieldBlock.hasShield = combatAI->IsWearingShield(member);
                    shieldBlock.defensiveStance = member->GetShapeshiftForm() == FORM_DEFENSIVESTANCE;
                    shieldBlock.supportedBlockAura =
                        PartyBotHost::IsSupportedWarriorShieldBlockProfile(shieldBlockSpell);
                    memberData.tankShieldBlockSpells.push_back(shieldBlock);
                }

                // F63b3: preserve the resolved Shield Wall profile and Core state.
                SpellEntry const* const shieldWallSpell =
                    combatAI->m_spells.warrior.pShieldWall;
                if (shieldWallSpell && shieldWallSpell->Id)
                {
                    TankShieldWallSpellSnapshot shieldWall;
                    shieldWall.spellId = shieldWallSpell->Id;
                    shieldWall.powerCost = Spell::CalculatePowerCost(
                        shieldWallSpell, member, nullptr, nullptr, false);
                    shieldWall.powerType =
                        static_cast<std::uint8_t>(shieldWallSpell->powerType);
                    shieldWall.ready = member->IsSpellReady(shieldWallSpell);
                    shieldWall.hasGlobalCooldown = member->HasGCD(shieldWallSpell);
                    shieldWall.auraActive = member->HasAura(shieldWallSpell->Id);
                    shieldWall.hasShield = combatAI->IsWearingShield(member);
                    shieldWall.defensiveStance =
                        member->GetShapeshiftForm() == FORM_DEFENSIVESTANCE;
                    shieldWall.supportedDamageReduction =
                        PartyBotHost::IsSupportedWarriorShieldWallProfile(shieldWallSpell);
                    memberData.tankShieldWallSpells.push_back(shieldWall);
                }
            }

            if (combatAI->GetRole() == ROLE_HEALER &&
                IsSupportedHealerClass(member->GetClass()))
            {
                std::vector<GroupRaid::MapMemberDirectHealSpellProfile> profiles;
                CaptureCoreDirectHealSpellProfiles(member, profiles);
                for (GroupRaid::MapMemberDirectHealSpellProfile const& profile : profiles)
                {
                    DirectHealSpellSnapshot healSpell;
                    healSpell.spellId = profile.spellId;
                    healSpell.baseHealing = profile.baseHealing;
                    healSpell.manaCost = profile.manaCost;
                    healSpell.castTimeMs = profile.castTimeMs;
                    healSpell.supportedSingleTargetDirect =
                        profile.supportedSingleTargetDirect;
                    memberData.directHealSpells.push_back(healSpell);
                }

                std::sort(
                    memberData.directHealSpells.begin(),
                    memberData.directHealSpells.end(),
                    [](DirectHealSpellSnapshot const& lhs,
                       DirectHealSpellSnapshot const& rhs)
                    {
                        if (lhs.baseHealing != rhs.baseHealing)
                            return lhs.baseHealing > rhs.baseHealing;
                        return lhs.spellId < rhs.spellId;
                    });
            }
        }
        memberData.resurrectionPending = member->IsRessurectRequested();
        memberData.isMainTank = member->GetObjectGuid() == mainTankGuid;
        memberData.level = member->GetLevel();
        memberData.powerType = static_cast<std::uint8_t>(member->GetPowerType());
        memberData.mapId = member->GetMapId();
        memberData.instanceId = member->GetInstanceId();
        memberData.health = member->GetHealth();
        memberData.maxHealth = member->GetMaxHealth();
        memberData.power = member->GetPower(member->GetPowerType());
        memberData.maxPower = member->GetMaxPower(member->GetPowerType());
        Unit* currentVictim = member->GetVictim();
        memberData.victimGuid = currentVictim
            ? currentVictim->GetObjectGuid().GetRawValue() : 0;
        memberData.victimAttackable = currentVictim &&
            currentVictim->IsInWorld() && currentVictim->GetMap() == map &&
            currentVictim->GetMapId() == snapshot.mapId &&
            currentVictim->GetInstanceId() == snapshot.instanceId &&
            currentVictim->IsAlive() &&
            !(currentVictim->IsPlayer() && currentVictim->ToPlayer()->IsGameMaster()) &&
            !(currentVictim->ToCreature() && currentVictim->ToCreature()->IsInEvadeMode()) &&
            member->CanAttack(currentVictim);
        memberData.selectionGuid = member->GetSelectionGuid().GetRawValue();
        MotionMaster* motionMaster = member->GetMotionMaster();
        MovementGenerator const* currentMovement =
            motionMaster && !motionMaster->empty() ? motionMaster->GetCurrent() : nullptr;
        if (currentMovement &&
            currentMovement->GetMovementGeneratorType() == CHASE_MOTION_TYPE)
        {
            // ChaseMovementGenerator owns a live Core reference. Capture only
            // the current target GUID for snapshot-only no-op decisions.
            ChaseMovementGenerator<Player> const* chase =
                static_cast<ChaseMovementGenerator<Player> const*>(currentMovement);
            Unit* chaseTarget = chase->GetTarget();
            if (chaseTarget && chaseTarget->IsInWorld() &&
                chaseTarget->GetMap() == map &&
                chaseTarget->GetMapId() == snapshot.mapId &&
                chaseTarget->GetInstanceId() == snapshot.instanceId)
                memberData.chaseTargetGuid =
                    chaseTarget->GetObjectGuid().GetRawValue();
        }

        PartyBotHost::CopyPartyBotFollowMovementObservation(
            *member, memberData.followTargetGuid, memberData.followFormationSlot);

        if (currentMovement &&
            currentMovement->GetMovementGeneratorType() == POINT_MOTION_TYPE)
        {
            // PointMovementGenerator<Player> may be observed or ordinary.
            // Copy only the opaque Core request token; ownership is resolved
            // separately by the Bot bridge and never inferred from Core state.
            PointMovementGenerator<Player> const* point =
                static_cast<PointMovementGenerator<Player> const*>(currentMovement);
            memberData.pointMovementRequestIdentity = point->GetRuntimeRequestIdentity();
            memberData.pointMovementPointId = point->GetPointId();
        }
        memberData.x = member->GetPositionX();
        memberData.y = member->GetPositionY();
        memberData.z = member->GetPositionZ();
        memberData.orientation = member->GetOrientation();
        memberData.shapeshiftForm = static_cast<std::uint8_t>(member->GetShapeshiftForm());

        Spell* currentSpell = member->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        std::uint8_t currentSpellType = CURRENT_GENERIC_SPELL;
        if (!currentSpell)
        {
            currentSpell = member->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
            currentSpellType = CURRENT_CHANNELED_SPELL;
        }
        if (!currentSpell)
        {
            currentSpell = member->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
            currentSpellType = CURRENT_AUTOREPEAT_SPELL;
        }
        if (currentSpell && currentSpell->m_spellInfo)
        {
            memberData.currentSpellId = currentSpell->m_spellInfo->Id;
            memberData.currentSpellState = currentSpell->getState();
            memberData.currentSpellType = currentSpellType;
            memberData.currentSpellTargetGuid =
                currentSpell->m_targets.getUnitTargetGuid().GetRawValue();
            SpellActionCorrelation spellCorrelation;
            if (CopyPartyBotSpellActionCorrelation(
                    currentSpell->GetRuntimeIdentityGeneration(),
                    member->GetObjectGuid().GetRawValue(),
                    snapshot.mapId, snapshot.instanceId,
                    map->GetLifetimeGeneration(), spellCorrelation))
            {
                memberData.currentSpellActionId = spellCorrelation.actionId;
                memberData.currentSpellEncounterId = spellCorrelation.encounterId;
                memberData.currentSpellTraceTargetGuid = spellCorrelation.targetGuid;
                memberData.currentSpellEngineAction =
                    spellCorrelation.engineAction && spellCorrelation.actionId != 0;
            }

            // F54b reservations already account for Engine-owned casts. Only
            // estimate a non-Engine direct heal with an exact same-Group Player
            // target; this avoids double counting the Bot's own reservation.
            if (!memberData.currentSpellEngineAction)
            {
                Unit* healTarget = currentSpell->m_targets.getUnitTarget();
                if (healTarget && healTarget->IsInWorld() &&
                    healTarget->GetTypeId() == TYPEID_PLAYER &&
                    healTarget->GetMap() == map &&
                    healTarget->GetMapId() == snapshot.mapId &&
                    healTarget->GetInstanceId() == snapshot.instanceId &&
                    group->IsMember(healTarget->GetObjectGuid()) &&
                    healTarget->GetObjectGuid().GetRawValue() ==
                        memberData.currentSpellTargetGuid)
                {
                    memberData.currentSpellHealingAmount =
                        PartyBotHost::CoreHealObservation::EstimateInFlightDirectHeal(
                            currentSpell, healTarget);
                    if (memberData.currentSpellHealingAmount)
                        memberData.currentSpellRemainingCastMs =
                            currentSpell->GetCastedTime();
                }
            }
        }

        CaptureHealingForecast(member, map, memberData);
        memberData.online = member->IsInWorld();
        memberData.alive = member->IsAlive();
        switch (member->GetDeathState())
        {
            case ALIVE:
                memberData.deathState = PartyMemberDeathState::Alive;
                break;
            case JUST_DIED:
                memberData.deathState = PartyMemberDeathState::Dying;
                break;
            case CORPSE:
                memberData.deathState = PartyMemberDeathState::Corpse;
                break;
            case DEAD:
                memberData.deathState = PartyMemberDeathState::ReleasedGhost;
                break;
            case JUST_ALIVED:
                memberData.deathState = PartyMemberDeathState::Resurrecting;
                break;
            case CORPSE_FALLING:
                memberData.deathState = PartyMemberDeathState::CorpseFalling;
                break;
            default:
                memberData.deathState = PartyMemberDeathState::Unknown;
                break;
        }
        memberData.inCombat = member->IsInCombat();
        memberData.mounted = member->IsMounted();
        memberData.taxiFlying = member->IsTaxiFlying();
        snapshot.members.push_back(memberData);

        // Record the Player's primary controlled pet as a distinct threat actor.
        // Keep its GUID as the actual Core threat owner; ownerGuid proves party
        // membership and is used only for coordinator reservation cleanup.
        if (Pet* pet = member->GetPet()) {
            if (pet->IsInWorld() && pet->GetMap() == map &&
                pet->GetMapId() == snapshot.mapId &&
                pet->GetInstanceId() == snapshot.instanceId &&
                pet->GetOwnerGuid() == member->GetObjectGuid()) {
                PartyCompanionSnapshot companion;
                companion.guid = pet->GetObjectGuid().GetRawValue();
                companion.ownerGuid = memberData.guid;
                companion.mapId = pet->GetMapId();
                companion.instanceId = pet->GetInstanceId();
                companion.health = pet->GetHealth();
                companion.maxHealth = pet->GetMaxHealth();
                companion.victimGuid = pet->GetVictim()
                    ? pet->GetVictim()->GetObjectGuid().GetRawValue() : 0;
                companion.x = pet->GetPositionX();
                companion.y = pet->GetPositionY();
                companion.z = pet->GetPositionZ();
                companion.online = pet->IsInWorld();
                companion.alive = pet->IsAlive();
                companion.inCombat = pet->IsInCombat();
                snapshot.companions.push_back(companion);

                // Discover hostile references held by or targeting the pet too.
                addHostile(pet->GetVictim());
                for (Unit* attacker : pet->GetAttackers())
                    addHostile(attacker);
                for (HostileReference* reference = pet->GetHostileRefManager().getFirst();
                     reference; reference = reference->next())
                    addHostileReference(reference);
            }
        }

        // Include current attackers and targets, plus every hostile that
        // holds a reference to this member. Healing/assist threat traverses
        // HostileRefManager, so the current victim alone is not a complete set.
        addHostile(member->GetVictim());
        for (Unit* attacker : member->GetAttackers())
            addHostile(attacker);
        for (HostileReference* reference = member->GetHostileRefManager().getFirst();
             reference; reference = reference->next())
            addHostileReference(reference);
    }

    if (snapshot.members.empty())
        return false;

    snapshot.hostiles.reserve(hostiles.size());
    for (auto& entry : hostiles)
        snapshot.hostiles.push_back(std::move(entry.second));
    snapshot.hostilesComplete = hostileSourceClosureComplete;
    return true;
}

} // namespace PartyBotHost
