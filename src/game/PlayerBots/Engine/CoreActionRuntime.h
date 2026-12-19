#ifndef MANGOS_PARTYBOT_CORE_ACTION_RUNTIME_H
#define MANGOS_PARTYBOT_CORE_ACTION_RUNTIME_H

#include "CoreCommandRuntime.h"
#include "CoreActionResolver.h"

namespace PartyBotEngine
{
// Transitional host composition type. Engine policy can depend on the scalar
// CoreCommandRuntime only; object resolution is a separate opt-in capability.
class CoreActionRuntime : public CoreCommandRuntime, public CoreActionResolver
{
public:
    virtual ~CoreActionRuntime() = default;
};
}

#endif
