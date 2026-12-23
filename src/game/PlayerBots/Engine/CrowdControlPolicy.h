#ifndef MANGOS_PARTYBOT_CROWD_CONTROL_POLICY_COMPAT_H
#define MANGOS_PARTYBOT_CROWD_CONTROL_POLICY_COMPAT_H

// Test-only compatibility bridge for Engine/CoreCombatSimulator.cpp.
// Production Host code includes CoreCrowdControlPolicy.h directly. Keep the
// live Unit implementation in PartyBotHost; this header only preserves the
// simulator's existing unqualified probe spelling.
#include "PlayerBots/CoreCrowdControlPolicy.h"

namespace PartyBotEngine
{
using PartyBotHost::IsLiveCrowdControlProtected;
} // namespace PartyBotEngine

#endif
