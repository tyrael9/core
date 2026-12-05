#ifndef MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_H
#define MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_H

#include "Spell.h"
#include "SpellAuraDefines.h"
#include "SpellDefines.h"

#include <cstdint>

namespace PartyBotEngine
{
constexpr std::uint32_t WarriorLastStandSpellId = 12975u;

// F63a admits only the known Vanilla Last Stand rank as a caster-self
// increase-health Aura. Scripted, triggered, area, mixed-effect and non-self
// spell shapes are intentionally rejected.
inline bool IsSupportedWarriorLastStandProfile(SpellEntry const* spell)
{
    if (!spell || spell->Id != WarriorLastStandSpellId || spell->ScriptId ||
        spell->IsAreaOfEffectSpell() || spell->IsReflectableSpell())
        return false;

    bool hasHealthIncreaseAura = false;
    for (std::uint32_t effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
    {
        switch (spell->Effect[effect])
        {
            case SPELL_EFFECT_NONE:
                break;
            case SPELL_EFFECT_APPLY_AURA:
                if (spell->EffectApplyAuraName[effect] !=
                        SPELL_AURA_MOD_INCREASE_HEALTH ||
                    spell->EffectImplicitTargetA[effect] != TARGET_UNIT_CASTER ||
                    spell->EffectImplicitTargetB[effect] != TARGET_NONE)
                    return false;
                hasHealthIncreaseAura = true;
                break;
            default:
                return false;
        }
    }
    return hasHealthIncreaseAura;
}
} // namespace PartyBotEngine

#endif
