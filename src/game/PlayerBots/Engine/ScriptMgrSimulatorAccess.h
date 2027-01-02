/*
 * Test-only access to the Core ScriptMgr registry for isolated simulator fixtures.
 * This interface is compiled and linked only by the PartyBot simulator support target.
 */
#ifndef MANGOS_PARTYBOT_SIMULATOR_SCRIPTMGR_ACCESS_H
#define MANGOS_PARTYBOT_SIMULATOR_SCRIPTMGR_ACCESS_H

#include "Common.h"

class Script;

Script* ExchangeScriptForSimulator(uint32 scriptId, Script* replacement);

#endif
