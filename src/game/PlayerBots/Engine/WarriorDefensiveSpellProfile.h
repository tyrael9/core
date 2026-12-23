#ifndef MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_COMPAT_H
#define MANGOS_PARTYBOT_WARRIOR_DEFENSIVE_SPELL_PROFILE_COMPAT_H

// Test-only compatibility bridge for Engine/CoreCombatSimulator.cpp.
// The DBC-backed SpellEntry shape checks live in the owning-Map Host namespace.
#include "PlayerBots/CoreWarriorDefensiveSpellProfile.h"

namespace PartyBotEngine
{
using PartyBotHost::IsSupportedWarriorLastStandProfile;
using PartyBotHost::IsSupportedWarriorShieldBlockProfile;
using PartyBotHost::IsSupportedWarriorShieldWallProfile;
} // namespace PartyBotEngine

#endif
