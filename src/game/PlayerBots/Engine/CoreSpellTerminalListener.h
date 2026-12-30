#ifndef MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_CORE_SPELL_TERMINAL_LISTENER_H

#include "CoreSpellTerminalEvent.h"

namespace PartyBotEngine
{
class CoreSpellTerminalListener
{
public:
    virtual ~CoreSpellTerminalListener() {}
    virtual void OnCoreSpellTerminal(CoreSpellTerminalEvent const& event) = 0;
};
} // namespace PartyBotEngine

#endif
