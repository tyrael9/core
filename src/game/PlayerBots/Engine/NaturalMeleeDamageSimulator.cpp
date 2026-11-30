/*
 * F58e natural melee damage validation.
 *
 * This fixture samples the real Vanilla Core attack table and damage
 * calculation through Unit::CalculateMeleeDamage, then applies the ordinary
 * Core result through Unit::DealMeleeDamage for the Creature-vs-Creature
 * path. It deliberately does not synthesize CleanDamage or feed the samples
 * into the production damage-rate policy.
 */

#include "CoreCombatSimulator.h"

#include "Creature.h"
#include "DamageStructs.h"
#include "Log.h"
#include "Map.h"
#include "MapManager.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "World.h"
#include "WorldSession.h"

#include <cstdint>
#include <memory>

namespace PartyBotEngine
{
namespace
{
constexpr float SimulatorPi = 3.14159265358979323846f;
constexpr uint32 SimulatorHealth = 100000000;
constexpr uint32 OrdinaryLevel = 60;
constexpr uint32 MeleeSamples = 2048;
constexpr uint32 ArmorSamples = 512;
constexpr int32 HeavyArmor = 12000;

struct MeleeOutcomeCounts
{
    uint32 samples = 0;
    uint32 normal = 0;
    uint32 miss = 0;
    uint32 dodge = 0;
    uint32 parry = 0;
    uint32 block = 0;
    uint32 crit = 0;
    uint32 glancing = 0;
    uint32 crushing = 0;
    uint32 other = 0;
    uint32 appliedHits = 0;
    uint64 appliedHealthLoss = 0;
    uint64 normalDamage = 0;
    uint64 normalCleanDamage = 0;
    uint64 blockedAmount = 0;
};

uint32 FindSimulatorCreatureEntry()
{
    for (auto const& entry : sObjectMgr.GetCreatureInfoMap())
    {
        CreatureInfo const* info = entry.second.get();
        if (info && info->display_id[0] && info->level_min > 0 &&
            !(info->static_flags1 & CREATURE_STATIC_FLAG_NO_DEFENSE) &&
            !(info->static_flags2 & CREATURE_STATIC_FLAG_2_NO_CRUSHING_BLOWS) &&
            !(info->flags_extra & CREATURE_FLAG_EXTRA_ALWAYS_CRUSH))
            return entry.first;
    }

    return 0;
}

void ConfigureCreature(Creature* creature, uint32 level, uint32 faction,
                       float x, float orientation)
{
    creature->SetFactionTemplateId(faction);
    creature->SetLevel(level);
    creature->SetMaxHealth(SimulatorHealth);
    creature->SetHealth(SimulatorHealth);
    creature->SetArmor(0);
    creature->SetMeleeDamageSchool(SPELL_SCHOOL_NORMAL);
    creature->SetBaseWeaponDamage(BASE_ATTACK, MINDAMAGE, 100.0f);
    creature->SetBaseWeaponDamage(BASE_ATTACK, MAXDAMAGE, 100.0f);
    creature->Relocate(x, 0.0f, 0.0f, orientation);
}

MeleeOutcomeCounts SampleMeleeOutcomes(Unit* attacker, Unit* victim,
                                       uint32 sampleCount, bool applyDamage)
{
    MeleeOutcomeCounts counts;

    for (uint32 i = 0; i < sampleCount; ++i)
    {
        CalcDamageInfo damageInfo{};
        uint32 const healthBefore = victim->GetHealth();
        attacker->CalculateMeleeDamage(victim, 0, &damageInfo, BASE_ATTACK);
        ++counts.samples;

        switch (damageInfo.hitOutCome)
        {
            case MELEE_HIT_NORMAL:
                ++counts.normal;
                counts.normalDamage += damageInfo.totalDamage;
                counts.normalCleanDamage += damageInfo.cleanDamage;
                break;
            case MELEE_HIT_MISS:
                ++counts.miss;
                break;
            case MELEE_HIT_DODGE:
                ++counts.dodge;
                break;
            case MELEE_HIT_PARRY:
                ++counts.parry;
                break;
            case MELEE_HIT_BLOCK:
                if (damageInfo.blocked_amount)
                {
                    ++counts.block;
                    counts.blockedAmount += damageInfo.blocked_amount;
                }
                else
                    ++counts.other;
                break;
            case MELEE_HIT_CRIT:
                if (damageInfo.HitInfo & HITINFO_CRITICALHIT)
                    ++counts.crit;
                else
                    ++counts.other;
                break;
            case MELEE_HIT_GLANCING:
                if (damageInfo.HitInfo & HITINFO_GLANCING)
                    ++counts.glancing;
                else
                    ++counts.other;
                break;
            case MELEE_HIT_CRUSHING:
                if (damageInfo.HitInfo & HITINFO_CRUSHING)
                    ++counts.crushing;
                else
                    ++counts.other;
                break;
            default:
                ++counts.other;
                break;
        }

        if (applyDamage && damageInfo.totalDamage)
        {
            attacker->DealMeleeDamage(&damageInfo, false);
            uint32 const healthAfter = victim->GetHealth();
            if (healthBefore > healthAfter)
            {
                ++counts.appliedHits;
                counts.appliedHealthLoss += healthBefore - healthAfter;
            }
        }
    }

    return counts;
}

double Average(uint64 value, uint32 count)
{
    return count ? static_cast<double>(value) / static_cast<double>(count) : 0.0;
}
} // namespace

bool RunNaturalMeleeDamageSimulatorSmokeTest(std::uint32_t mapId)
{
    uint32 const creatureEntry = FindSimulatorCreatureEntry();
    if (!creatureEntry)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58e could not find a usable Creature template.");
        return false;
    }

    Map* map = sMapMgr.CreateTestMap(mapId, true, 0.0f, 0.0f);
    if (!map)
    {
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58e could not create its isolated test Map.");
        return false;
    }

    Creature* attacker = nullptr;
    Creature* target = nullptr;
    bool passed = false;
    bool playerFixtureReady = false;
    MeleeOutcomeCounts ordinary;
    MeleeOutcomeCounts armored;
    MeleeOutcomeCounts crushing;
    MeleeOutcomeCounts glancing;
    uint32 actualAppliedHits = 0;
    uint64 actualHealthLoss = 0;

    do
    {
        attacker = map->SummonCreature(creatureEntry, 0.0f, 0.0f, 0.0f, 0.0f);
        target = map->SummonCreature(creatureEntry, 1.0f, 0.0f, 0.0f, SimulatorPi);
        if (!attacker || !target)
            break;

        ConfigureCreature(attacker, OrdinaryLevel, 1, 0.0f, 0.0f);
        ConfigureCreature(target, OrdinaryLevel, 2, 1.0f, SimulatorPi);
        attacker->SetInCombatWith(target);
        target->SetInCombatWith(attacker);

        // Armor is varied on the same target while the attacker's Core weapon
        // damage and levels remain unchanged. Compare only normal outcomes so
        // crit/block/glancing modifiers cannot masquerade as armor reduction.
        target->SetArmor(0);
        MeleeOutcomeCounts const noArmor =
            SampleMeleeOutcomes(attacker, target, ArmorSamples, false);
        target->SetArmor(HeavyArmor);
        armored = SampleMeleeOutcomes(attacker, target, ArmorSamples, false);
        target->SetArmor(0);

        bool const armorObserved =
            noArmor.normal > 0 && armored.normal > 0 &&
            armored.normalCleanDamage > 0 &&
            Average(armored.normalDamage, armored.normal) <
                Average(noArmor.normalDamage, noArmor.normal);

        // Creature-vs-Creature at equal level exercises Core's natural miss,
        // defense, block, and critical table. DealMeleeDamage applies every
        // calculated landed result and provides a real HP-delta sanity check.
        ordinary = SampleMeleeOutcomes(attacker, target, MeleeSamples, true);
        actualAppliedHits = ordinary.appliedHits;
        actualHealthLoss = ordinary.appliedHealthLoss;

        // A non-pet Creature at least three levels above its victim has the
        // Vanilla crushing window. Re-level after the first sample batch.
        attacker->SetLevel(OrdinaryLevel + 3);
        attacker->SetBaseWeaponDamage(BASE_ATTACK, MINDAMAGE, 100.0f);
        attacker->SetBaseWeaponDamage(BASE_ATTACK, MAXDAMAGE, 100.0f);
        crushing = SampleMeleeOutcomes(attacker, target, MeleeSamples, false);

        // Glancing is specifically a player/player-controlled melee outcome
        // against a higher-level non-player target. Create a real Player
        // object with an offline WorldSession; it is not added to a live Map.
        {
            WorldSession session(0, std::shared_ptr<WorldSocket>(), SEC_PLAYER,
                                 0, LOCALE_enUS);
            Player player(&session);
            if (player.Create(900001, "F58eMelee", RACE_HUMAN, CLASS_WARRIOR,
                              GENDER_MALE, 0, 0, 0, 0, 0))
            {
                playerFixtureReady = true;
                player.SetMap(map);
                player.Relocate(0.0f, 0.0f, 0.0f, 0.0f);
                player.SetLevel(OrdinaryLevel - 10);
                player.SetSkill(SKILL_UNARMED, (OrdinaryLevel - 10) * 5,
                                (OrdinaryLevel - 10) * 5);
                player.SetSkill(SKILL_DEFENSE, (OrdinaryLevel - 10) * 5,
                                (OrdinaryLevel - 10) * 5);
                player.SetBaseWeaponDamage(BASE_ATTACK, MINDAMAGE, 100.0f);
                player.SetBaseWeaponDamage(BASE_ATTACK, MAXDAMAGE, 100.0f);
                glancing = SampleMeleeOutcomes(&player, target, MeleeSamples, false);
            }
        }

        bool const ordinaryOutcomes =
            ordinary.normal > 0 && ordinary.crit > 0 && ordinary.block > 0;
        bool const crushingObserved = crushing.crushing > 0;
        bool const glancingObserved = playerFixtureReady && glancing.glancing > 0;
        bool const appliedDamageObserved =
            ordinary.appliedHits > 0 && ordinary.appliedHealthLoss > 0;

        passed = armorObserved && ordinaryOutcomes && crushingObserved &&
                 glancingObserved && appliedDamageObserved;

        sLog.Out(LOG_BASIC, passed ? LOG_LVL_MINIMAL : LOG_LVL_ERROR,
            "[PartyBotSimulator] F58e natural melee: armor=%u "
            "normal=%u crit=%u block=%u blocked=%llu "
            "crushing=%u glancing=%u other=%u playerReady=%u "
            "appliedHits=%u hpLoss=%llu "
            "armorAvg=%.2f/%.2f armorCleanAvg=%.2f.",
            armorObserved, ordinary.normal, ordinary.crit, ordinary.block,
            static_cast<unsigned long long>(ordinary.blockedAmount),
            crushing.crushing, glancing.glancing, ordinary.other, playerFixtureReady,
            actualAppliedHits,
            static_cast<unsigned long long>(actualHealthLoss),
            Average(noArmor.normalDamage, noArmor.normal),
            Average(armored.normalDamage, armored.normal),
            Average(armored.normalCleanDamage, armored.normal));
    }
    while (false);

    if (attacker)
        map->AddObjectToRemoveList(attacker);
    if (target)
        map->AddObjectToRemoveList(target);
    map->Update(1);
    sMapMgr.DeleteTestMap(map);

    if (passed)
        sLog.Out(LOG_BASIC, LOG_LVL_MINIMAL,
            "[PartyBotSimulator] PASS: F58e exercised actual Vanilla "
            "CalculateMeleeDamage attack rolls for equal-level melee, "
            "armor changes, Creature Block/Crit, higher-level Creature "
            "Crushing, and Player Glancing; landed Creature results also "
            "went through DealMeleeDamage and changed target health. "
            "No CleanDamage was injected and no production forecast was changed.");
    else
        sLog.Out(LOG_BASIC, LOG_LVL_ERROR,
            "[PartyBotSimulator] F58e natural melee fixture failed: "
            "one or more Core attack-table outcomes, armor response, "
            "player fixture, or applied-damage checks were not observed.");

    return passed;
}
} // namespace PartyBotEngine
