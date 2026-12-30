#ifndef MANGOS_PARTYBOT_POINT_MOVEMENT_TERMINAL_LISTENER_H
#define MANGOS_PARTYBOT_POINT_MOVEMENT_TERMINAL_LISTENER_H

#include "PointMovementTerminalEvent.h"

namespace PartyBotEngine
{
class PointMovementTerminalListener
{
public:
    virtual ~PointMovementTerminalListener() {}
    virtual void OnPointMovementTerminal(PointMovementTerminalEvent const& event) = 0;
};
} // namespace PartyBotEngine

#endif
