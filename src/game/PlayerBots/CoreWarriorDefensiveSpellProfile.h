#ifndef MANGOS_PARTYBOT_CORE_WARRIOR_DEFENSIVE_SPELL_PROFILE_H
#define MANGOS_PARTYBOT_CORE_WARRIOR_DEFENSIVE_SPELL_PROFILE_H

#include "Spell.h"
#include "SpellAuraDefines.h"
#include "SpellDefines.h"
#include "PlayerBots/Engine/WarriorDefensiveSpellIds.h"

#include <cstdint>

namespace PartyBotHost
{
// Vanilla 1.12.1 / build 5875 does not encode Last Stand as a direct Aura.
// Spell 12975 is an exact Dummy-only wrapper whose pinned Core handler in
// Spell::EffectDummy computes 30% of the caster's max health and triggers
// spell 12976 on that same caster. Admit only that wrapper/child pair; never
// generalize this exception to arbitrary Dummy spells or script bindings.
inline bool IsSupportedWarriorLastStandProfile(
    ::SpellEntry const* spell, ::SpellEntry const* healthAuraSpell)
{
    if (!spell || spell->Id != PartyBotEngine::WarriorLastStandSpellId || spell->ScriptId ||
        spell->IsAreaOfEffectSpell() || spell->IsReflectableSpell())
        return false;

    if (spell->Effect[0] != SPELL_EFFECT_DUMMY ||
        spell->EffectImplicitTargetA[0] != TARGET_UNIT_CASTER ||
        spell->EffectImplicitTargetB[0] != TARGET_NONE)
        return false;
    for (std::uint32_t effect = 1; effect < MAX_SPELL_EFFECTS; ++effect)
        if (spell->Effect[effect] != SPELL_EFFECT_NONE)
            return false;

    if (!healthAuraSpell ||
        healthAuraSpell->Id != PartyBotEngine::WarriorLastStandHealthAuraSpellId ||
        healthAuraSpell->ScriptId || healthAuraSpell->IsAreaOfEffectSpell() ||
        healthAuraSpell->IsReflectableSpell() ||
        healthAuraSpell->Effect[0] != SPELL_EFFECT_APPLY_AURA ||
        healthAuraSpell->EffectApplyAuraName[0] != SPELL_AURA_MOD_INCREASE_HEALTH ||
        healthAuraSpell->EffectImplicitTargetA[0] != TARGET_UNIT_CASTER ||
        healthAuraSpell->EffectImplicitTargetB[0] != TARGET_NONE)
        return false;

    for (std::uint32_t effect = 1; effect < MAX_SPELL_EFFECTS; ++effect)
        if (healthAuraSpell->Effect[effect] != SPELL_EFFECT_NONE)
            return false;

    return true;
}

// F63b1 admits only the pinned Vanilla Shield Block spell shape: one caster-self
// +75% Block Aura, one charge, 100% activation chance and a five-second cooldown.
// Equipment, stance, current Aura and cooldown/readiness remain live snapshot /
// Core-preflight concerns; this helper certifies the DBC spell shape only.
inline bool IsSupportedWarriorShieldBlockProfile(::SpellEntry const* spell)
{
    if (!spell || spell->Id != PartyBotEngine::WarriorShieldBlockSpellId || spell->ScriptId ||
        spell->IsAreaOfEffectSpell() || spell->IsReflectableSpell() ||
        spell->powerType != POWER_RAGE ||
        spell->procChance != 100u || spell->procCharges != 1u ||
        spell->GetRecoveryTime() != 5000u)
        return false;

    if (spell->Effect[0] != SPELL_EFFECT_APPLY_AURA ||
        spell->EffectApplyAuraName[0] != SPELL_AURA_MOD_BLOCK_PERCENT ||
        spell->EffectImplicitTargetA[0] != TARGET_UNIT_CASTER ||
        spell->EffectImplicitTargetB[0] != TARGET_NONE ||
        spell->CalculateSimpleValue(EFFECT_INDEX_0) != 75)
        return false;

    for (std::uint32_t effect = 1; effect < MAX_SPELL_EFFECTS; ++effect)
        if (spell->Effect[effect] != SPELL_EFFECT_NONE)
            return false;

    return true;
}
// F63b3 admits only the pinned Vanilla Shield Wall profile: a caster-self
// -75% Mod Damage Percent Taken Aura covering all seven spell schools, lasting
// ten seconds with the 30-minute base cooldown. Snapshot/live gates separately
// validate shield, Defensive Stance, incoming attacker, health, readiness and GCD.
inline bool IsSupportedWarriorShieldWallProfile(::SpellEntry const* spell)
{
    if (!spell || spell->Id != PartyBotEngine::WarriorShieldWallSpellId || spell->ScriptId ||
        spell->IsAreaOfEffectSpell() || spell->IsReflectableSpell() ||
        spell->powerType != POWER_RAGE || spell->GetDuration() != 10000 ||
        spell->GetRecoveryTime() != 1800000u)
        return false;
    if (spell->Effect[0] != SPELL_EFFECT_APPLY_AURA ||
        spell->EffectApplyAuraName[0] != SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN ||
        spell->EffectImplicitTargetA[0] != TARGET_UNIT_CASTER ||
        spell->EffectImplicitTargetB[0] != TARGET_NONE ||
        spell->EffectMiscValue[0] != 127 ||
        spell->CalculateSimpleValue(EFFECT_INDEX_0) != -75)
        return false;
    for (std::uint32_t effect = 1; effect < MAX_SPELL_EFFECTS; ++effect)
        if (spell->Effect[effect] != SPELL_EFFECT_NONE)
            return false;
    return true;
}
} // namespace PartyBotHost

#endif
