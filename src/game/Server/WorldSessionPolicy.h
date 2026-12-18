#ifndef MANGOS_WORLD_SESSION_POLICY_H
#define MANGOS_WORLD_SESSION_POLICY_H

#include "Common.h"

// Optional, domain-neutral host policy for a WorldSession. The Core passes
// only copied scalar facts; policy implementations must not retain a Session
// reference or call back into generic gameplay code. Implementations are
// queried from the World/session update thread and must outlive attached
// sessions.
class WorldSessionPolicy
{
    public:
        virtual ~WorldSessionPolicy() = default;

        virtual bool ShouldSavePlayerOnLogout(bool hasSessionOwnedContext) const = 0;
        virtual bool ShouldKeepSessionAlive(uint32 accountId, bool hasSessionOwnedContext,
                                            bool sessionOwnedContextOffline) const = 0;
        virtual bool CanProcessPacketsWithoutSocket(uint32 playerGuid) const = 0;
};

#endif
