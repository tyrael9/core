#ifndef MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_H
#define MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_H

#include "Spell.h"
#include "SpellAuraDefines.h"

namespace PartyBotEngine
{
// Deliberately narrow F63a profile: Vanilla Warrior Last Stand as a pure
// self-target max-health aura. Mixed damage, threat, script and proc-bearing
// shapes are not admitted by this initial defensive-action slice.
inline bool IsSupportedWarriorLastStandProfile(SpellEntry const* spell)
{
    if (!spell || !spell->Id || spell->ScriptId ||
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
                    SPELL_AURA_MOD_INCREASE_HEALTH)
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
