#ifndef MANGOS_PARTYBOT_CORE_CROWD_CONTROL_POLICY_H
#define MANGOS_PARTYBOT_CORE_CROWD_CONTROL_POLICY_H

#include "Unit.h"

// Live Core policy belongs to the owning-Map Host. Engine consumes only the
// detached crowdControlProtected snapshot bit and must never resolve Unit.
namespace PartyBotHost
{
inline bool IsLiveCrowdControlProtected(::Unit const* unit)
{
    return !unit ||
        unit->HasBreakableByDamageCrowdControlAura() ||
        unit->HasAuraType(SPELL_AURA_MOD_CONFUSE) ||
        unit->HasAuraType(SPELL_AURA_MOD_FEAR) ||
        unit->HasAuraType(SPELL_AURA_MOD_STUN) ||
        unit->HasAuraType(SPELL_AURA_MOD_ROOT) ||
        unit->IsPolymorphed();
}
} // namespace PartyBotHost

#endif
