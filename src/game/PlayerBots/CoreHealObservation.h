#ifndef MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_H
#define MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_H

#include "Spell.h"
#include "Unit.h"
#include "PlayerBots/Engine/DirectHealThreatComponents.h"
#include <cmath>
#include <cstdint>
#include <limits>

namespace PartyBotHost {
namespace CoreHealObservation {

// Keep the supported direct-heal target family identical for local
// PartySnapshot forecasts and Map-owned Group/Raid observations.
inline bool IsSupportedSingleTargetDirectHealSpellShape(
    SpellEntry const* spellInfo)
{
    if (!spellInfo || !spellInfo->IsPositiveSpell() ||
        spellInfo->IsAreaOfEffectSpell() ||
        spellInfo->ScriptId != 0 ||
        spellInfo->CanTriggerWeaponProcs() ||
        spellInfo->IsReflectableSpell() ||
        spellInfo->IsChanneledSpell())
        return false;

    std::uint32_t activeEffectCount = 0;
    bool allActiveEffectsAreDirectHeals = true;
    std::uint32_t targetA = TARGET_NONE;
    std::uint32_t targetB = TARGET_NONE;
    std::uint32_t healEffect = MAX_SPELL_EFFECTS;
    for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
    {
        if (!spellInfo->Effect[effect])
            continue;
        ++activeEffectCount;
        if (spellInfo->Effect[effect] != SPELL_EFFECT_HEAL)
        {
            allActiveEffectsAreDirectHeals = false;
            continue;
        }
        targetA = spellInfo->EffectImplicitTargetA[effect];
        targetB = spellInfo->EffectImplicitTargetB[effect];
        healEffect = effect;
    }

    bool const targetAIsSupportedFriendlyUnit = PartyBotEngine::IsSupportedDirectHealTargetMode(
        targetA, TARGET_UNIT_FRIEND, TARGET_UNIT_PARTY,
        TARGET_UNIT_RAID, TARGET_UNIT, TARGET_UNIT_CASTER);
    bool const targetBIsSupportedFriendlyUnit = PartyBotEngine::IsSupportedDirectHealTargetMode(
        targetB, TARGET_UNIT_FRIEND, TARGET_UNIT_PARTY,
        TARGET_UNIT_RAID, TARGET_UNIT, TARGET_UNIT_CASTER);
    return healEffect < MAX_SPELL_EFFECTS &&
        PartyBotEngine::IsSupportedSingleTargetDirectHealEffectShape(
            activeEffectCount, allActiveEffectsAreDirectHeals,
            targetA == TARGET_NONE, targetB == TARGET_NONE,
            targetAIsSupportedFriendlyUnit, targetBIsSupportedFriendlyUnit);
}

// Calculate only the conservative, Core-derived amount for a currently
// preparing/casting direct heal. Only the exact same spell shapes accepted by
// local threat validation and Map-owned capability profiles are credited.
// This function must run on the Spell/target owning Map thread; callers copy
// only the returned scalar and correlation values across Map boundaries.
inline std::uint32_t EstimateInFlightDirectHeal(
    Spell* currentSpell, Unit* target)
{
    if (!currentSpell || !currentSpell->m_spellInfo || !target ||
        currentSpell->IsChanneled() ||
        (currentSpell->getState() != SPELL_STATE_PREPARING &&
         currentSpell->getState() != SPELL_STATE_CASTING))
        return 0;

    SpellEntry const* spellInfo = currentSpell->m_spellInfo;
    if (!IsSupportedSingleTargetDirectHealSpellShape(spellInfo))
        return 0;

    std::uint32_t healEffect = MAX_SPELL_EFFECTS;
    for (std::uint32_t i = 0; i < MAX_SPELL_EFFECTS; ++i)
        if (spellInfo->Effect[i] == SPELL_EFFECT_HEAL)
        {
            healEffect = i;
            break;
        }
    if (healEffect >= MAX_SPELL_EFFECTS)
        return 0;

    float const amount = currentSpell->CalculateDamage(
        SpellEffectIndex(healEffect), target);
    if (!std::isfinite(amount) || amount <= 0.0f)
        return 0;

    double const rounded = std::floor(static_cast<double>(amount));
    if (rounded >= static_cast<double>(
            std::numeric_limits<std::uint32_t>::max()))
        return std::numeric_limits<std::uint32_t>::max();
    return static_cast<std::uint32_t>(rounded);
}

} // namespace CoreHealObservation
} // namespace PartyBotHost

#endif
