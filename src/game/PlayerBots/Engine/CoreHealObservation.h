#ifndef MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_H
#define MANGOS_PARTYBOT_CORE_HEAL_OBSERVATION_H

#include "Spell.h"
#include "Unit.h"
#include <cmath>
#include <cstdint>
#include <limits>

namespace PartyBotEngine {
namespace CoreHealObservation {

// Keep the supported direct-heal target family identical for local
// PartySnapshot forecasts and Map-owned Group/Raid observations.
inline bool IsSingleUnitHealTarget(std::uint32_t target)
{
    return target == TARGET_UNIT_CASTER ||
        target == TARGET_UNIT_FRIEND || target == TARGET_UNIT;
}

// Calculate only the conservative, Core-derived amount for a currently
// preparing/casting, non-channelled, one-effect direct heal. Scripted,
// mixed-effect, AoE, chain and unresolved target shapes remain uncredited.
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
    if (spellInfo->ScriptId)
        return 0;

    std::uint32_t healEffect = MAX_SPELL_EFFECTS;
    std::uint32_t healEffectCount = 0;
    for (std::uint32_t i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        if (spellInfo->Effect[i] == SPELL_EFFECT_NONE)
            continue;
        if (spellInfo->Effect[i] != SPELL_EFFECT_HEAL)
            return 0;

        ++healEffectCount;
        if (healEffectCount != 1)
            return 0;

        std::uint32_t const targetA = spellInfo->EffectImplicitTargetA[i];
        std::uint32_t const targetB = spellInfo->EffectImplicitTargetB[i];
        std::uint32_t const targetCount =
            (targetA != TARGET_NONE ? 1u : 0u) +
            (targetB != TARGET_NONE ? 1u : 0u);
        if (targetCount != 1 ||
            !IsSingleUnitHealTarget(targetA ? targetA : targetB))
            return 0;

        healEffect = i;
    }

    if (healEffectCount != 1 || healEffect >= MAX_SPELL_EFFECTS)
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
} // namespace PartyBotEngine

#endif
