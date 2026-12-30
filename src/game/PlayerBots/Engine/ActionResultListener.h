#ifndef MANGOS_PARTYBOT_ACTION_RESULT_LISTENER_H
#define MANGOS_PARTYBOT_ACTION_RESULT_LISTENER_H

#include "ActionResultEvent.h"

namespace PartyBotEngine
{
struct DecisionContext;

class ActionResultListener
{
public:
    virtual ~ActionResultListener() {}
    virtual void OnActionResult(DecisionContext const& context,
                                ActionResultEvent const& event) = 0;
};
} // namespace PartyBotEngine

#endif
