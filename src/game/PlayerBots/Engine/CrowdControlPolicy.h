#ifndef MANGOS_PARTYBOT_CROWD_CONTROL_POLICY_H
#define MANGOS_PARTYBOT_CROWD_CONTROL_POLICY_H

#include "Unit.h"

namespace PartyBotEngine
{
// A target must stay protected both in the cached value snapshot and at the
// final map-thread CoreAction preflight. Keep this rule shared by snapshot,
// selection, attack and class-specific action adapters.
inline bool IsLiveCrowdControlProtected(Unit const* unit)
{
    return !unit ||
        unit->HasBreakableByDamageCrowdControlAura() ||
        unit->HasAuraType(SPELL_AURA_MOD_CONFUSE) ||
        unit->HasAuraType(SPELL_AURA_MOD_FEAR) ||
        unit->HasAuraType(SPELL_AURA_MOD_STUN) ||
        unit->HasAuraType(SPELL_AURA_MOD_ROOT) ||
        unit->IsPolymorphed();
}
} // namespace PartyBotEngine

#endif
